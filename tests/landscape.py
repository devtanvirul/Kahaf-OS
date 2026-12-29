#!/usr/bin/env python3
"""Derive the script-free portal scene from the panel. Use --write after edits."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
art = (root / "host/art.js").read_text()
css = (root / "host/style.css").read_text()
rows = art.split("const waterfront = [", 1)[1].split("];", 1)[0]
paths, used = [], set()
for line in rows.splitlines():
    if not line.strip() or line.strip().startswith("//"):
        continue
    match = re.fullmatch(r'  \["(#[0-9a-f]{6}|var\(--[a-z]+\))", "(M[0-9a-zA-Z .,-]+)"\],?', line)
    assert match, line
    paint, path = match.groups()
    if paint.startswith("var("):
        used.add(paint[4:-1])
    paths.append(f"<path fill='{paint}' d='{path}'/>")
assert len(paths) >= 30
svg = ("<svg class=sky viewBox='0 0 760 200' preserveAspectRatio='xMaxYMid slice' aria-hidden=true>"
       + "".join(paths) + "</svg>")
assert not re.search(r"=[^'\s>]+/>", svg)
assert 'viewBox:"0 0 760 200", preserveAspectRatio:"xMaxYMid slice"' in art
colors = []
for phase in ("morning", "afternoon", "night"):
    value = re.search(r":root\[data-sky=" + phase + r"\]\{([^}]+)\}", css)[1]
    assert re.fullmatch(r"--[a-z]+:#[a-f0-9]{6}(;--[a-z]+:#[a-f0-9]{6})*", value)
    assert set(re.findall(r"--[a-z]+", value)) == used
    colors.append(":root{" + value + "}")
assert len(set(colors)) == 3
assert len(svg) + max(map(len, colors)) <= 6144, "keep the scene within 6 KiB"
assert "preview/" not in (root / "openwrt/stage.sh").read_text(), "samples never go on the router"
parts = [svg[i:i+144] for i in range(0, len(svg), 144)]
header = ("""/* Made by tests/landscape.py --write from host/art.js and host/style.css. */
#ifndef KAHAF_LANDSCAPE_H
#define KAHAF_LANDSCAPE_H
static inline const char *river_palette(int hour)
{
""" + f'    if (hour>=6 && hour<16) return "{colors[0]}";\n'
    + f'    if (hour>=16 && hour<19) return "{colors[1]}";\n'
    + f'    return "{colors[2]}";\n' +
    "}\nstatic const char *const landscape[]={\n" +
    ",\n".join(f'    "{part}"' for part in parts) + "\n};\n#endif\n")
target = root / "policy/landscape.h"
if "--write" in sys.argv:
    target.write_text(header)
assert target.read_text() == header, "policy/landscape.h differs from the panel"
print(f"PASS panel and portal match, {len(svg)} SVG + {len(colors[0])} palette bytes")
