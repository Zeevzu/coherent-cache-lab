import pathlib,sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'benchmarks'))
from parameter_sweep import *
from real_traces import measure
# Independently specified traffic semantics.
for policy,reads,writes,traffic in [('wb_wa',1,0,64),('wt_wa',1,1,72),('wt_nwa',0,1,8)]:
    h=Hierarchy(dict(BASELINE,write_policy=policy));h.access(0,0,'store')
    assert (h.reads,h.writes,h.bytes)==(reads,writes,traffic)
# Dirty eviction travels downstream without fetching old data.
h=Hierarchy(dict(BASELINE,l1_ways=1,l2_ways=2))
for i in range(4):h.access(0,i*4096,'store')
assert h.writes==2 and h.reads==4
# LRU vs FIFO distinguish a hit refreshing recency.
for policy,expected in [('lru',True),('fifo',False)]:
    h=Hierarchy(dict(BASELINE,replacement=policy,l1_ways=2))
    for line in [0,128,0,256]:h.access(0,line)
    assert (0 in h.caches[0][0])==expected
# Match the prior analyzer on identical real reference streams.
for name in FILES:
    raw=download(name);refs=decode(raw)
    old=measure([(a//64,w) for a,w in refs],[(16,4),(256,8)])
    new=Hierarchy(BASELINE).measure(refs)
    assert abs(old['memory_reads_per_1000_accesses']-new['memory_reads_per_1000'])<1e-10
print('PASS: write policies, dirty evictions, replacement and prior-baseline equivalence')
