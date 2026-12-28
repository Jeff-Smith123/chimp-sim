"""Run the game's movement and animation code without Unreal.

    python tests/motion/run.py                          the RunChecks() tests, three chimps
    python tests/motion/run.py limbs                    only the checks of walking on limbs
    python tests/motion/run.py measure                  sliding, sinking and jumps in the pose
    python tests/motion/run.py trace 0 walk             the state of every limb, frame by frame
    python tests/motion/run.py film 0 walk side out.mp4 a plain preview film
    python tests/motion/run.py sheet 0 walk side out.png evenly spaced frames of it
    python tests/motion/run.py film 0 canopy lens out.mp4 the route through the limbs as the player sees it

Needs g++ or clang++ and zlib, plus ffmpeg for films. It compiles the real
PrimalMotion.cpp, PrimalPose.cpp and PrimalForest.cpp against Unreal.h, a small
stand-in for the engine's maths. LEVEL=path/to/scene.bin picks another level,
such as a fresh one from tools/valley.py. It does not replace a build and ReviewCharacters
in Unreal, and its films show neither fur nor materials.
"""
from pathlib import Path
import os, re, shutil, subprocess, sys

here = Path(__file__).resolve().parent
root = here.parents[1]
src = root/'unreal/Source/Primal'
out = root/'build/motion'


def function(name, text):
    """Cut one member function out of a file that otherwise needs the engine."""
    start = re.search(r'^\w[\w ]*APrimalPawn::'+name+r'\(', text, re.M).start()
    return text[start:text.index('\n}\n', start)+3]


def build():
    stubs = out/'include'
    stubs.mkdir(parents=True, exist_ok=True)
    sources = [src/f for f in ('PrimalMotion.cpp', 'PrimalPose.cpp', 'PrimalForest.cpp')]
    for f in [src/'PrimalPawn.h', src/'PrimalForest.h', src/'PrimalCoat.h', *sources, *src.glob('Primal*.inl')]:
        for name in re.findall(r'^#include "([^"]+)"', f.read_text(), re.M):
            if not (src/name).exists():
                (stubs/name).parent.mkdir(parents=True, exist_ok=True)
                (stubs/name).write_text('#pragma once\n#include "Unreal.h"\n')
    pawn = (src/'PrimalPawn.cpp').read_text()
    text = '\n'.join(function(n, pawn) for n in ('SelectChimp', 'ResetCoat', 'UpdateCoat'))
    # The packages that exist here are the three rigs in tests/characters.
    text = re.sub(r'USkeletalMesh\* Mesh=.*?;', 'USkeletalMesh* Mesh=LoadChimp(FString(Names[Choice]).substr(11));', text, flags=re.S)
    text = re.sub(r'const FString Path=.*?;', '', text)
    review = (src/'PrimalReview.cpp').read_text()
    text += function('RunChecks', review)+function('RunLimbChecks', review)+function('StartLimbRoute', review)+function('StepLimbRoute', review)+function('StartSwingRoute', review)+function('RunSwingChecks', review)+function('StepSwingRoute', review)
    (stubs/'Extracted.inl').write_text('USkeletalMesh* LoadChimp(const std::string& Name);\n'+text)
    # The forest's own constructor makes engine objects.
    forest = (src/'PrimalForest.cpp').read_text()
    (stubs/'Forest.cpp').write_text(re.sub(r'APrimalForest::APrimalForest\(\)\n\{.*?\n\}\n', '', forest, flags=re.S))
    exe = out/'motion'
    newest = max(f.stat().st_mtime for d in (src, here) for f in d.iterdir())
    if exe.exists() and exe.stat().st_mtime > newest:
        return exe
    compiler = os.environ.get('CXX') or shutil.which('g++') or 'clang++'
    objects, jobs = [], []
    # The Windows compiler refuses a local name that hides another one.
    for f in [sources[0], sources[1], stubs/'Forest.cpp', here/'motion.cpp']:
        objects.append(out/(f.stem+'.o'))
        jobs.append(subprocess.Popen([compiler, '-std=c++20', '-O2', '-fmax-errors=20', '-Wshadow', '-Werror=shadow', '-c', f'-I{stubs}', f'-I{here}', f'-I{src}',
                                      str(f), '-o', str(objects[-1])]))
    if any([j.wait() for j in jobs]):
        sys.exit('compile failed')
    subprocess.run([compiler, *map(str, objects), '-lz', '-o', str(exe)], check=True)
    return exe


if __name__ == '__main__':
    args = sys.argv[1:] or ['checks']
    exe = build()
    if args[0] in ('checks', 'measure', 'limbs', 'route', 'swings'):
        sys.exit(subprocess.run([exe, root, args[0]]).returncode)
    if args[0] in ('trace', 'swing'):
        sys.exit(subprocess.run([exe, root, *args]).returncode)
    kind, chimp, scene, view, name = args
    film = subprocess.Popen([exe, root, 'film', chimp, scene, view], stdout=subprocess.PIPE)
    read = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '640x400', '-r', '30', '-i', '-']
    how = ['-vf', 'select=not(mod(n\\,%s)),scale=480:-1,tile=4x4,format=rgb24' % os.environ.get('EVERY', '8'), '-frames:v', '1'] if kind == 'sheet' else \
        ['-pix_fmt', 'yuv420p', '-crf', '20']
    subprocess.run([*read, *how, name], stdin=film.stdout, check=True)
