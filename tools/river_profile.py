"""Report milliseconds per frame for a Primal -RiverRun or idle CSV."""
import argparse
import csv
import numpy as np

# Shader compilation events in the first frame of a fresh 5.9 install
# can exceed Python's default 128 KiB CSV field limit.
csv.field_size_limit(32*1024*1024)


def report(samples, label, counters):
    data = samples[:, 0]
    p50, p95, p99 = np.percentile(data, [50, 95, 99])
    medians = '   '.join(f'{name} {ms:.1f}' for name, ms in
                         zip(counters[1:], np.median(samples[:, 1:], axis=0)) if ms > 0)
    print(f'{label} ({len(data)} frames)   mean {1000/data.mean():.1f} fps   '
          f'median {1000/p50:.1f} fps   p50/p95/p99 {p50:.2f}/{p95:.2f}/{p99:.2f} ms'
          f'   {medians}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv_file')
    parser.add_argument('--traversal', action='store_true')
    parser.add_argument('--gpu', action='store_true',
                        help='List the most expensive GPU passes from a -csvGpuStats capture')
    args = parser.parse_args()
    with open(args.csv_file, newline='', encoding='utf-8-sig') as f:
        reader = csv.reader(f)
        header = next(reader)
        counters = ['FrameTime'] + [key for key in ('GPUTime', 'GameThreadTime', 'RenderThreadTime')
                                    if key in header]
        passes = [key for key in header if key.startswith('GPU/') and key != 'GPU/Total'] if args.gpu else []
        if args.gpu and not passes:
            parser.error('No GPU passes in this capture. Launch the game with -csvGpuStats.')
        columns = [header.index(key) for key in counters + passes]
        samples = []
        for row in reader:
            if len(row) <= max(columns) or row[columns[0]] == 'FrameTime':
                break
            samples.append([float(row[i]) for i in columns])
    required = 800 if args.traversal else 600
    if len(samples) < required:
        parser.error(f'Only {len(samples)} samples. Use -csvCaptureFrames={required} or more.')
    values = np.asarray(samples)
    times = values[:, :len(counters)]
    if args.traversal:
        # RiverRun starts moving on simulation tick 121. The attachment
        # occurs near tick 420 and is included in the combined timing.
        report(times[120:400], 'Ground', counters)
        report(times[460:800], 'Tree', counters)
        report(times[120:800], 'Combined', counters)
    else:
        report(times[100:600], 'Stationary', counters)
    if passes:
        window = slice(120, 800) if args.traversal else slice(100, 600)
        means = values[window, len(counters):].mean(axis=0)
        print('Mean GPU time per pass (ms, passes may overlap)')
        for i in np.argsort(-means)[:10]:
            print(f'  {means[i]:5.2f}  {passes[i][4:]}')
