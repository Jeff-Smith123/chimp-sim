"""Make an independent 5.9 build, leaving the project it came from read-only."""
import argparse
import difflib
import hashlib
import json
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
WORK = ROOT / 'build' / 'Perf59'
PROJECT = WORK / 'unreal'
BASE = WORK / 'pristine'
MANIFEST = WORK / 'snapshot.json'
PATCH = HERE / 'engine.patch'
TREES = ('Config', 'Content', 'Source')


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def files(root):
    yield Path('Primal.uproject')
    yield Path('Build.ps1')
    for name in TREES:
        for path in sorted((root / name).rglob('*')):
            if path.is_file():
                yield path.relative_to(root)


def snapshot(src):
    if WORK.exists():
        raise SystemExit(f'{WORK} already exists. Use verify or sync.')
    if json.loads((src / 'Primal.uproject').read_text())['EngineAssociation'] != '5.9':
        raise SystemExit('Requires Unreal 5.9.')
    sums = {}
    for path in files(src):
        origin, target = src / path, PROJECT / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(origin, target)
        if path.parts[0] != 'Content':
            (BASE / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(target, BASE / path)
        sums[path.as_posix()] = digest(target)
    MANIFEST.write_text(json.dumps(dict(source=str(src), files=sums), indent=2))
    print(f'Copied {len(sums)} files to {PROJECT}')


def verify():
    data = json.loads(MANIFEST.read_text())
    src = Path(data['source'])
    edits, links, npc = [], [], []
    for name, initial in data['files'].items():
        if not (src / name).exists() or digest(src / name) != initial:
            edits.append(name)
        elif (PROJECT / name).samefile(src / name):
            links.append(name)
        if 'PrimalTroop' in name and digest(PROJECT / name) != initial:
            npc.append(name)
    print(f"{len(data['files'])} inputs, {len(edits)} changed upstream, {len(links)} linked, {len(npc)} changed troop files")
    if edits:
        print('Upstream changes since snapshot:', edits[:12])
    if links or npc:
        raise SystemExit('Isolation check failed.')


def sync():
    for path in (HERE / 'Source').glob('*'):
        dest = PROJECT / 'Source' / 'Primal' / path.name
        if path.is_file() and (not dest.exists() or path.read_bytes() != dest.read_bytes()):
            if (BASE / 'Source' / 'Primal' / path.name).exists():
                raise SystemExit(f'Would overwrite upstream file {path.name}')
            shutil.copyfile(path, dest)


def export():
    pieces = []
    for p in sorted(BASE.rglob('*')):
        if p.is_file():
            rel = p.relative_to(BASE)
            modified = (PROJECT / rel).read_text(encoding='utf-8').splitlines(True)
            old = p.read_text(encoding='utf-8').splitlines(True)
            if old != modified:
                if 'Troop' in p.name:
                    raise SystemExit('Excluded troop file')
                print(rel)
                name = rel.as_posix()
                pieces.extend(difflib.unified_diff(old, modified, 'a/' + name, 'b/' + name))
    PATCH.write_text(''.join(pieces), encoding='utf-8', newline='\n')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action', choices=('snapshot', 'verify', 'sync', 'export'))
    cli.add_argument('--source', type=Path, default=ROOT / 'build' / 'ClaudeSpeed' / 'unreal')
    args = cli.parse_args()
    if args.action == 'snapshot':
        snapshot(args.source.resolve())
    else:
        if not MANIFEST.exists() or WORK.resolve() != WORK:
            raise SystemExit('Expected a private snapshot.')
        {'verify': verify, 'sync': sync, 'export': export}[args.action]()

