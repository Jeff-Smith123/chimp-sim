"""Install the separate, version-matched PRIMAL character files without replacing edits."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("pack", type=Path, help="Folder containing characters.json")
args = parser.parse_args()
pack = args.pack.resolve()
manifest = json.loads((pack / "characters.json").read_text(encoding="utf-8"))
engine = json.loads((root / "unreal/Primal.uproject").read_text())["EngineAssociation"]
if manifest["engine"] != engine:
    raise SystemExit(f"Expected the UE {engine} pack, got {manifest['engine']}")
allowed = ("unreal/Content/Primal/Character/", "unreal/Intermediate/Western/",
           "capture/out/ChimpModels/", "assets/")
extensions = {".blend", ".npz", ".png", ".fbx", ".uasset", ".bin"}
pending = []
for path, checksum in manifest["files"].items():
    source = (pack / path).resolve()
    dest = (root / path).resolve()
    if (not path.startswith(allowed) or dest.suffix not in extensions
            or not source.is_relative_to(pack) or not dest.is_relative_to(root)
            or dest.relative_to(root).as_posix() != path or ":" in path):
        raise SystemExit(f"Invalid path {path}")
    if hashlib.sha256(source.read_bytes()).hexdigest() != checksum:
        raise SystemExit(f"Damaged pack file {path}")
    if dest.exists():
        if hashlib.sha256(dest.read_bytes()).hexdigest() != checksum:
            raise SystemExit(f"Local edits found in {path}. Back them up before installing.")
    else:
        pending.append((source, dest))
for source, dest in pending:
    dest.parent.mkdir(parents=True, exist_ok=True)
    with source.open("rb") as src, dest.open("xb") as dst:
        shutil.copyfileobj(src, dst)
print(f"UE {engine} verified {len(manifest['files'])} files, installed {len(pending)}.")
