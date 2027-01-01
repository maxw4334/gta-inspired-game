"""Run from checkout root with Python 3.10+, FFmpeg/flite and libvorbis."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

manifest=json.loads(Path("data/spoken_tokens.json").read_text())
sample=manifest["sample"]
sid=sample["street_id"]
streets=json.loads(Path("data/streets.json").read_text())
run=[e for e in streets["edges"] if e[0]==sid]
assert len(run)==4 and all(a[0]<b[0] for _,a,b in run)
assert all(a[2]==b[1] for a,b in zip(run,run[1:]))
assert run[-1][2]==[1555,2,-893]
assert manifest["streets"][sid]["text"]=="Solace Airport Expressway"
assert len(manifest["streets"])==171
assert sample["agency"]=="port_authority"
with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp)
    cmd=[sys.executable,"tools/bake_dispatch.py","--output",tmp,"--only",sid]
    subprocess.run(cmd,check=True)
    street=base/"maps/port_solace/audio/streets/psia0.ogg"
    original=street.read_bytes()
    assert original.startswith(b"OggS")
    copies=list(base.glob("data/sounds/dispatch/*/streets/psia0.ogg"))
    assert len({p.read_bytes() for p in copies})==4
    stamp=street.stat().st_mtime_ns
    subprocess.run(cmd,check=True)
    assert street.stat().st_mtime_ns==stamp
    layer=base/"map.json"
    layer.write_text(json.dumps({"streets":[dict(id=sid,root="Test Terminal",suffix="Drive")]}))
    subprocess.run(cmd+["--layer",str(layer)],check=True)
    assert street.read_bytes()!=original
print("Airport approach, four banks, cached bake and rename passed")
