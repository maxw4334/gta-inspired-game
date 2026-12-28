"""Reads BVH motion files from the 100STYLE archive (CC BY 4.0, https://zenodo.org/records/8127870) into numpy."""
import zipfile
import numpy as np


def parse(text):
    head, motion = text.split("MOTION", 1)
    names, parents, offsets, channels, stack = [], [], [], [], []
    end = False
    for line in head.splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] in ("ROOT", "JOINT"):
            names.append(w[1]); parents.append(stack[-1] if stack else -1); offsets.append([0, 0, 0]); channels.append([]); cur = len(names) - 1
        elif w[0] == "End":
            end = True
        elif w[0] == "{":
            stack.append(-2 if end else cur)
        elif w[0] == "}":
            if stack.pop() == -2:
                end = False
        elif w[0] == "OFFSET" and not end:
            offsets[cur] = [float(x) for x in w[1:4]]
        elif w[0] == "CHANNELS":
            channels[cur] = w[2:]
    lines = motion.strip().splitlines()
    dt = float(lines[1].split(":")[1])
    data = np.array(" ".join(lines[2:]).split(), dtype=np.float32).reshape(len(lines) - 2, -1)
    return names, parents, np.array(offsets, np.float32) / 100.0, channels, dt, data


def qmul(a, b):  # w x y z
    w0, x0, y0, z0 = np.moveaxis(a, -1, 0); w1, x1, y1, z1 = np.moveaxis(b, -1, 0)
    return np.stack([w0 * w1 - x0 * x1 - y0 * y1 - z0 * z1, w0 * x1 + x0 * w1 + y0 * z1 - z0 * y1, w0 * y1 - x0 * z1 + y0 * w1 + z0 * x1, w0 * z1 + x0 * y1 - y0 * x1 + z0 * w1], -1)


def qrot(q, v):
    u = q[..., 1:]; t = 2 * np.cross(u, v)
    return v + q[..., :1] * t + np.cross(u, t)


def qinv(q):
    return q * np.array([1, -1, -1, -1], np.float32)


def axis(letter, deg):
    h = np.radians(deg) * 0.5; q = np.zeros(h.shape + (4,), np.float32)
    q[..., 0] = np.cos(h); q[..., 1 + "XYZ".index(letter)] = np.sin(h)
    return q


class Clip:
    """Global joint rotations and positions (metres, y up, facing +z at rest, the body's left is +x)."""

    def __init__(self, archive, style, kind, step=2):
        with zipfile.ZipFile(archive) as z:
            text = z.read(f"100STYLE/{style}/{style}_{kind}.bvh").decode()
        self.names, self.parents, self.offsets, ch, dt, data = parse(text)
        data = data[::step]; self.fps = 1.0 / (dt * step); n = len(data)
        self.local, col = [], 0
        root = np.zeros((n, 3), np.float32)
        for j, names in enumerate(ch):
            q = np.zeros((n, 4), np.float32); q[:, 0] = 1
            for c in names:
                if c.endswith("position"):
                    root[:, "XYZ".index(c[0])] = data[:, col] / 100.0
                else:
                    q = qmul(q, axis(c[0], data[:, col]))
                col += 1
            self.local.append(q)
        self.q, self.p = [], []
        for j, par in enumerate(self.parents):
            if par < 0:
                self.q.append(self.local[j]); self.p.append(root)
            else:
                self.q.append(qmul(self.q[par], self.local[j])); self.p.append(self.p[par] + qrot(self.q[par], np.broadcast_to(self.offsets[j], (n, 3))))
        self.n = n

    def rot(self, name): return self.q[self.names.index(name)]
    def pos(self, name): return self.p[self.names.index(name)]
