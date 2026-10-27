#include "simulator.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace cachelab;
int main(int argc,char** argv) {
 try {
  require(argc==3,"usage: cachelab CONFIG TRACE");
  Config c; c.shared.clear(); std::ifstream config(argv[1]); require(bool(config),"cannot open config");
  std::string row;
  while(std::getline(config,row)) {
   row=row.substr(0,row.find('#'));std::istringstream in(row);std::string key; if(!(in>>key)) continue;
   if(key=="private" || key=="shared") {Geometry g;require(bool(in>>g.sets>>g.ways>>g.latency),"expected sets ways latency");if(key=="private")c.private_cache=g;else c.shared.push_back(g);}
   else {unsigned v;require(bool(in>>v),"expected integer");if(key=="clients")c.clients=v;else if(key=="line_words")c.line_words=v;else if(key=="memory_words")c.memory_words=v;else if(key=="memory_latency")c.memory_latency=v;else if(key=="probe_latency")c.probe_latency=v;else throw std::runtime_error("unknown config key");}
   std::string extra;require(!(in>>extra),"extra config field");
  }
  Simulator sim(c);std::ifstream trace(argv[2]);require(bool(trace),"cannot open trace");
  while(std::getline(trace,row)) {
   row=row.substr(0,row.find('#'));std::istringstream in(row);unsigned id; if(!(in>>id)) {require(in.eof(),"invalid trace");continue;}
   Request r;char op;require(bool(in>>r.earliest>>op>>r.address),"trace: client earliest R|W address [value]");require(op=='R'||op=='W',"invalid operation");r.store=op=='W';if(r.store)require(bool(in>>r.value),"missing store value");std::string extra;require(!(in>>extra),"extra trace field");sim.enqueue(id,r);
  }
  sim.run();Word flush_cycles=sim.flush(),total=0;for(auto x:sim.completions)total+=x.completed-x.accepted;
  auto elapsed=sim.completions.empty()?0:sim.completions.back().completed;
  std::cout<<"{\"operations\":"<<sim.completions.size()<<",\"elapsed_cycles\":"<<elapsed<<",\"latency_sum\":"<<total<<",\"blocked_client_cycles\":"<<sim.contention_cycles<<",\"flush_service_cycles\":"<<flush_cycles<<",\"shared_levels\":"<<sim.shared.size()<<"}\n";
 } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
