"""Photometry on fixed-step Unreal captures. Requires NumPy and OpenCV."""
from pathlib import Path
import sys

import cv2
import numpy as np

WORK = Path(__file__).resolve().parents[1] / 'build' / 'Perf59'


def luma(folder, i):
    image = cv2.imread(str(WORK / folder / f'Speed{i}_base.png'))
    if image is None:
        raise FileNotFoundError(folder)
    return cv2.cvtColor(image, cv2.COLOR_BGR2GRAY).astype(np.float32)


def structural_similarity(x, y):
    def blur(a):
        return cv2.GaussianBlur(a, (11, 11), 1.5)
    u, v = blur(x), blur(y)
    var_x = blur(x*x)-u*u
    var_y = blur(y*y)-v*v
    cov = blur(x*y)-u*v
    c1, c2 = (.01*255)**2, (.03*255)**2
    return np.mean(((2*u*v+c1)*(2*cov+c2))/((u*u+v*v+c1)*(var_x+var_y+c2)))


def compare(reference, tests):
    for i in range(3):
        x = luma(reference, i)
        for folder in tests:
            y = luma(folder, i)
            if y.shape != x.shape:
                raise ValueError('Mismatched render dimensions')
            p5, p95 = np.percentile(y, (5, 95))
            diff = y-x
            l1 = np.abs(diff).mean()
            print(f'{i} {folder:19} mean {np.mean(y):.2f} vs {np.mean(x):.2f}  p5..95 {p5:.0f}..{p95:.0f}'
                  f'  MAE {l1:.2f}  SSIM {structural_similarity(x,y):.4f}  clipped {100*np.mean(y>250):.3f}%')


if __name__ == '__main__':
    compare(sys.argv[1], sys.argv[2:])

