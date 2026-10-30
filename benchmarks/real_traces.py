"""Download bounded DPC3 prefixes and measure single-client cache locality.
No instruction timing, data values, physical translation or coherence is inferred.
"""
import collections, hashlib, json, lzma, pathlib, struct, urllib.request
ROOT=pathlib.Path(__file__).resolve().parents[1]
BASE='https://dpc3.compas.cs.stonybrook.edu/champsim-traces/speccpu/'
FILES=['403.gcc-17B.champsimtrace.xz','429.mcf-184B.champsimtrace.xz','470.lbm-1274B.champsimtrace.xz']
RECORD=struct.Struct('<QBB2B4B2Q4Q')
LIMIT=200000
class Cache:
    def __init__(self,kib,ways):
        self.n=kib*1024//64//ways; self.ways=ways
        assert self.n and self.n&(self.n-1)==0
        self.sets={};self.hits=self.misses=self.wb=0
    def access(self,line,write=False):
        bucket=self.sets.setdefault(line%self.n,collections.OrderedDict())
        hit=line in bucket; dirty=bucket.pop(line,False)
        if hit:self.hits+=1
        else:self.misses+=1
        victim=None
        if not hit and len(bucket)==self.ways:
            old,d=bucket.popitem(last=False)
            if d:self.wb+=1;victim=old
        bucket[line]=dirty or write
        return hit,victim

def download(name):
    cache=ROOT/'build/trace-prefixes';cache.mkdir(parents=True,exist_ok=True)
    path=cache/(name+'.raw')
    if not path.exists():
        decoder=lzma.LZMADecompressor();out=bytearray()
        with urllib.request.urlopen(BASE+name,timeout=45) as response:
            while len(out)<LIMIT*64:
                data=response.read(65536)
                if not data:break
                out.extend(decoder.decompress(data))
        raw=bytes(out[:LIMIT*64]);assert len(raw)%64==0 and raw
        path.write_bytes(raw)
    return path.read_bytes()

def references(raw):
    for rec in RECORD.iter_unpack(raw):
        # Read operands before write operands; sizes/values absent in this format.
        for address in rec[11:15]:
            if address:yield address//64,False
        for address in rec[9:11]:
            if address:yield address//64,True

def measure(refs,geometries):
    caches=[Cache(*g) for g in geometries];memory_reads=memory_writes=0
    def access(level,line,write):
        nonlocal memory_reads,memory_writes
        if level==len(caches):
            if write:memory_writes+=1
            else:memory_reads+=1
            return
        hit,victim=caches[level].access(line,write)
        if victim is not None:access(level+1,victim,True)
        # Full-line writeback allocates without read. CPU stores need allocation read.
        if not hit and not write:access(level+1,line,False)
    warm=min(10000,len(refs)//5)
    for i,(line,write) in enumerate(refs):
        if i==warm:
            for c in caches:c.hits=c.misses=c.wb=0
            memory_reads=memory_writes=0
        l1=caches[0];hit,victim=l1.access(line,write)
        if victim is not None:access(1,victim,True)
        if not hit:access(1,line,False)
    count=len(refs)-warm
    return dict(measured_accesses=count,warmup_accesses=warm,memory_reads=memory_reads,memory_writes=memory_writes,memory_reads_per_1000_accesses=1000*memory_reads/count,levels=[dict(hits=c.hits,misses=c.misses,dirty_evictions=c.wb) for c in caches])

def main():
    configs={'L1_16_L2_256':[(16,4),(256,8)],'L1_16_L2_128_L3_128':[(16,4),(128,8),(128,8)],'L1_16_L2_64_L3_128':[(16,4),(64,8),(128,8)],'L1_16_L2_128':[(16,4),(128,8)]}
    result={'format':'ChampSim input_instr, little-endian 64-byte record','instruction_prefix_limit':LIMIT,'metric':'memory reads per 1000 measured data references; lower is better','configurations':configs,'workloads':{}}
    for name in FILES:
        raw=download(name);refs=list(references(raw));assert refs
        r={'url':BASE+name,'prefix_sha256':hashlib.sha256(raw).hexdigest(),'instructions':len(raw)//64,'data_references':len(refs),'results':{}}
        for key,g in configs.items():r['results'][key]=measure(refs,g)
        result['workloads'][name]=r
        print(name,len(raw)//64,len(refs),{k:round(v['memory_reads_per_1000_accesses'],3) for k,v in r['results'].items()},flush=True)
    (ROOT/'results/real-trace-locality.json').write_text(json.dumps(result,indent=2)+'\n')
if __name__=='__main__':main()
