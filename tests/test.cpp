#include "simulator.hpp"
#include <iostream>
#include <random>
using namespace cachelab;
int main() {
 try {
  for(unsigned depth=0;depth<4;++depth) {
   Config c;c.clients=4;c.private_cache={2,2,1};c.memory_words=256;c.shared.assign(depth,{1,2,3});
   Simulator s(c);std::mt19937 rng(123);
   for(unsigned i=0;i<2000;++i) s.enqueue(rng()%4,{rng()%2!=0,8*(rng()%256),rng(),0});
   s.run();require(s.completions.size()==2000,"lost operations");s.flush();
  }
  Config c;c.clients=2;c.shared.clear();c.memory_latency=10;c.probe_latency=2;
  Simulator s(c);s.enqueue(0,{true,0,42,0});s.enqueue(1,{false,0,0,100});s.run();
  require(s.completions[1].value==42,"dirty read transfer");s.flush();
  Simulator overlap(c);overlap.enqueue(0,{false,0,0,0});overlap.enqueue(1,{false,64,0,0});overlap.enqueue(0,{false,0,0,14});overlap.run();
  require(overlap.contention_cycles>0,"missing contention");
  bool hit_overlap=false;for(auto x:overlap.completions)if(x.client==0 && x.accepted==14 && x.completed==15)hit_overlap=true;
  require(hit_overlap,"local hit did not overlap miss");overlap.flush();
  Config single=c;single.clients=1;Simulator timing(single);timing.enqueue(0,{false,0});timing.enqueue(0,{false,0});timing.run();
  require(timing.completions[0].completed==13 && timing.completions[1].completed==14,"incorrect timing");
  bool rejected=false;try{timing.enqueue(0,{false,3});}catch(...){rejected=true;}require(rejected,"unaligned request accepted");
  std::cout<<"PASS: hierarchy depths, randomized MSI, dirty transfer, overlap, contention, timing, invalid input\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
