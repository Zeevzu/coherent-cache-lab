"""One-factor-at-a-time real-trace locality and synthetic multicore study."""
import collections,hashlib,json,pathlib,random,subprocess,tempfile
from real_traces import ROOT,FILES,BASE,RECORD,download
BASELINE=dict(line_bytes=64,l1_ways=4,l2_ways=8,replacement='lru',write_policy='wb_wa',seed=1,warmup=10000,instructions=200000)
class Hierarchy:
    def __init__(self,p):
        self.p=p;self.caches=[{},{}];self.rng=random.Random(p['seed']);self.reads=self.writes=self.bytes=0;self.hits=[0,0];self.misses=[0,0]
    def access(self,level,line,kind='read'):
        p=self.p;b=p['line_bytes']
        if level==2:
            if kind=='read':self.reads+=1;self.bytes+=b
            else:self.writes+=1;self.bytes+= b if kind=='full' else 8
            return
        ways=p['l1_ways'] if level==0 else p['l2_ways'];sets=(16 if level==0 else 256)*1024//b//ways
        bucket=self.caches[level].setdefault(line%sets,collections.OrderedDict())
        hit=line in bucket
        (self.hits if hit else self.misses)[level]+=1
        if not hit and kind=='store' and p['write_policy']=='wt_nwa':
            self.access(level+1,line,'store');return
        if not hit:
            if len(bucket)==ways:
                victim=self.rng.choice(list(bucket)) if p['replacement']=='random' else next(iter(bucket))
                dirty=bucket.pop(victim)
                if dirty:self.access(level+1,victim,'full')
            if kind!='full':self.access(level+1,line,'read')
            bucket[line]=False
        if p['replacement']=='lru':bucket.move_to_end(line)
        if kind!='read':
            if p['write_policy']=='wb_wa':bucket[line]=True
            else:self.access(level+1,line,kind)
    def measure(self,refs):
        warm=min(self.p['warmup'],len(refs)-1)
        for i,(address,write) in enumerate(refs):
            if i==warm:self.reads=self.writes=self.bytes=0;self.hits=[0,0];self.misses=[0,0]
            self.access(0,address//self.p['line_bytes'],'store' if write else 'read')
        n=len(refs)-warm
        return dict(accesses=n,memory_reads_per_1000=1000*self.reads/n,memory_writes_per_1000=1000*self.writes/n,memory_bytes_per_access=self.bytes/n,l1_miss_rate=self.misses[0]/n)
def decode(raw):
    refs=[]
    for rec in RECORD.iter_unpack(raw):
        refs.extend((a,False) for a in rec[11:15] if a)
        refs.extend((a,True) for a in rec[9:11] if a)
    return refs

def cases():
    yield 'baseline',BASELINE.copy()
    for key,values in [('l1_ways',[1,2,8]),('l2_ways',[2,4,16]),('line_bytes',[32,128]),('replacement',['fifo','random']),('write_policy',['wt_wa','wt_nwa']),('warmup',[0,20000]),('instructions',[50000,100000])]:
        for value in values:
            seeds=[1,2,3] if value=='random' else [1]
            for seed in seeds:yield f'{key}={value}'+(f':seed={seed}' if value=='random' else ''),dict(BASELINE,**{key:value,'seed':seed})

def multicore():
    out=[]
    with tempfile.TemporaryDirectory() as td:
        td=pathlib.Path(td)
        for clients in [1,2,4,8]:
            for workload in ['private_hot','shared_writes']:
                config=td/'config';trace=td/'trace'
                config.write_text(f'clients {clients}\nline_words 8\nprivate 64 4 1\nshared 512 8 8\nmemory_words 65536\nmemory_latency 100\nprobe_latency 2\n')
                trace.write_text('\n'.join(f'{i%clients} 0 '+(f'R {(i%clients)*64}' if workload=='private_hot' else f'W 0 {i}') for i in range(clients*1000))+'\n')
                result=json.loads(subprocess.check_output([str(ROOT/'build/cachelab'),str(config),str(trace)]))
                out.append(dict(clients=clients,workload=workload,metrics=result))
    return out

def main():
    result={'baseline':BASELINE,'method':'one factor at a time; fixed 16 KiB L1 and 256 KiB L2; inferred 8-byte partial store traffic','workloads':{},'multicore':[]}
    for name in FILES:
        raw=download(name);rows={}
        for label,p in cases():
            refs=decode(raw[:p['instructions']*64]);rows[label]=dict(parameters=p,metrics=Hierarchy(p).measure(refs))
        result['workloads'][name]=dict(url=BASE+name,sha256=hashlib.sha256(raw).hexdigest(),cases=rows)
        print('finished',name,flush=True)
    result['multicore']=multicore()
    (ROOT/'results/parameter-sweep.json').write_text(json.dumps(result,indent=2)+'\n')
    for label,_ in cases():
        print(label,[(round(w['cases'][label]['metrics']['memory_reads_per_1000'],2),round(w['cases'][label]['metrics']['memory_bytes_per_access'],2)) for w in result['workloads'].values()])
    for row in result['multicore']:print(row['clients'],row['workload'],row['metrics']['throughput_ops_per_cycle'])
if __name__=='__main__':main()
