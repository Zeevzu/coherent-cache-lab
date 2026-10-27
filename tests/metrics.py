"""Reproducible synthetic performance smoke tests, not application benchmarks."""
import json, pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
results={}
with tempfile.TemporaryDirectory() as tmp:
    tmp=pathlib.Path(tmp)
    for name,lines in {
        'hot_reads':[f'{i%2} 0 R {(i%2)*64}' for i in range(2000)],
        'stream_reads':[f'{i%2} 0 R {i*64}' for i in range(2000)],
        'shared_writes':[f'{i%2} 0 W 0 {i}' for i in range(2000)],
        'empty':[]
    }.items():
        trace=tmp/'trace';trace.write_text('\n'.join(lines)+'\n')
        data=json.loads(subprocess.check_output([str(root/'build/cachelab'),str(root/'examples/two-level.cfg'),str(trace)]))
        assert data['operations']==len(lines)
        assert sum(x['operations'] for x in data['clients'])==len(lines)
        if lines:
            assert data['throughput_ops_per_cycle']==round(len(lines)/data['elapsed_cycles'],10) or abs(data['throughput_ops_per_cycle']-len(lines)/data['elapsed_cycles'])<1e-9
            assert data['p50_latency_cycles']<=data['p95_latency_cycles']<=data['p99_latency_cycles']<=data['p100_latency_cycles']
        else:
            assert data['mean_latency_cycles'] is None and data['throughput_ops_per_cycle'] is None
        results[name]=data
assert results['hot_reads']['throughput_ops_per_cycle']>results['stream_reads']['throughput_ops_per_cycle']
assert all(c['data_miss_rate']==1 for c in results['stream_reads']['clients'])
assert sum(c['data_misses'] for c in results['hot_reads']['clients'])==2
(root/'results/synthetic-performance.json').write_text(json.dumps(results,indent=2)+'\n')
for name,r in results.items():
    print(name,r['elapsed_cycles'],r['throughput_ops_per_cycle'],r['mean_latency_cycles'],r['p95_latency_cycles'],r['blocked_client_cycles'])
