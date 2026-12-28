"""Compare the trials of a -SpeedStudy run (see unreal/Source/Primal/PrimalSpeed.inl).

Each trial is set against the untouched game measured just before and just
after it, so that drift drops out. The figure after +- is how far the rounds
disagree. A gain smaller than that is not a gain.
"""
import argparse
import csv
from collections import defaultdict
import numpy as np


def load(path):
    """{(place, round, slot): (trial, median frame, GPU, game and render thread time in ms)}"""
    rows, names = defaultdict(list), {}
    with open(path, newline='', encoding='utf-8-sig') as f:
        for r in csv.DictReader(f):
            key = int(r['Place']), int(r['Round']), int(r['Slot'])
            names[key] = r['Trial']
            rows[key].append([float(r[k]) for k in ('FrameTime', 'GPUTime', 'GameThreadTime', 'RenderThreadTime')])
    return {key: (names[key], np.median(values, axis=0)) for key, values in rows.items()}


def saved(data, place):
    """{trial: milliseconds saved in each round, with frame and GPU time in columns}"""
    out = defaultdict(list)
    for (p, turn, slot), (trial, time) in data.items():
        around = [data.get((p, turn, slot+k)) for k in (-1, 1)]
        if p == place and trial != 'base' and all(around):
            out[trial].append((around[0][1]+around[1][1])[:2]/2-time[:2])
    return {trial: np.array(gain) for trial, gain in out.items()}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv_file')
    data = load(parser.parse_args().csv_file)
    places = sorted({p for p, _, _ in data})
    for place in places:
        base = np.array([time for key, (trial, time) in data.items() if key[0] == place and trial == 'base'])
        frame, gpu, game, render = np.median(base, axis=0)
        print(f'Place {place}: {1000/frame:.1f} fps, frame {frame:.2f} ms (drifts by {np.ptp(base[:, 0]):.2f}), '
              f'GPU {gpu:.2f}, game {game:.2f}, render {render:.2f}')
        for trial, gain in sorted(saved(data, place).items(), key=lambda g: -np.median(g[1][:, 1])):
            mid, spread = np.median(gain, axis=0), np.ptp(gain, axis=0)/2
            print(f'  {trial:24s} GPU saves {mid[1]:+.2f} +-{spread[1]:.2f} ms   frame saves {mid[0]:+.2f} +-{spread[0]:.2f} ms')
