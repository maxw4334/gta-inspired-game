"""Offline build hook. Requires FFmpeg with flite and libvorbis.
Run after survey export, or pass --layer <saved map> for World Builder names.
--android emits district/airport tokens only for locations. Use a clean staging directory.
"""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BANKS = {"solace_pd":"rms","port_authority":"slt","county_sheriff":"awb","keys_sheriff":"kal16"}
WORDS = dict(sight="Dispatch, suspect in sight.", lost="Lost visual.", block="Roadblock going up.",
             breakoff="Suspect is gone. Breaking off.", on="on", near="near",
             reply_1="Copy. Units responding.", reply_2="Ten four, units on the way.",
             reply_3="Received. All units advised.", reply_lost="Copy. Holding the perimeter.",
             reply_break="Copy. Return to patrol.")
for speed in (60,80,100,120):
    WORDS[f"speed_{speed}"] = f"Suspect exceeding {speed}."
for d in ("north","south","east","west"):
    WORDS[d+"bound"] = d+"bound"

def safe(key):
    if not re.fullmatch(r"[A-Za-z0-9_-]+", key):
        raise ValueError(f"Invalid audio identifier {key!r}")
    return key

def read(path):
    return json.loads(path.read_text(encoding="utf8"))

def manifest(folder, layer):
    streets = {}
    for row in read(folder/"roads.json")["streets"]:
        key = safe(row["id"])
        if key in streets:
            raise ValueError(f"Duplicate street {key}")
        streets[key] = dict(text=row["display_name"], clip=safe(row["tts_clip_id"] or key+"_custom"),
                            district=row["district_id"])
    if layer:
        for row in read(layer).get("streets",[]):
            if not row.get("root"):
                continue
            key = safe(row["id"])
            streets[key] = dict(text=(row["root"]+" "+row.get("suffix","")).strip(),clip=key+"_custom",
                                district=streets.get(key,{}).get("district",""))
    tokens = {"locations/"+safe(d["id"]):d["name"] for d in read(folder/"districts.json")}
    tokens["locations/airport"]="Port Solace International Airport"
    for v in read(ROOT/"data/vehicles.json")["vehicles"]:
        tokens["models/"+safe(v["id"])]=v["name"]
        tokens["types/"+safe(v["style"])]=v["style"].replace("_"," ")
    for color in "black white gray silver red blue green yellow orange brown purple pink gold tan".split():
        tokens["colors/"+color]=color
    sample={}
    if folder.name=="port_solace":
        sample=dict(street_id="psia0",agency="port_authority",direction="eastbound",
                    destination="Port Solace International Airport",cue="sight")
    return dict(sample=sample,streets=streets, tokens=tokens, agencies={
        k:dict(officer=v,dispatcher=list(BANKS.values())[(i+1)%4],words=WORDS)
        for i,(k,v) in enumerate(BANKS.items())})

def encode(text,voice,path,tmp):
    path.parent.mkdir(parents=True,exist_ok=True)
    digest=hashlib.sha256((text+"|"+voice).encode()).hexdigest()
    cache=path.with_suffix(".sha256")
    if path.exists() and cache.exists() and cache.read_text()==digest:
        return
    (tmp/"line.txt").write_text(text,encoding="utf8")
    subprocess.run(["ffmpeg","-loglevel","error","-y","-f","lavfi","-i",
                    f"flite=textfile=line.txt:voice={voice}","-ar","24000","-ac","1",
                    "-c:a","libvorbis","-q:a","3","line.ogg"],cwd=tmp,check=True)
    shutil.copyfile(tmp/"line.ogg",path)
    cache.write_text(digest)

def run(a):
    folder=ROOT/"maps"/safe(a.map)
    m=manifest(folder,a.layer)
    if a.manifest:
        a.manifest.write_text(json.dumps(m,indent=2)+"\n",encoding="utf8")
        return
    out=a.output.resolve()
    with tempfile.TemporaryDirectory() as tmp:
        for agency,bank in m["agencies"].items():
            base=out/"data/sounds/dispatch"/agency
            for token,line in {**m["tokens"],**bank["words"]}.items():
                if a.only or (a.android and token.startswith(("colors/","models/","types/"))):
                    continue
                voice=bank["dispatcher" if token.startswith("reply_") else "officer"]
                encode(line,voice,base/(token+".ogg"),Path(tmp))
            if a.android:
                continue
            for key,row in m["streets"].items():
                if a.only and key not in a.only:
                    continue
                path=base/"streets"/(row["clip"]+".ogg")
                encode(row["text"],bank["officer"],path,Path(tmp))
                if agency=="solace_pd":
                    canonical=out/"maps"/a.map/"audio/streets"/(key+".ogg")
                    canonical.parent.mkdir(parents=True,exist_ok=True)
                    if not canonical.exists() or canonical.read_bytes()!=path.read_bytes():
                        shutil.copyfile(path,canonical)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--map",default="port_solace")
    p.add_argument("--layer",type=Path)
    p.add_argument("--manifest",type=Path)
    p.add_argument("--output",type=Path,default=ROOT)
    p.add_argument("--android",action="store_true")
    p.add_argument("--only",nargs="+")
    p.add_argument("--watch",action="store_true")
    a=p.parse_args()
    while True:
        run(a)
        if not a.watch:break
        time.sleep(2)
