#!/usr/bin/env python3
"""Motion capture -> data/anim/moves.bin, retargeted to the game's skeleton.

  python3 convert.py <100STYLE.zip> <cmu-mocap/data directory>

Sources: 100STYLE (Mason, Starke, Komura; CC BY 4.0) and the CMU Graphics Lab Motion Capture Database (mocap.cs.cmu.edu, free for
all uses), in Bruce Hahne's BVH conversion. File: 30 frames a second. Header, takes, then per frame 140 bytes:
  21 joint rotations relative to the parent joint, smallest three, 3 x 16 bits
  hips above the body's root point: x, y, z (mm); root travel this frame in its own frame: x, z (0.1 mm); turn (0.1 mrad)
  contacts: bit 0 left foot down, bit 1 right; a spare byte
A take is style, loop (1: its end runs on into its start), first frame, frames.
"""
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from bvh import Clip, parse, qinv, qmul, qrot, axis  # noqa: E402

FPS = 30.0
LEG = 0.845          # the game's thigh + shin
HIP_Y, ANKLE = 0.925, 0.083
PELVIS_OVER_HIP = 0.045
STYLES = ["street", "limpL", "limpR", "phone", "pockets", "rushed", "strut"]

# game joint -> (100STYLE, CMU) joint, parent among the game joints
JOINTS = [
    ("pelvis", "Hips", "Hips", -1), ("spine", "Chest2", "LowerBack", 0), ("chest", "Chest4", "Spine1", 1), ("neck", "Neck", "Neck1", 2), ("head", "Head", "Head", 3),
    ("clavL", "LeftCollar", "LeftShoulder", 2), ("uarmL", "LeftShoulder", "LeftArm", 5), ("farmL", "LeftElbow", "LeftForeArm", 6), ("handL", "LeftWrist", "LeftHand", 7),
    ("clavR", "RightCollar", "RightShoulder", 2), ("uarmR", "RightShoulder", "RightArm", 9), ("farmR", "RightElbow", "RightForeArm", 10), ("handR", "RightWrist", "RightHand", 11),
    ("thighL", "LeftHip", "LeftUpLeg", 0), ("shinL", "LeftKnee", "LeftLeg", 13), ("footL", "LeftAnkle", "LeftFoot", 14), ("toeL", "LeftToe", "LeftToeBase", 15),
    ("thighR", "RightHip", "RightUpLeg", 0), ("shinR", "RightKnee", "RightLeg", 17), ("footR", "RightAnkle", "RightFoot", 18), ("toeR", "RightToe", "RightToeBase", 19)]


class Bvh(Clip):  # a CMU file: 120 a second, first frame is the T-pose
    def __init__(self, path, step=4):
        names, parents, offsets, ch, dt, data = parse(open(path, errors="replace").read())
        if 139 <= int(os.path.basename(os.path.dirname(path))) <= 143: step, dt = step // 2, dt * 2  # filmed at 60 a second, whatever the file says: nobody takes 330 steps a minute
        self.names, self.parents, self.offsets, self.fps = names, parents, offsets * 100.0 * 0.056444, 1.0 / (dt * step)
        data = np.concatenate([data[:1], data[2::step]]); n = self.n = len(data); col = 0; self.q, self.p = [], []
        for j, cs in enumerate(ch):
            q = np.zeros((n, 4), np.float32); q[:, 0] = 1; root = np.zeros((n, 3), np.float32)
            for c in cs:
                if c.endswith("position"): root[:, "XYZ".index(c[0])] = data[:, col] * 0.056444
                else: q = qmul(q, axis(c[0], data[:, col]))
                col += 1
            par = parents[j]
            if par < 0: self.q.append(q); self.p.append(root)
            else: self.q.append(qmul(self.q[par], q)); self.p.append(self.p[par] + qrot(self.q[par], np.broadcast_to(self.offsets[j], (n, 3))))


def smooth(x, sigma):
    r = int(np.ceil(sigma * 3)); k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2); k /= k.sum()
    y = np.pad(x, [(r, r)] + [(0, 0)] * (x.ndim - 1), mode="edge")
    return np.apply_along_axis(lambda c: np.convolve(c, k, "valid"), 0, y)


def take(job):
    src, name, style, t0, t1, loop, keep, arc, cmu = job
    if src == "S":
        c = Clip(arc, *name.rsplit("_", 1)); ref = None; col = 1
    else:
        c = Bvh(f"{cmu}/{name[:3]}/{name[1:] if name[0] == '0' else name}.bvh"); ref = 0; col = 2
    rz = lambda deg: axis("Z", np.array([float(deg)]))[0]
    Q = []
    for j in JOINTS:  # as the game's joints turn: standing with the arms hanging is no rotation at all
        q = c.rot(j[col])
        if ref is not None: q = qmul(q, np.broadcast_to(qinv(q[0]), q.shape))
        if j[0][:4] in ("uarm", "farm", "hand"): q = qmul(q, np.broadcast_to(rz(90 if j[0][-1] == "L" else -90), q.shape))
        Q.append(q)
    lo, hi = max(int(t0 * FPS), 0 if ref is None else 1), min(int(t1 * FPS), c.n)
    P = {k: c.pos(JOINTS[i][col])[lo:hi] for i, k in enumerate(j[0] for j in JOINTS) if k in ("pelvis", "thighL", "thighR", "shinL", "footL", "footR", "toeL", "toeR")}
    Q = [q[lo:hi] for q in Q]; n = hi - lo
    leg = np.linalg.norm(P["shinL"] - P["thighL"], axis=1).mean() + np.linalg.norm(P["footL"] - P["shinL"], axis=1).mean(); s = LEG / leg
    for k in P: P[k] = P[k] * s
    ground = np.percentile(np.minimum(P["footL"][:, 1], P["footR"][:, 1]), 12) - ANKLE
    hip = (P["thighL"] + P["thighR"]) * 0.5; hip[:, 1] -= ground
    # the body's root: under the hips, facing where hips and chest face on average, without the sway of the steps
    f = qrot(Q[0], np.broadcast_to(np.array([0, 0, 1], np.float32), (n, 3))) + qrot(Q[2], np.broadcast_to(np.array([0, 0, 1], np.float32), (n, 3)))
    yaw = smooth(np.unwrap(np.arctan2(f[:, 0], f[:, 2])), 6.0)
    root = np.stack([smooth(hip[:, 0], 3.5), smooth(hip[:, 2], 3.5)], 1)
    inv = np.zeros((n, 4), np.float32); inv[:, 0] = np.cos(-yaw / 2); inv[:, 2] = np.sin(-yaw / 2)
    Q = [qmul(inv, q) for q in Q]
    off = np.stack([hip[:, 0] - root[:, 0], hip[:, 1], hip[:, 2] - root[:, 1]], 1); off = qrot(inv, off)
    d = np.zeros((n, 3)); d[1:, [0, 2]] = np.diff(root, axis=0); d[0] = d[1]; d = qrot(inv, d); turn = np.zeros(n); turn[1:] = np.diff(yaw); turn[0] = turn[1]
    arms = np.minimum(*[-qrot(Q[i], np.broadcast_to(np.array([0, -1, 0], np.float32), (n, 3)))[:, 1] for i in (6, 10)])  # 1 hanging, 0 straight out
    nodded = [(0, 0)]
    if (src == "S" and name[:7] != "OnPhone") or name[:3] in ("069", "104", "016", "038", "139"):  # everybody looks ahead: what is left of how the head was rigged comes off neck and head alike
        look = qrot(Q[4], np.broadcast_to(np.array([0, 0, 1], np.float32), (n, 3))); nod = -np.degrees(np.arcsin(np.clip(look[:, 1], -1, 1))); nods = np.median(nod) - 2.0
        tilt = np.median(np.degrees(np.arcsin(np.clip(qrot(Q[4], np.broadcast_to(np.array([1, 0, 0], np.float32), (n, 3)))[:, 1], -1, 1))))
        for i, k in ((3, 0.5), (4, 1.0)): Q[i] = qmul(Q[i], np.broadcast_to(qmul(axis("Z", np.array([-tilt * k]))[0], axis("X", np.array([-nods * k]))[0]), Q[i].shape))
        nodded.append((nods, tilt))
    con = np.zeros(n, np.uint8)
    for b, side in enumerate("LR"):
        foot, toe = P["foot" + side], P["toe" + side]
        v = np.minimum(*[np.linalg.norm(np.gradient(x[:, [0, 2]], axis=0), axis=1) * FPS for x in (foot, toe)])
        low = np.minimum(foot[:, 1] - ground - ANKLE, toe[:, 1] - np.percentile(toe[:, 1], 10))
        speed = np.linalg.norm(d[:, [0, 2]], axis=1) * FPS
        c = (v < 0.35 + 0.22 * speed) & (low < 0.055)
        for want, most in ((False, 3), (True, 2)):  # a foot does not flicker: gaps closed, single touches dropped
            e = np.flatnonzero(np.diff(np.concatenate([[2], (c == want).astype(int), [2]])))
            for x, y in zip(e[:-1], e[1:]):
                if c[x] == want and y - x <= most and x > 0 and y < n: c[x:y] = not want
        con[c] |= 1 << b
    local = [Q[i] if j[3] < 0 else qmul(qinv(Q[j[3]]), Q[i]) for i, j in enumerate(JOINTS)]
    q = np.stack(local, 1); q /= np.linalg.norm(q, axis=2, keepdims=True)
    v = np.linalg.norm(d[:, [0, 2]], axis=1) * FPS
    label = f"{src} {name:18s} {STYLES[style]:8s}"
    note = f"{label} {n / FPS:5.1f}s speed {np.percentile(v, 10):.2f} {np.median(v):.2f} {np.percentile(v, 95):.2f}  scale {s:.3f} hip {np.median(off[:, 1]):.3f} down {np.mean(con & 1):.2f} {np.mean(con >> 1 & 1):.2f} head {nodded[-1][0]:.0f} {nodded[-1][1]:.0f}"
    parts = [(0, n)]
    if src == "S":  # the recordings open and close with a walk to the mark and a pose with the arms out
        fine = arms > 0.2
        if name.endswith("_ID"): fine &= smooth(v[:, None], 4.0)[:, 0] < 0.14
        edge = np.flatnonzero(np.diff(np.concatenate([[0], fine.astype(int), [0]]))); parts = [(x + 4, y - 4) for x, y in zip(edge[::2], edge[1::2]) if y - x > (150 if name.endswith("_ID") else 60)]
    out = [(style, 0, *encode(*[x[i:j] for x in (q, off, d, turn, con)]), note + f"  frames {i}-{j}") for i, j in parts] if keep else []
    if loop:
        best = cycle(q, off, d, con, v)
        if name in ONE_STEP: best = one_step(q, off, d, con, v)
        if best: out.append((style, 1, *encode(*best[:5]), f"{label} LOOP {len(best[0]) / FPS:.2f}s speed {np.linalg.norm(best[2][:, [0, 2]], axis=1).mean() * FPS:.2f} mismatch {best[5]:.3f} down {np.mean(best[4] & 1):.2f} {np.mean(best[4] >> 1 & 1):.2f}"))
        else: print("no cycle in", label)
    return out


def cycle(q, off, d, con, v):
    """One stride (two steps) that runs on into itself."""
    n, w, best = len(q), 5, None
    for length in range(14, 42):
        for a in range(w + 1, n - length - 1):
            seg = slice(a, a + length)
            if v[seg].max() - v[seg].min() > 0.28 * v[seg].mean() + 0.1: continue
            i, j = np.arange(a - 2, a + 1), np.arange(a - 2, a + 1) + length
            e = np.arccos(np.clip(np.abs((q[i] * q[j]).sum(2)), 0, 1)).mean() * 2 + np.abs(off[i] - off[j]).mean() * 3
            e += 0.05 * abs(v[seg].mean() - np.percentile(v, 85)) / max(v.max(), 0.1)
            if best is None or e < best[0]: best = (e, a, length)
    if best is None or best[0] > 0.24: return None
    e, a, length = best; seg = slice(a, a + length); k = np.zeros(length); k[-w:] = np.arange(1, w + 1) / (w + 1.0)
    before = np.arange(a, a + length) - length; before = np.maximum(before, 0)
    Q, P = q[seg].copy(), q[before]; P = P * np.sign((P * Q).sum(2, keepdims=True)); Q = Q * (1 - k)[:, None, None] + P * k[:, None, None]; Q /= np.linalg.norm(Q, axis=2, keepdims=True)
    mix = lambda x: x[seg] * (1 - k)[:, None] + x[before] * k[:, None]
    D = mix(d); D = D * 0.5 + D.mean(0) * 0.5; D[:, 0] -= D[:, 0].mean()
    return Q, mix(off), D, np.zeros(length), con[seg].copy(), e


ONE_STEP = set()  # flat out, over in less than two strides: one step and its mirror image
SWAP = [0, 1, 2, 3, 4, 9, 10, 11, 12, 5, 6, 7, 8, 17, 18, 19, 20, 13, 14, 15, 16]


def one_step(q, off, d, con, v):
    flip = np.array([1, 1, -1, -1], np.float32); side = np.array([-1, 1, 1], np.float32)
    Q, O, D = q[:, SWAP] * flip, off * side, d * side; C = ((con & 1) << 1 | con >> 1).astype(np.uint8); n, w, best = len(q), 4, None
    for length in range(8, 14):
        for a in range(2, n - length - 1):
            i = np.arange(a - 1, a + 2); j = i + length
            if j[-1] >= n: continue
            e = np.arccos(np.clip(np.abs((q[j] * Q[i]).sum(2)), 0, 1)).mean() * 2 + np.abs(off[j] - O[i]).mean() * 3 + 0.05 * abs(v[a:a + length].mean() - v.max())
            if best is None or e < best[0]: best = (e, a, length)
    e, a, L = best; m = slice(a, a + L); k = np.linspace(0, 1, L)  # drifts from itself into what comes before its mirror image
    o1 = off[m] + (O[a] - off[a + L]) * k[:, None]
    q1 = q[m].copy(); goal = Q[a]; last = q[a + L]; last = last * np.sign((last * goal).sum(1, keepdims=True)); fix = qmul(goal, qinv(last))
    fix = fix * np.sign(fix[:, :1]); one = np.zeros_like(fix); one[:, 0] = 1
    for t in range(L):
        f = one * (1 - k[t]) + fix * k[t]; f /= np.linalg.norm(f, axis=1, keepdims=True); q1[t] = qmul(f, q1[t])
    d1 = np.zeros((L, 3)); d1[:, 2] = d[m][:, 2].mean() * 0.5 + d[m][:, 2] * 0.5
    c1 = con[m].copy()
    q2, o2 = np.concatenate([q1, q1[:, SWAP] * flip]), np.concatenate([o1, o1 * side])
    for _ in range(3):  # and no kink where they meet
        around = [np.roll(q2, r, 0) for r in (1, -1)]; around = [x * np.sign((x * q2).sum(2, keepdims=True)) for x in around]
        q2 = q2 * 0.6 + (around[0] + around[1]) * 0.2; q2 /= np.linalg.norm(q2, axis=2, keepdims=True); o2 = o2 * 0.6 + (np.roll(o2, 1, 0) + np.roll(o2, -1, 0)) * 0.2
    return q2, o2, np.concatenate([d1, d1 * side]), np.zeros(2 * L), np.concatenate([c1, ((c1 & 1) << 1 | c1 >> 1).astype(np.uint8)]), e


def encode(q, off, d, turn, con):
    n = len(q); k = np.abs(q).argmax(2); q = q * np.sign(np.take_along_axis(q, k[..., None], 2))
    rest = np.stack([np.where(k <= m, q[..., m + 1], q[..., m]) for m in range(3)], -1)
    u = np.clip(np.round((rest / 0.70711 * 0.5 + 0.5) * 32766), 0, 32767).astype(np.uint16)
    u[..., 0] |= ((k & 1) << 15).astype(np.uint16); u[..., 1] |= ((k >> 1) << 15).astype(np.uint16)
    rec = np.zeros(n, np.dtype([("q", "<u2", (21, 3)), ("hip", "<i2", 3), ("go", "<i2", 2), ("turn", "<i2"), ("con", "u1"), ("pad", "u1")]))
    rec["q"] = u; rec["hip"] = np.clip(np.round(off * 1000), -32000, 32000); rec["go"] = np.clip(np.round(d[:, [0, 2]] * 10000), -32000, 32000)
    rec["turn"] = np.clip(np.round(turn * 10000), -32000, 32000); rec["con"] = con
    return rec.tobytes(), n


def main():
    arc, cmu = sys.argv[1:3]
    jobs = []
    add = lambda src, name, style, t0=0.0, t1=1e4, loop=False, keep=True: jobs.append((src, name, STYLES.index(style), t0, t1, loop, keep, arc, cmu))
    steady = {15, 16, 21, 22, 31, 32, 35, 36, 45, 46, 55, 58}
    for i in [*range(11, 23), 27, 28, 29, 30, 31, 32, 33, 34, *range(35, 47), *range(48, 59), 8]: add("C", f"016_{i:02d}", "street", loop=i in steady)
    for i in range(1, 12): add("C", f"009_{i:02d}", "street", loop=True)
    for i in range(1, 13): add("C", f"007_{i:02d}", "street", loop=True, keep=False)
    for i in range(1, 11): add("C", f"008_{i:02d}", "street", loop=True, keep=False)
    for i in range(17, 27): add("C", f"035_{i:02d}", "street", loop=True, keep=False)
    for i in (6, 8, 10, 13, 14, 16, 18, 34, 38, 39, 42, 44, 46, 50): add("C", f"069_{i:02d}", "street")
    for i in (3, 4, 5, 6, 7, 9, 11, 15, 16, 17, 18, 19, 20): add("C", f"127_{i:02d}", "street", loop=i in (6, 7))
    for i in (2, 3, 5, 6, 7, 8): add("C", f"128_{i:02d}", "street")
    for i in (1, 2, 3, 4): add("C", f"143_{i:02d}", "street", loop=i == 1)
    for i in (6, 8, 9, 10, 56, 57): add("C", f"104_{i:02d}", "street")
    add("C", "104_04", "street")
    for i in (1, 2, 3): add("C", f"141_{i:02d}", "street")
    add("C", "139_13", "street")
    for i in (4,): add("C", f"038_{i:02d}", "street", 0, 40)
    add("S", "Neutral_ID", "street"); add("S", "Neutral_TR1", "street", 5, 65); add("S", "Neutral_SW", "street", 5, 50); add("S", "Neutral_BW", "street", 5, 35); add("S", "Neutral_BR", "street", 5, 40); add("S", "Neutral_SR", "street", 5, 45)
    for a, b in (("LimpLeft", "limpL"), ("LimpRight", "limpR")):
        add("S", a + "_ID", b, 0, 20); add("S", a + "_FW", b, 5, 45); add("S", a + "_FR", b, 5, 30)
    for a, b, w in (("OnPhoneRight", "phone", 30), ("HandsInPockets", "pockets", 35), ("Rushed", "rushed", 35), ("Strutting", "strut", 35)):
        add("S", a + "_ID", b, 0, 20); add("S", a + "_FW", b, 5, 5 + w)
        if b in ("rushed", "pockets"): add("S", a + "_FR", b, 5, 30)
    jobs.sort(key=lambda j: j[2])
    with ProcessPoolExecutor(4) as ex: takes = [t for r in ex.map(take, jobs) for t in r]
    for t in takes: print(t[4])
    out = os.path.join(os.path.dirname(__file__), "../../data/anim"); os.makedirs(out, exist_ok=True)
    total = sum(t[3] for t in takes); at = 0
    with open(os.path.join(out, "moves.bin"), "wb") as f:
        f.write(struct.pack("<4sIII", b"MOV2", len(takes), total, len(JOINTS)))
        for st, lp, _, n, _ in takes: f.write(struct.pack("<IIII", st, lp, at, n)); at += n
        for t in takes: f.write(t[2])
        print(f"{total} frames, {total / FPS / 60:.1f} minutes, {f.tell() / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
