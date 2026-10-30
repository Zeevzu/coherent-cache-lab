import pathlib,sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'benchmarks'))
from real_traces import RECORD,references,measure,Cache
record=RECORD.pack(1,0,0,0,0,0,0,0,0,128,0,64,0,0,0)
assert list(references(record))==[(1,False),(2,True)]
assert measure([(0,False)]*100,[(1,1),(1,1)])['memory_reads']==0
assert measure([(i,False) for i in range(100)],[(1,1),(1,1)])['memory_reads']==80
c=Cache(1,1)
assert c.access(0,True)==(False,None)
assert c.access(16)==(False,0)
print('PASS')
