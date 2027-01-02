"""Run against the compiled tests/density.cpp executable. Each row uses the same seed locations."""
import json
import statistics
import subprocess
import sys

def run(binary,mode):
    rows=[]
    for seed in (1,2,3):
        raw=subprocess.check_output([binary,"2",str(seed),mode],timeout=30,text=True)
        rows.extend(json.loads(row) for row in raw.splitlines())
    return rows

def report(rows):
    for district in sorted({row["district"] for row in rows}):
        group=[r for r in rows if r["district"]==district]
        sums=lambda key:sum(r[key] for r in group)
        mean=lambda key:round(statistics.mean(r[key] for r in group),2)
        counts=list(map(sum,zip(*(r["reject"] for r in group))))
        eligible=sum(counts)-counts[1]
        result={key:mean(key) for key in ("avg","local","outer","corridor","lane_km","all_km","flow","delta")}
        result.update(district=district,mode=group[0]["mode"],per_km=round(sums("corridor")/sums("lane_km"),2),
                      empty_pct=round(100*sums("empty")/sums("batches"),1),
                      range_pct=round(100*counts[1]/sum(counts),1),
                      in_range_pct=dict(zip(("valid","visible","blocked","pressure","spacing"),
                         [round(100*c/eligible,1) for c in counts[:1]+counts[2:]])))
        print(json.dumps(result))

if __name__=="__main__":
    for mode in ("base","rate","gap","reach","both","budget","fast","adaptive","seams","joined","pilot"):
        report(run(sys.argv[1],mode))
