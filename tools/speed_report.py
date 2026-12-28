"""Compare the trials of a -SpeedStudy run (see unreal/Source/Primal/PrimalSpeed.inl).

Each trial is set against the untouched game of the same place and round, so
that slow drift drops out. The last figure of each pair is how far the rounds
disagree. A gain smaller than that is not a gain.
"""
import argparse
import csv
from collections import defaultdict
import numpy as np


def load(path):
    """{(place, trial): {round: median frame, GPU, game and render thread time in ms}}"""
    rows = defaultdict(list)
    with open(path, newline='', encoding='utf-8-sig') as f:
        for r in csv.DictReader(f):
            rows[int(r['Place']), r['Trial'], int(r['Round'])].append(
                [float(r[k]) for k in ('FrameTime', 'GPUTime', 'GameThreadTime', 'RenderThreadTime')])
    out = defaultdict(dict)
    for (place, trial, turn), values in rows.items():
        out[place, trial][turn] = np.median(values, axis=0)
    return out


def saved(data, place, trial):
    """Milliseconds saved, for each round, with frame and GPU time in columns."""
    base, other = data[place, 'base'], data[place, trial]
    return np.array([base[k][:2]-other[k][:2] for k in sorted(base.keys() & other.keys())])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv_file')
    data = load(parser.parse_args().csv_file)
    places = sorted({p for p, _ in data})
    for place in places:
        base = np.array(list(data[place, 'base'].values()))
        frame, gpu, game, render = np.median(base, axis=0)
        print(f'Place {place}: {1000/frame:.1f} fps, frame {frame:.2f} ms (rounds differ by {np.ptp(base[:, 0]):.2f}), '
              f'GPU {gpu:.2f}, game {game:.2f}, render {render:.2f}')
        gains = {t: saved(data, place, t) for p, t in data if p == place and t != 'base'}
        for trial, gain in sorted(gains.items(), key=lambda g: -np.median(g[1][:, 1])):
            mid, spread = np.median(gain, axis=0), np.ptp(gain, axis=0)/2
            print(f'  {trial:24s} GPU saves {mid[1]:+.2f} +-{spread[1]:.2f} ms   frame saves {mid[0]:+.2f} +-{spread[0]:.2f} ms')
