#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace cachelab {
using Word = std::uint64_t;
inline void require(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
struct Geometry { unsigned sets=16, ways=4, latency=1; };
struct Stats { Word hits=0, misses=0, writebacks=0, data_misses=0, upgrades=0; };
enum class State { I, S, M };
struct Line { Word tag=0, age=0; State state=State::I; bool dirty=false; std::vector<Word> data; };

// The same set-associative array and LRU implementation serves every level.
class Cache {
    Geometry g;
    Word clock=0;
public:
    std::vector<Line> lines;
    Stats stats;
    explicit Cache(Geometry geometry, unsigned words):g(geometry),lines(g.sets*g.ways) {
        require(g.sets && !(g.sets&(g.sets-1)) && g.ways && g.latency,"invalid cache geometry");
        for(auto& l:lines) l.data.resize(words);
    }
    unsigned latency() const { return g.latency; }
    Line* find(Word block) {
        auto start=(block%g.sets)*g.ways;
        for(unsigned i=0;i<g.ways;++i) if(lines[start+i].state!=State::I && lines[start+i].tag==block) return &lines[start+i];
        return nullptr;
    }
    void touch(Line& l) { l.age=++clock; }
    Line& victim(Word block) {
        auto first=lines.begin()+(block%g.sets)*g.ways;
        for(auto it=first;it!=first+g.ways;++it) if(it->state==State::I) return *it;
        return *std::min_element(first,first+g.ways,[](auto& a,auto& b){return a.age<b.age;});
    }
};
struct Config {
    unsigned clients=4, line_words=8, memory_words=65536, memory_latency=100, probe_latency=2;
    Geometry private_cache;
    std::vector<Geometry> shared={{128,8,8}};
};
struct Request { bool store=false; Word address=0, value=0, earliest=0; };
struct Completion { unsigned client; Request request; Word value, accepted, completed; };

class Simulator {
    Config cfg;
    std::vector<Word> memory, reference;
    std::vector<std::deque<Request>> queues;
    struct Pending { Request request; Word result, accepted, due; };
    std::vector<std::optional<Pending>> pending;
    unsigned arbiter=0;
    Word fabric_until=0;
    std::optional<Word> locked_block;

    std::vector<Word> storage(unsigned level, Word block, const std::vector<Word>* write, Word& cost) {
        if(level==shared.size()) {
            cost+=cfg.memory_latency;
            auto first=memory.begin()+block*cfg.line_words;
            if(write) std::copy(write->begin(),write->end(),first);
            return {first,first+cfg.line_words};
        }
        auto& c=shared[level]; cost+=c.latency();
        Line* l=c.find(block);
        if(l) { if(!write) ++c.stats.hits; }
        else {
            if(!write) ++c.stats.misses;
            l=&c.victim(block);
            if(l->state!=State::I && l->dirty) {++c.stats.writebacks; storage(level+1,l->tag,&l->data,cost);}
            l->data=write?*write:storage(level+1,block,nullptr,cost);
            l->tag=block; l->state=State::S; l->dirty=false;
        }
        if(write) {l->data=*write;l->dirty=true;}
        c.touch(*l); return l->data;
    }
    void validate(const Request& r) const {
        require(r.address%8==0 && r.address/8<memory.size(),"address must be aligned and in range");
    }
    Word access(unsigned id,const Request& r,Word& cost) {
        Word block=r.address/(8*cfg.line_words), offset=(r.address/8)%cfg.line_words;
        auto& c=private_caches[id]; auto* l=c.find(block);
        cost=c.latency();
        bool hit=l && (!r.store || l->state==State::M);
        if(hit) ++c.stats.hits;
        else {
            ++c.stats.misses; if(l) ++c.stats.upgrades; else ++c.stats.data_misses; cost+=cfg.probe_latency;
            if(!l) {
                l=&c.victim(block);
                if(l->state==State::M) {++c.stats.writebacks;storage(0,l->tag,&l->data,cost);}
                l->state=State::I;
            }
            std::optional<std::vector<Word>> owner_data;
            for(unsigned j=0;j<cfg.clients;++j) if(j!=id) {
                if(auto* other=private_caches[j].find(block)) {
                    if(other->state==State::M) {
                        owner_data=other->data;
                        if(!r.store) storage(0,block,&other->data,cost);
                    }
                    other->state=r.store?State::I:State::S;
                }
            }
            if(l->state==State::I) l->data=owner_data?*owner_data:storage(0,block,nullptr,cost);
            l->tag=block; l->state=r.store?State::M:State::S;
        }
        c.touch(*l);
        Word index=r.address/8;
        if(r.store) {l->data[offset]=r.value; reference[index]=r.value;}
        else require(l->data[offset]==reference[index],"load/reference mismatch");
        return l->data[offset];
    }
public:
    std::vector<Cache> private_caches, shared;
    std::vector<Completion> completions;
    Word cycle=0, contention_cycles=0;
    explicit Simulator(Config c):cfg(c),memory(c.memory_words),reference(c.memory_words),queues(c.clients),pending(c.clients) {
        require(c.clients && c.line_words && !(c.line_words&(c.line_words-1)) && c.memory_words && c.memory_words%c.line_words==0 && c.memory_latency && c.probe_latency,"invalid configuration");
        for(unsigned i=0;i<c.clients;++i) private_caches.emplace_back(c.private_cache,c.line_words);
        for(auto g:c.shared) shared.emplace_back(g,c.line_words);
    }
    void enqueue(unsigned id,Request r) {require(id<cfg.clients,"invalid client");validate(r);queues[id].push_back(r);}
    bool tick() {
        bool work=false;
        for(unsigned i=0;i<cfg.clients;++i) if(pending[i] && pending[i]->due==cycle) {
            auto p=*pending[i];completions.push_back({i,p.request,p.result,p.accepted,cycle});pending[i].reset();
        }
        if(cycle>=fabric_until) locked_block.reset();
        for(unsigned k=0;k<cfg.clients;++k) {
            unsigned id=(arbiter+k)%cfg.clients;
            if(pending[id] || queues[id].empty() || queues[id].front().earliest>cycle) continue;
            auto r=queues[id].front(); Word block=r.address/(8*cfg.line_words);
            auto* l=private_caches[id].find(block);
            bool local=l && (!r.store || l->state==State::M);
            // A pending transaction locks its line; unrelated local hits overlap.
            if((locked_block && *locked_block==block) || (!local && cycle<fabric_until)) {++contention_cycles;continue;}
            Word cost=0;auto value=access(id,r,cost);
            pending[id]=Pending{r,value,cycle,cycle+cost};queues[id].pop_front();
            if(!local) {fabric_until=cycle+cost;locked_block=block;}
        }
        arbiter=(arbiter+1)%cfg.clients;
        check();
        for(unsigned i=0;i<cfg.clients;++i) work=work || pending[i].has_value() || !queues[i].empty();
        ++cycle;return work;
    }
    void run(Word limit=10000000) { while(tick()) require(cycle<limit,"cycle limit exceeded"); }
    void check() {
        for(unsigned i=0;i<cfg.clients;++i) for(auto& l:private_caches[i].lines) if(l.state!=State::I) {
            for(unsigned w=0;w<cfg.line_words;++w) require(l.data[w]==reference[l.tag*cfg.line_words+w],"stale private data");
            for(unsigned j=i+1;j<cfg.clients;++j) if(auto* o=private_caches[j].find(l.tag)) require(l.state!=State::M && o->state!=State::M,"multiple ownership");
        }
    }
    Word flush() {
        for(unsigned i=0;i<cfg.clients;++i) require(!pending[i] && queues[i].empty(),"flush requires quiescence");
        Word cost=0;
        for(auto& c:private_caches) for(auto& l:c.lines) if(l.state==State::M) {storage(0,l.tag,&l.data,cost);l.state=State::S;}
        for(unsigned i=0;i<shared.size();++i) for(auto& l:shared[i].lines) if(l.state!=State::I && l.dirty) {storage(i+1,l.tag,&l.data,cost);l.dirty=false;}
        require(memory==reference,"flush/reference mismatch");return cost;
    }
};
}
