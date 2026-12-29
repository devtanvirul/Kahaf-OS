#!/usr/bin/env python3
"""Derive the script-free portal scene from the panel. Use --write after edits."""
import re
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
art = (root / "host/art.js").read_text()
css = (root / "host/style.css").read_text()
# The function of the panel that draws the picture, with text in place of elements.
part = art[art.index("// Only paths and solid fills"):art.index("// A picture that is drawn again")]
draw = ("const drawing = (tag, attributes, ...children) => `<${tag}${Object.entries(attributes).map(([k, v]) => ` ${k}='${v}'`).join('')}` +"
        " (children.length ? `>${children.join('')}</${tag}>` : '/>');\n")
svg = subprocess.run(["node", "-e", draw + part + "\nprocess.stdout.write(landscape())"], check=True, capture_output=True, text=True).stdout
svg = svg.replace("class='ridge'", "class=sky").replace("aria-hidden='true'", "aria-hidden=true").replace(" class='boat'", "")
# One house front, used again beside itself.
towns = re.findall(r"<g transform='translate\((-?[\d.]+) ([\d.]+)\) scale\(([\d.]+)\)'>(<path fill='var\(--city\)'.*?)</g>", svg)
assert len(towns) >= 2 and len({(y, size, paths) for _, y, size, paths in towns}) == 1
for i, (x, y, size, paths) in enumerate(towns):
    old = f"<g transform='translate({x} {y}) scale({size})'>{paths}</g>"
    first = float(towns[0][0])
    svg = svg.replace(old, f"<g id=t transform='translate({x} {y}) scale({size})'>{paths}</g>" if not i else f"<use href=#t x='{float(x) - first:g}'/>")
assert not re.search(r"=[^'\s>]+/>", svg) and "NaN" not in svg and "undefined" not in svg and "radient" not in svg
used = set(re.findall(r"var\((--[a-z]+)\)", svg)) | {"--on", "--deep"}
assert svg.count("<path") >= 30
# The small boat on the way to the last day.
boat = subprocess.run(["node", "-e", draw + art[art.index("const riverArt"):art.index("// A picture that is drawn again")] +
                       re.search(r"const boatIcon.*?\n", art)[0] + "process.stdout.write(boatIcon())"], check=True, capture_output=True, text=True).stdout
boat = re.sub(r" class='[^']*'", "", boat).replace("aria-hidden='true'", "aria-hidden=true")
assert boat.startswith("<svg") and "NaN" not in boat and '"' not in boat
colors = []
for phase in ("morning", "afternoon", "night"):
    value = re.search(r":root\[data-sky=" + phase + r"\]\{([^}]+)\}", css)[1]
    assert re.fullmatch(r"--[a-z]+:#[a-f0-9]{3,8}(;--[a-z]+:#[a-f0-9]{3,8})*", value)
    names = re.findall(r"--[a-z]+", value)
    assert used <= set(names) and len(names) == len(set(names)), used - set(names)
    # The page needs only the paints of its own picture.
    colors.append(":root{" + ";".join(one for one in value.split(";") if one.split(":")[0] in used) + "}")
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
    "}\n#define BOAT \"" + boat.replace("%", "%%") + "\"\nstatic const char *const landscape[]={\n" +
    ",\n".join(f'    "{part}"' for part in parts) + "\n};\n#endif\n")
target = root / "policy/landscape.h"
if "--write" in sys.argv:
    target.write_text(header)
assert target.read_text() == header, "policy/landscape.h differs from the panel"
print(f"PASS panel and portal match, {len(svg)} SVG + {len(colors[0])} palette bytes")
