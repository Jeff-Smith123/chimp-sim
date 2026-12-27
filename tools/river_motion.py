"""Check successive *game* PNGs from a fixed-wind or moving-camera take.

For a locked camera, report changes in display luma both across the frame and
in the upper left leaves. For a moving camera estimate bidirectional flow at
half resolution and ignore areas that move out of frame or become occluded.
Always inspect flagged frames. A change can be real motion or lighting.
"""
from pathlib import Path
import argparse
import json
import cv2
import numpy as np


def summary(values, frames):
    values=np.asarray(values)
    i=int(np.argmax(values))
    return dict(median=round(float(np.median(values)),5),
                p95=round(float(np.percentile(values,95)),5),
                peak=round(float(values[i]),5), peak_pair=[frames[i]-1,frames[i]])


def analyse(folder, stem, length, moving, cuts):
    def read(k):
        path=folder/f'{stem}{k:04}.png'
        if not path.is_file():
            raise FileNotFoundError(path)
        x=cv2.imread(str(path),cv2.IMREAD_GRAYSCALE)
        if x is None or x.shape!=shape:
            raise ValueError(f'Damaged or resized frame {k}')
        return cv2.resize(x,None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA) if moving else x

    first=folder/f'{stem}0000.png'
    if not first.exists(): raise FileNotFoundError(first)
    shape=cv2.imread(str(first),cv2.IMREAD_GRAYSCALE).shape
    previous=read(0)
    h,w=previous.shape
    if moving:
        forward=cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_ULTRAFAST)
        reverse=cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_ULTRAFAST)
        grid=np.dstack(np.meshgrid(np.arange(w),np.arange(h))).astype(np.float32)
    frames=[]
    measurements={'mean_absolute_luma':[], 'fraction_over_24':[], 'fraction_valid':[]}
    if not moving:
        measurements['upper_left_over_24']=[]
        measurements['upper_left_mean']=[]
    for i in range(1,length):
        current=read(i)
        if i in cuts:
            previous=current
            continue
        frames.append(i)
        if moving:
            flow=forward.calc(previous,current,None)
            back=reverse.calc(current,previous,None)
            dest=grid+flow
            returned=cv2.remap(back,dest,None,cv2.INTER_LINEAR)
            keep=np.sum((flow+returned)**2,axis=2)<1.5**2
            keep &= np.all((dest>1)&(dest<(w-2,h-2)),axis=2)
            aligned=cv2.remap(current,dest,None,cv2.INTER_LINEAR)
            delta=cv2.absdiff(previous,aligned)[keep]
        else:
            delta=cv2.absdiff(previous,current)
            leaves=delta[int(.09*h):int(.62*h),int(.026*w):int(.22*w)]
            measurements['upper_left_over_24'].append(np.mean(leaves>24))
            measurements['upper_left_mean'].append(leaves.mean())
        if delta.size==0:
            raise ValueError(f'No corresponding pixels in frame {i}. Is this a camera cut?')
        measurements['mean_absolute_luma'].append(delta.mean())
        measurements['fraction_over_24'].append(np.mean(delta>24))
        measurements['fraction_valid'].append(delta.size/(h*w))
        previous=current
    out=dict(stem=stem,source_size=list(shape[::-1]),frames=length,pairs=len(frames),
             excluded_cuts=cuts,motion_compensated=moving,
             units='8-bit display luma. Fractions range from zero to one.')
    for key,series in measurements.items():
        out[key]=summary(series,frames)
    ranks=np.argsort(measurements['fraction_over_24'])[::-1]
    out['inspect']=[int(frames[i]) for i in ranks[:6]]
    return out


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('stem')
    parser.add_argument('length',type=int)
    parser.add_argument('--moving',action='store_true')
    parser.add_argument('--cuts',nargs='*',type=int,default=[])
    parser.add_argument('--out',type=Path)
    args=parser.parse_args()
    cv2.setNumThreads(3)
    result=analyse(args.folder,args.stem,args.length,args.moving,args.cuts)
    text=json.dumps(result,indent=2)
    print(text)
    if args.out:
        args.out.write_text(text+'\n',encoding='utf-8')
