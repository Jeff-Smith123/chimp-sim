"""Summarise frame times on matching simulation steps. Report CPU and GPU separately."""
import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path

folder = Path(__file__).resolve().parents[1] / 'build' / 'Perf59'


def report(path):
    samples = defaultdict(list)
    with path.open(encoding='utf-8-sig', newline='') as source:
        for row in csv.DictReader(source):
            samples[row['Place'], row['Trial']].append(row)
    print(path.stem, 'route trial   n   FPS  mean_ms   p95_ms  GPU_ms  game_ms  draws  RHI_prims')
    for (where, name), rows in sorted(samples.items()):
        spans = [float(r['FrameTime']) for r in rows]
        mean = statistics.fmean(spans)
        p95 = statistics.quantiles(spans, n=100, method='inclusive')[94]
        gpu = statistics.fmean(float(r['GPUTime']) for r in rows)
        game = statistics.fmean(float(r['GameThreadTime']) for r in rows)
        counts = ''
        if 'Draws' in rows[0]:
            draws, prims = (statistics.fmean(int(r[k]) for r in rows) for k in ('Draws', 'Primitives'))
            counts = f' {draws:6.1f} {prims:10.0f}'
        print(f'{where} {name:16} {len(rows):4} {1000/mean:5.1f} {mean:7.2f} {p95:7.2f} {gpu:7.2f} {game:7.2f}{counts}')


if __name__ == '__main__':
    for arg in sys.argv[1:]:
        report(folder / (arg + '.csv'))

