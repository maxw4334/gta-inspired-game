"""Offline queue model. Run from repo root. No Jolt, live spawn rates or frame timing."""
import collections, json, math, random, statistics, subprocess, sys, time
from pathlib import Path

root = Path("maps/port_solace")
data = json.loads((root / "roads.json").read_text())
plan = json.loads((root / "traffic_plan.json").read_text())
nodes = {n["id"]: n["position"][::2] for n in data["nodes"]}
sig = plan["signals"]
cycle = sig["cycle"]
def geometry(street):
    links = [e for e in data["edges"] if e["street_id"] == street]
    return [math.dist(nodes[e["a"]], nodes[e["b"]]) for e in links]

def frontage():
    routes = plan["psia"]["one_way"]
    assert routes[0]["points"][0] == data["psia"]["nodes"][2]
    def length(row):
        return sum(map(math.dist,row["points"],row["points"][1:]))
    for row in routes[1:3]:
        assert routes[0]["points"][-1]==row["points"][0] and row["points"][-1]==routes[3]["points"][0]
        assert any(a[1]-b[1]>=230 and a[0]==b[0] for a,b in zip(row["points"],row["points"][1:]))
    return [length(routes[k]) for k in (0,1,3)]

corridors = {s: geometry(s) for s in sig["corridors"]}
corridors.update(bridge=[math.dist(nodes[a],nodes[b]) for a,b in [("n342","n343"),("n343","n349"),("n349","n350")]],
                 neon=[math.dist(nodes[a],nodes[b]) for a,b in [("n290","n291"),("n291","n273"),("n273","n274")]],
                 airport=frontage())

def simulate(key, lengths, mult, seed, candidate):
    # One second ticks. Capacity is limited by storage, conflict and discharge headway.
    rng=random.Random(seed)
    queues=[collections.deque() for _ in lengths]
    pockets=[collections.deque() for _ in lengths]
    arrivals=collections.deque()
    storage=[max(2,int(x/7.5)) for x in lengths]
    speed=11.5
    offset=[sum(lengths[:i+1])/(sig["wave_mps"] if candidate else 14) for i in range(len(lengths))]
    moving=observed=dead=starve=0
    trend=[]
    blocked=[0]*len(lengths)
    walk=[0]*len(lengths)
    waiting=[0]*len(lengths)
    green=sig["main_green"] if candidate else 15
    for t in range(plan["stress"]["seconds"]):
        if rng.random()<.148*mult:
            arrivals.append(rng.random()<.22)
        if arrivals and len(queues[0])<storage[0]:
            queues[0].append([t+lengths[0]/speed,arrivals.popleft(),0])
        stopped=len(arrivals)
        for i in reversed(range(len(lengths))):
            q=queues[i]
            pocket=pockets[i]
            phase=(t-offset[i])%cycle
            if rng.random()<.08*mult:
                waiting[i]+=1
            if .4<=phase<1.4 and waiting[i]:
                waiting[i]-=min(waiting[i],5)
                walk[i]=t+9
            protected=key=="airport" and candidate
            proceed=protected or phase<green
            if candidate and key=="bridge" and i==1 and len(q)>=storage[i]-2:
                proceed=phase<green+plan["spillback"]["max_extension_s"]
            if candidate and q and q[0][1] and q[0][0]<=t and len(pocket)<int(sig["pocket_m"]/7.5):
                pocket.append(q.popleft())
            full=i+1<len(lengths) and len(queues[i+1])>=storage[i+1]-(1 if key=="bridge" and candidate else 0)
            for line in (q,pocket):
                if not line or line[0][0]>t:continue
                head=line[0]
                if not proceed or (head[1] and t<walk[i] and not protected):continue
                if head[1]:
                    head[2]+=1
                    if head[2]==11:starve+=1
                if t%2:continue
                if not head[1] and full:continue
                line.popleft()
                if not head[1] and i+1<len(lengths):
                    queues[i+1].append([t+lengths[i+1]/speed,rng.random()<.12,0])
            # Count only sustained blocked-box waits on otherwise permitted through moves.
            blocked[i]=blocked[i]+1 if (q and q[0][0]<=t and not q[0][1] and full and proceed) else 0
            dead+=blocked[i]==11
            moving+=sum(c[0]>t for c in q)
            observed+=len(q)+len(pocket)
            stopped+=sum(c[0]<=t for c in q)+len(pocket)
        trend.append(stopped)
    return dict(corridor=key,queue_delta=round(statistics.mean(trend[-60:])-statistics.mean(trend[-120:-60]),2),
                peak=max(trend),flow_pct=round(100*moving/max(1,observed),2),blocked_over_10s=dead,turn_starvation=starve)

def run(mult,seed,candidate):
    start=time.perf_counter()
    rows=[simulate(k,l,mult,seed+i*100,candidate) for i,(k,l) in enumerate(corridors.items())]
    return {"seed":seed,"mult":mult,"candidate":candidate,"rows":rows,
            "model_ms_tick":(time.perf_counter()-start)*1000/plan["stress"]["seconds"]}

if __name__=="__main__":
    if len(sys.argv)==3 and sys.argv[1]=="--bubble":
        for m in plan["stress"]["multipliers"]:
            groups=collections.defaultdict(list)
            for seed in plan["stress"]["seeds"]:
                output=subprocess.check_output([sys.argv[2],str(m),str(seed)],timeout=30,text=True)
                for line in output.splitlines():
                    row=json.loads(line)
                    groups[row["district"]].append(row)
            for district,rows in groups.items():
                avg=lambda k:round(statistics.mean(r[k] for r in rows),5)
                print(json.dumps(dict(district=district,mult=m,active=avg("avg"),peak=max(r["peak"] for r in rows),flow=avg("flow"),blocked=sum(r["blocked"] for r in rows),starved=sum(r["starved"] for r in rows),queue_delta=avg("delta"),ms=avg("ms"))))
        sys.exit(0)
    if len(sys.argv)>1:
        print(json.dumps(run(float(sys.argv[1]),int(sys.argv[2]),bool(int(sys.argv[3])))))
    else:
        for mode in (0,1):
            for m in plan["stress"]["multipliers"]:
                runs=[json.loads(subprocess.check_output([sys.executable,__file__,str(m),str(s),str(mode)],timeout=30))
                      for s in plan["stress"]["seeds"]]
                rows=[r for x in runs for r in x["rows"]]
                print(json.dumps(dict(candidate=bool(mode),mult=m,blocked=sum(r["blocked_over_10s"] for r in rows),
                    worst=max(rows,key=lambda r:r["queue_delta"]),starved=sum(r["turn_starvation"] for r in rows),
                    flow={k:round(statistics.mean(r["flow_pct"] for r in rows if r["corridor"]==k),1) for k in corridors},
                    model_ms=round(statistics.mean(x["model_ms_tick"] for x in runs),3))))
