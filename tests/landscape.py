#!/usr/bin/env python3
"""The landscape of the Ridge design stands twice: host/art.js draws it in the
panel, policy/landscape.h holds it for the portal, which runs no script. This
derives the second from the first and compares. With --write it replaces it."""
import math
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
art = (root / "host/art.js").read_text()
art = art[art.index("function landscape()"):art.index("let routerArts")]
number = lambda n: re.sub(r"^(-?)0\.", r"\1.", f"{n:.2f}".rstrip("0").rstrip("."))
pine_shape = re.search(r'p\(fill, "(M0-50[^"]+)"', art)[1]
out, colour = [], None


def pine(x, y, h, fill):
    return f"<use href=#t fill={fill} transform='translate({number(x)} {number(y)})scale({number(h / 50)})'/>"


def shape(match):
    fill, d, more = match["fill"], match["d"], match["more"] or ""
    extra = "".join(f" {name}={value}" for name, value in re.findall(r'"?([a-z-]+)"?:"?([#\w.]+)"?', more))
    return f"<path{'' if fill == 'none' else ' fill=' + fill} d='{d}'{extra + ' ' if extra else ''}/>"


TOKEN = re.compile(r'''\bp\("(?P<fill>[#\w]+)",\s*"(?P<d>M[^"]+)"(?:,\s*\{(?P<more>[^}]*)\})?\)
    |\.\.\.trees\((?P<trees>[^)]*)\)|\bpine\((?P<pine>\d[^)]*)\)
    |drawing\("circle",\s*\{(?P<circle>[^}]*)\}\)|drawing\("g",\s*\{(?P<g>[^}]*)\}|(?P<end>\{stroke:"\#def787"[^}]*\}\)\))''', re.X)
body = art[art.index('return drawing("svg"'):]
position = 0
while found := TOKEN.search(body, position):
    position = found.end()
    if found["d"]:
        out.append(shape(found))
        # The two last paths of the tower close its group.
        if found["d"].startswith("M-11-10a15"):
            out.append("</g>")
    elif found["trees"]:
        n, x, y, fill = (v.strip().strip('"') for v in found["trees"].split(","))
        out += [pine(int(x) + i * 9, int(y) + math.sin(i * .24) * 7, 12 + i * 17 % 25, fill) for i in range(int(n))]
    elif found["pine"]:
        x, y, h, fill = (v.strip().strip('"') for v in found["pine"].split(","))
        out.append(pine(int(x), int(y), int(h), fill))
    elif found["circle"]:
        values = dict(re.findall(r'(\w+):"?([#\w]+)"?', found["circle"]))
        out.append("<circle " + " ".join(f"{k}={v}" for k, v in values.items()) + " />")
    elif found["g"]:
        out.append("<g transform='translate(449 53)' stroke-linecap=round>")

svg = ("<svg class=sky viewBox='0 0 760 200' preserveAspectRatio='xMaxYMid slice' aria-hidden=true>"
       f"<defs><path id=t d='{pine_shape}'/></defs>" + "".join(out) + "</svg>")
assert len(re.findall("<use", svg)) == 16 + 14 + 19 + 15 + 3 and "Gradient" not in svg and '"' not in svg
# Without a space the slash would belong to the value before it.
assert not re.search(r"=[^'\s>]+/>", svg)
lines = [svg[i:i + 110] for i in range(0, len(svg), 110)]
header = ("/* Made by tests/landscape.py --write from host/art.js. Do not edit. */\n#ifndef KAHAF_LANDSCAPE_H\n#define KAHAF_LANDSCAPE_H\n"
          "/* In parts, because C99 promises only 4095 bytes in one string. */\nstatic const char *const landscape[]={\n" +
          ",\n".join(f'    "{line}"' for line in lines) + "\n};\n#endif\n")
target = root / "policy/landscape.h"
if "--write" in sys.argv:
    target.write_text(header)
assert target.read_text() == header, "policy/landscape.h differs from host/art.js"
print(f"PASS one landscape for the panel and the portal, {len(svg)} bytes")
