"""Run python tests/compare_graphics.py PATH_TO_EXE [--size 3840x2160].
Requires a desktop build with BK_CAPTURE_DIR and the 0.47 AA menu.
Each mode gets a fresh profile. Timing and visual runs use the same simulation.
"""
import argparse
import html
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

MODES = {"MSAA4": (3, 0), "FXAA": (1, 0), "TAA": (5, 0), "TAA-SSR": (5, 2)}
SCENES = {"day": ("13", "clear"), "night": ("23", "rain")}
STAT = re.compile(r"([\w.]+)\s+avg\s+([\d.]+)\s+p50\s+[\d.]+\s+p99\s+([\d.]+)\s+max\s+[\d.]+\s+ms")


def profile(log):
    rows = {k: (float(a), float(p)) for k, a, p in STAT.findall(log)}
    if not rows.get("frame", (0,))[0]:
        raise RuntimeError("Missing frame timings. Check breakaway.log.")
    return rows


def capture(exe, folder, scene, mode, size, visual):
    folder.mkdir()
    aa, ssr = MODES[mode]
    settings = dict(antiAliasing=aa, renderScale=5, vsync=False, pacing=False,
                    perfOverlay=0, fpsLimit=0, hdr=0, shadows=3, streets=1,
                    lighting=dict(ssr=ssr, gi=0, rtReflections=False, rtShadows=False))
    (folder / "settings.json").write_text(json.dumps(settings), encoding="utf8")
    env = {k: v for k, v in os.environ.items() if not k.startswith("BK_")}
    env.update(BK_CAPTURE_DIR=str(folder), BK_FPS="60", BK_SCALE="1")
    if visual:
        env["BK_FRAMES"] = "177,178,179"
    hour, weather = SCENES[scene]
    shot = folder / "view.png"
    args = [str(exe), "--shot", str(shot), "--frames", "180" if visual else "420",
            "--size", size, "--novsync", "--profile", "--time", hour,
            "--weather", weather, "--weatherseed", "74", "--peopleseed", "18",
            "--car", "--drive", "--god"]
    subprocess.run(args, cwd=exe.parent, env=env, check=True, timeout=240)
    log = (folder / "breakaway.log").read_text(encoding="utf8", errors="replace")
    if not visual:
        return profile(log)
    frames = [folder / ("view.png.%d.png" % n) for n in (177, 178, 179)] + [shot]
    for f in frames:
        if not f.is_file() or not f.stat().st_size:
            raise RuntimeError("Missing capture: " + str(f))
    return [str(f.relative_to(folder.parent).as_posix()) for f in frames]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("exe", type=Path)
    ap.add_argument("--size", default="1920x1080")
    ap.add_argument("--scene", choices=SCENES)
    a = ap.parse_args()
    exe = a.exe.resolve(strict=True)
    if not re.fullmatch(r"[1-9]\d{2,4}x[1-9]\d{2,4}", a.size):
        ap.error("Use WIDTHxHEIGHT")
    binary = exe.read_bytes()
    if b"BK_CAPTURE_DIR" not in binary:
        ap.error("This build lacks isolated capture support. No run started.")
    if b"TAA" not in binary or b"sharpness" not in binary:
        ap.error("No TAA menu detected. Use a desktop build with temporal AA.")
    del binary
    root = Path(tempfile.mkdtemp(prefix="breakaway-", dir=Path.cwd())).resolve()
    print(root, flush=True)
    page = ['<!doctype html><meta charset=utf-8><title>Breakaway comparison</title>',
            '<style>body{background:#15171d;color:white;font:16px system-ui;margin:3%}'
            'td,th{padding:8px;text-align:right}img{width:100%}button{padding:10px}</style>',
            '<h1>Breakaway · ' + html.escape(a.size) + '</h1>',
            '<p>Requested modes, not proof of GPU support. SDR, full scale, GI and RT off. '
            'Frame and GPU times in ms. Lower is better. Timing runs include one final capture. '
            'Switch frames to inspect trails. Click the image for native size.</p>']
    results = {}
    for scene in ([a.scene] if a.scene else SCENES):
        rows, pictures = {}, {}
        for mode in MODES:
            print(scene, mode, flush=True)
            for visual in (False, True):
                folder = root / (scene + "-" + mode + ("-images" if visual else "-time"))
                result = capture(exe, folder, scene, mode, a.size, visual)
                (pictures if visual else rows)[mode] = result
        results[scene] = rows
        (root / "timings.json").write_text(json.dumps(results, indent=2))
        page.append(f"<h2>{scene}</h2><table><tr><th>Mode<th>Average FPS<th>Frame p99<th>GPU avg<th>GPU p99<th>Post avg")
        for name, r in rows.items():
            frame, tail = r["frame"]
            values = [r.get(k, (0, 0))[i] for k, i in (("gpu", 0), ("gpu", 1), ("g.post", 0))]
            page.append(f"<tr><td>{name}<td>{1000/frame:.1f}<td>{tail:.2f}" +
                        "".join(f"<td>{x:.2f}" if x else "<td>n/a" for x in values))
        page.append("</table><section>")
        for name, paths in pictures.items():
            page.append(f"<p>{name} ")
            for n, path in enumerate(paths, 177):
                page.append(f"""<button onclick="let s=this.closest('section');s.querySelector('img').src=s.querySelector('a').href='{path}';s.querySelector('b').textContent='{name} · {n}'">{n}</button>""")
        first = pictures["MSAA4"][0]
        page.append(f'<p><b>MSAA4 · 177</b><p><a href="{first}"><img src="{first}"></a></section>')
        (root / "index.html").write_text("\n".join(page), encoding="utf8")
    print(root / "index.html")


if __name__ == "__main__":
    main()
