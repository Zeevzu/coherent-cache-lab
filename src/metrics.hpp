#pragma once
#include "simulator.hpp"
#include <ostream>
#include <iomanip>
#include <cmath>
namespace cachelab {
inline void ratio(std::ostream& out, double n, double d) {if(d)out<<n/d;else out<<"null";}
inline void report(const Simulator& s, std::ostream& out) {
 Word elapsed=s.completions.empty()?0:s.completions.back().completed;
 std::vector<Word> latencies;Word total=0, loads=0, stores=0;
 for(auto& x:s.completions){auto l=x.completed-x.accepted;latencies.push_back(l);total+=l;x.request.store?++stores:++loads;}
 std::sort(latencies.begin(),latencies.end());
 out<<std::setprecision(10)<<"{\n  \"schema_version\":1,\n  \"model\":\"atomic_transaction_timing\",\n  \"operations\":"<<latencies.size()<<",\n  \"loads\":"<<loads<<",\n  \"stores\":"<<stores<<",\n  \"elapsed_cycles\":"<<elapsed<<",\n  \"throughput_ops_per_cycle\":";ratio(out,latencies.size(),elapsed);
 out<<",\n  \"mean_latency_cycles\":";ratio(out,total,latencies.size());
 for(unsigned p:{50,95,99,100}) {out<<",\n  \"p"<<p<<"_latency_cycles\":";if(latencies.empty())out<<"null";else out<<latencies[(p*latencies.size()+99)/100-1];}
 out<<",\n  \"blocked_client_cycles\":"<<s.contention_cycles<<",\n  \"mean_blocked_clients\":";ratio(out,s.contention_cycles,elapsed);
 out<<",\n  \"clients\":[";
 for(unsigned id=0;id<s.private_caches.size();++id){if(id)out<<',';Word n=0,t=0;for(auto& x:s.completions)if(x.client==id){++n;t+=x.completed-x.accepted;}auto st=s.private_caches[id].stats;out<<"{\"id\":"<<id<<",\"operations\":"<<n<<",\"mean_latency_cycles\":";ratio(out,t,n);out<<",\"data_misses\":"<<st.data_misses<<",\"permission_upgrades\":"<<st.upgrades<<",\"data_miss_rate\":";ratio(out,st.data_misses,st.hits+st.misses);out<<",\"writebacks\":"<<st.writebacks<<'}';}
 out<<"],\n  \"shared\":[";
 for(unsigned i=0;i<s.shared.size();++i){if(i)out<<',';auto st=s.shared[i].stats;out<<"{\"level_index\":"<<i<<",\"read_hits\":"<<st.hits<<",\"read_misses\":"<<st.misses<<",\"read_miss_rate\":";ratio(out,st.misses,st.hits+st.misses);out<<",\"writebacks\":"<<st.writebacks<<'}';}
 out<<"]\n}\n";
}
}
