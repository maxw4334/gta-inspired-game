"""Regenerate the runtime street index from the Port Solace survey."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
roads = json.loads((root / "maps/port_solace/roads.json").read_text())
nodes = {n["id"]: n["position"] for n in roads["nodes"]}
names = {s["id"]: s for s in roads["streets"]}
edges = []
for r in roads["edges"]:
    if r["street_id"] not in names:
        raise ValueError(f"Unknown street on {r['id']}")
    edges.append([r["street_id"], nodes[r["a"]], nodes[r["b"]]])
airport = roads["psia"]
def position(index):
    x, z = airport["nodes"][index]
    return [x, airport["ground"], z]

for edge, sid in zip(airport["edges"], airport["street_ids"], strict=True):
    if sid not in names:
        raise ValueError(f"Unknown airport street {sid}")
    edges.append([sid, position(edge[0]), position(edge[1])])
out = {"streets": roads["streets"], "edges": edges}
(root / "data/streets.json").write_text(json.dumps(out, separators=(",", ":")) + "\n")
