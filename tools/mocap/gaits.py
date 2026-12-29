#!/usr/bin/env python3
"""Clean walking and running cycles -> data/anim/gaits.bin

  python3 gaits.py <100STYLE.zip> <cmu-mocap/data directory> [--list]

Every steady stride of a recording is laid over the others and averaged, then averaged with its own mirror image half a stride
later: what is left is how that person runs, without the lean of the camera volume or the wobble of one step. The game goes from
one cycle to the next by speed. Same sources and licences as convert.py. File: "GAI1", cycles, frames, joints; then per cycle
speed (m/s), seconds a stride, and per frame 4 floats a joint (w x y z), hips x y z, feet down (1 left, 2 right). Frame 0: the left foot is
furthest ahead of the right one.
"""
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import convert  # noqa: E402
from bvh import qinv, qmul, qrot  # noqa: E402

N, FPS, THIGH, SHIN = 32, 30.0, 0.43, 0.415
FLIP_ALL = np.array([1, -1, -1, -1])
FLIP, SIDE = np.array([1, 1, -1, -1]), np.array([-1, 1, 1])
convert.encode = lambda *a: (a, len(a[0]))


def legs(q, hip):  # ankles against the hips
    out = []
    for s, j in ((1, 13), (-1, 17)):
        th = qmul(q[:, 0], q[:, j]); sh = qmul(th, q[:, j + 1]); one = np.ones((len(q), 1))
        out.append(hip + qrot(th, one * [0, -THIGH, 0]) + qrot(sh, one * [0, -SHIN, 0]))
    return out


def mean(qs, w=None):  # quaternions, over the first axis
    qs = qs * np.sign((qs * qs[:1]).sum(-1, keepdims=True) + 1e-9); m = qs.mean(0) if w is None else (qs * w).sum(0)
    return m / np.linalg.norm(m, axis=-1, keepdims=True)


def mirrored(q, h, c): return q[:, convert.SWAP] * FLIP, h * SIDE, c[:, ::-1]


def cycle(sources, lo, hi, arc, cmu, loose=1.0):
    H, got = N // 2, []  # one step: from the left foot furthest ahead to the right one; the other kind is turned round first
    for src, name in sources:
        for _, _, (q, off, d, turn, con), _, _ in convert.take((src, name, 0, 0.0, 1e4, False, True, arc, cmu)):
            v = np.hypot(d[:, 0], d[:, 2]) * FPS; a, b = legs(q, off); gap = convert.smooth((a[:, 2] - b[:, 2])[:, None], 0.7)[:, 0]; at = []
            for i in range(1, len(gap) - 1):
                for s in (1, -1):
                    g0, g1, g2 = s * gap[i - 1], s * gap[i], s * gap[i + 1]
                    if g1 >= g0 and g1 > g2 and g1 > 0.12: at.append((i + 0.5 * (g0 - g2) / (g0 - 2 * g1 + g2 - 1e-9), s))
            for (x, s), (y, o) in zip(at[:-1], at[1:]):
                m = slice(int(x), int(y) + 2); sp = v[m].mean(); T = (y - x) / FPS
                if s == o or not (0.2 < T < 0.75 and lo <= sp <= hi) or np.ptp(v[m]) > (0.20 * sp + 0.3) * loose or abs(turn[m].sum()) > 0.20 * loose or abs(d[m, 0].sum()) > 0.2 * d[m, 2].sum(): continue
                f = np.minimum(x + (y - x) * np.arange(H + 1) / H, len(q) - 1); i = f.astype(int); k = (f - i)[:, None]; j = np.minimum(i + 1, len(q) - 1)
                qj = q[j] * np.sign((q[i] * q[j]).sum(2, keepdims=True)); r = q[i] * (1 - k[..., None]) + qj * k[..., None]; r /= np.linalg.norm(r, axis=2, keepdims=True)
                p = (r, off[i] * (1 - k) + off[j] * k, np.stack([con[i] & 1, con[i] >> 1 & 1], 1).astype(float))
                got.append((*(p if s > 0 else mirrored(*p)), sp, T, name))
    if len(got) < (2 if loose == 1 else 1): return None
    qs = np.array([g[0] for g in got]); keep = np.ones(len(got), bool)
    for _ in range(3):  # steps unlike the rest go
        q = mean(qs[keep]); far = np.array([np.arccos(np.clip(np.abs((x * q).sum(2)), 0, 1)).mean() for x in qs]); keep = far <= np.median(far) * 1.4
    h, c = [np.array([g[k] for g in got])[keep].mean(0) for k in (1, 2)]; v, T = [float(np.mean([g[k] for g, on in zip(got, keep) if on])) for k in (3, 4)]
    # the step ends as the mirror image of how it began: what is missing is shared out along it
    mq, mh, _ = mirrored(q, h, c); goal = mq[0]; fix = qmul(goal, qinv(q[-1])); fix = fix * np.sign(fix[:, :1]); one = np.zeros_like(fix); one[:, 0] = 1; seam = float(np.degrees(2 * np.arccos(np.clip(fix[:, 0], 0, 1))).max())
    for t in range(H + 1):
        k = t / H - 0.5; f = fix * k if k > 0 else fix * -k * FLIP_ALL; f = f + one * (1 - abs(k)); f /= np.linalg.norm(f, axis=1, keepdims=True)
        q[t] = qmul(f, q[t])
    h = h + np.outer(np.arange(H + 1) / H - 0.5, mh[0] - h[-1])
    mq, mh, mc = mirrored(q, h, c); q, h, c = np.concatenate([q[:H], mq[:H]]), np.concatenate([h[:H], mh[:H]]), np.concatenate([c[:H], mc[:H]])
    for _ in range(2):  # no kink where they meet, nor the tremble of thirty frames a second
        r = [np.roll(q, x, 0) for x in (1, -1)]; r = [x * np.sign((x * q).sum(2, keepdims=True)) for x in r]; q = q * 0.5 + (r[0] + r[1]) * 0.25; q /= np.linalg.norm(q, axis=2, keepdims=True); h = h * 0.5 + (np.roll(h, 1, 0) + np.roll(h, -1, 0)) * 0.25
    h[:, 2] -= h[:, 2].mean(); on = c[:, 0] > 0.5
    for _ in range(3): on = on | (np.roll(on, 1) & (np.roll(on, -1) | np.roll(on, -2) | np.roll(on, -3)))  # one touch a stride, without holes
    best = max(((next((k for k in range(N) if not on[(i + k) % N]), N), i) for i in range(N)), default=(0, 0)); on = np.array([(i - best[1]) % N < best[0] for i in range(N)]); c = np.stack([on, np.roll(on, N // 2)], 1).astype(float)
    return dict(q=q, h=h, c=c, v=v, T=T * 2, n=int(keep.sum()), seam=seam)


def angles(g):
    q = g["q"]; pel, sp = q[:, 0], qmul(q[:, 0], q[:, 1]); ch = qmul(sp, q[:, 2]); one = np.ones((N, 1)); deg = np.degrees
    yaw = lambda a: deg(np.arctan2(-qrot(a, one * [1, 0, 0])[:, 2], qrot(a, one * [1, 0, 0])[:, 0])); pitch = lambda a: deg(np.arctan2(qrot(a, one * [0, 1, 0])[:, 2], qrot(a, one * [0, 1, 0])[:, 1])); roll = lambda a: deg(np.arcsin(qrot(a, one * [1, 0, 0])[:, 1]))
    ua = qmul(qmul(ch, q[:, 5]), q[:, 6]); r = lambda x: f"{x.min():.0f}..{x.max():.0f}"
    el = 2 * deg(np.arccos(np.clip(np.abs(q[:, 7, 0]), 0, 1))); kn = 2 * deg(np.arccos(np.clip(np.abs(q[:, 14, 0]), 0, 1)))
    a, b = legs(q, g["h"])
    return f"seam {g['seam']:.0f} {g['v']:.2f} m/s x{g['n']:<3d} {120 / g['T']:.0f}/min step {g['v'] * g['T'] / 2:.2f} | hips yaw {r(yaw(pel))} roll {r(roll(pel))} pitch {r(pitch(pel))} | chest yaw {r(yaw(ch))} roll {r(roll(ch))} pitch {r(pitch(ch))} | arm {r(pitch(ua))} elbow {r(el)} knee {r(kn)} | bob {np.ptp(g['h'][:, 1]) * 100:.0f} cm height {g['h'][:, 1].mean():.2f} heel {a[:, 1].max():.2f} down {(g['c'] > 0.5).mean(0)}"


def job(a): return a[0], cycle(*a[1:])


if __name__ == "__main__" and "--list" in sys.argv:
    arc, cmu = sys.argv[1:3]; jobs = []
    C = lambda s, r: [("C", f"{s:03d}_{i:02d}") for i in r]
    for n, s in {"c009": C(9, range(1, 12)), "c035run": C(35, range(17, 27)), "c016run": C(16, (35, 36, 45, 46, 55, 56, 8)), "c127": C(127, range(3, 39)), "c141": C(141, (1, 2, 3)), "c143": C(143, (1, 42)), "c104": C(104, (2, 3, 4, *range(16, 57))), "c002": C(2, (3,)), "c038": C(38, (3, 4)), "c007": C(7, range(1, 13)), "c008": C(8, range(1, 11)), "c035walk": C(35, range(1, 17)), "c016walk": C(16, (15, 16, 21, 22, 31, 32, 47, 58))}.items(): jobs.append((n, [x for x in s if os.path.exists(f"{cmu}/{x[1][:3]}/{x[1][1:] if x[1][0] == '0' else x[1]}.bvh")], 0.8, 9, arc, cmu))
    jobs = [(f"{n} {lo}-{hi}", x[1], lo, hi, arc, cmu) for n, *_ in [(j[0],) for j in jobs] for x in [next(j for j in jobs if j[0] == n)] for lo, hi in ((0.8, 1.3), (1.3, 1.7), (1.7, 2.2), (2.2, 2.9), (2.9, 3.6), (3.6, 4.4), (4.4, 5.3), (5.3, 9))]
    def safe(a):
        try: return job(a)
        except Exception as e: return a[0], repr(e)[:80]
    with ProcessPoolExecutor(4) as ex:
        for n, g in ex.map(safe, jobs):
            if g is not None: print(f"{n:18s}", angles(g) if isinstance(g, dict) else g, flush=True)

    sys.exit()


def livelier(g, hips, trunk, shoulders=1.7):  # hips and shoulders turn further than a man being recorded lets them; legs and head stay where they were
    q = g["q"].copy(); pel = q[:, 0].copy(); ch = qmul(qmul(pel, q[:, 1]), q[:, 2]); nk = qmul(ch, q[:, 3]); th = [qmul(pel, q[:, j]) for j in (13, 17)]
    def more(x, k):  # turned further about the upright, by its own turn
        one = np.ones((len(x), 1)) * [1.0, 0, 0]; z = qrot(x, one); a = np.arctan2(-z[:, 2], z[:, 0]) * (k - 1) * 0.5
        return qmul(np.stack([np.cos(a), 0 * a, np.sin(a), 0 * a], 1), x)
    p2, c2 = more(pel, hips), more(ch, trunk)
    q[:, 0] = p2; s2 = mean(np.stack([p2, c2])); q[:, 1] = qmul(qinv(p2), s2); q[:, 2] = qmul(qinv(s2), c2); q[:, 3] = qmul(qinv(c2), nk)
    for j, t in zip((13, 17), th): q[:, j] = qmul(qinv(p2), t)
    for j in (5, 9):  # and the shoulders ride up and forward with the arms, further than under a marker suit
        x = q[:, j]; m = mean(np.stack([mean(x), mean(x)])); d = qmul(np.broadcast_to(qinv(m), x.shape), x); d = d * np.sign(d[:, :1]); q[:, j] = qmul(np.broadcast_to(m, x.shape), (lambda e: e / np.linalg.norm(e, axis=1, keepdims=True))(d * [1, shoulders, shoulders, shoulders]))
    return dict(g, q=q)


def sprint(g, v, T):
    """Nobody was recorded flat out: the run, with less of each stride on the ground, longer in the air, limbs swung further, leant into it."""
    x = np.arange(N) / N; half = 0.5; on = (g["c"][:, 0] > 0.5); start = np.flatnonzero(on & ~np.roll(on, 1))[0] / N; duty = on.mean(); short = duty * 0.74
    u = (x - start) % half  # since the last foot came down; each half stride is one stance and one flight
    w = np.where(u < short, u / short * duty, duty + (u - short) / (half - short) * (half - duty)); w = np.where(w < half, w, half)
    at = (x - u + w) * N; i = np.floor(at).astype(int); k = (at - i)[:, None]; i, j = i % N, (i + 1) % N
    qj = g["q"][j] * np.sign((g["q"][i] * g["q"][j]).sum(2, keepdims=True)); q = g["q"][i] * (1 - k[..., None]) + qj * k[..., None]; h = g["h"][i] * (1 - k) + g["h"][j] * k; c = g["c"][i]
    for _ in range(2): r = [np.roll(q, s, 0) for s in (1, -1)]; r = [y * np.sign((y * q).sum(2, keepdims=True)) for y in r]; q = q * 0.5 + (r[0] + r[1]) * 0.25
    q /= np.linalg.norm(q, axis=2, keepdims=True)
    def wider(x, k, about=0.0):  # a hinge (thigh, upper arm): its swing about the sideways axis
        s = 2 * np.arctan2(x[:, 1], x[:, 0]); s = (s + np.pi) % (2 * np.pi) - np.pi; a = ((s - s.mean()) * (k - 1) + about) * 0.5
        return qmul(np.stack([np.cos(a), np.sin(a), 0 * a, 0 * a], 1), x)
    for t, sh in ((13, 14), (17, 18)): q[:, t] = wider(q[:, t], 1.16); q[:, sh] = wider(q[:, sh], 1.10)
    for a in (6, 10): q[:, a] = wider(q[:, a], 1.35)
    lean = lambda d: np.broadcast_to(np.array([np.cos(np.radians(d) / 2), np.sin(np.radians(d) / 2), 0, 0]), (N, 4))
    pel = qmul(lean(5), q[:, 0])
    for t in (13, 17): q[:, t] = qmul(qmul(qinv(pel), q[:, 0]), q[:, t])
    q[:, 0] = pel; q[:, 1] = qmul(q[:, 1], lean(3)); q[:, 3] = qmul(q[:, 3], lean(-4)); q[:, 4] = qmul(q[:, 4], lean(-4))
    return dict(g, q=q, h=h, c=c, v=v, T=T)


if __name__ == "__main__":
    arc, cmu = sys.argv[1:3]; C = lambda s, r: [("C", f"{s:03d}_{i:02d}") for i in r]
    want = [("stroll", C(7, range(1, 13)), 0.8, 1.3, 1), ("walk", C(7, range(1, 13)), 1.3, 1.7, 1), ("quick walk", C(7, range(1, 13)), 1.7, 2.2, 1), ("trot", C(16, (35, 36, 45, 46, 55, 56, 8)), 2.2, 2.9, 1),
            ("run", C(9, range(1, 12)), 2.9, 3.6, 1)]
    out = os.path.join(os.path.dirname(__file__), "../../data/anim/gaits.bin"); made = []
    for n, src, lo, hi, loose in want:
        g = cycle(src, lo, hi, arc, cmu, loose); g = livelier(g, 1.6, 1.4); made.append(g); print(f"{n:11s}", angles(g))
    g = sprint(made[-1], 6.0, 0.655); made.append(g); print("sprint     ", angles(g))
    for n, g in zip(("stroll", "walk", "quick", "trot", "run", "sprint"), made):  # how far a foot slides while it is down
        a = legs(g["q"], g["h"])[0]; on = g["c"][:, 0] > 0.5; v = -(np.roll(a[:, 2], -1) - np.roll(a[:, 2], 1)) / (2 * g["T"] / N); print(n, "foot goes back at", round(float(v[on].mean()), 2), "of", round(g["v"], 2), "lowest", np.round(a[on, 1].min(), 3), "in the air", np.round(a[~on, 1].min(), 3))
    with open(out, "wb") as f:
        f.write(struct.pack("<4sIII", b"GAI1", len(made), N, len(convert.JOINTS)))
        for g in made:
            f.write(struct.pack("<ff", g["v"], g["T"]))
            for i in range(N): f.write(np.concatenate([g["q"][i].ravel(), g["h"][i], [float((g["c"][i, 0] > 0.5) + 2 * (g["c"][i, 1] > 0.5))]]).astype("<f4").tobytes())
        print(f.tell(), "bytes")
