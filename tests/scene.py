#!/usr/bin/env python3
"""One picture for the panel and the customer page, and the files they name.

The panel draws it in host/art.js and host/lux.css, the customer page in
policy/beam.h. Both must be the same, and each file must be in host/look and in
the list of native/look.h, which the router gives out."""
import re
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
beam = (root / "policy/beam.h").read_text()
art = (root / "host/art.js").read_text()
lux = (root / "host/lux.css").read_text()
page = (root / "policy/portal_page.c").read_text()


def macro(name):
    body = re.search(rf"#define {name} (.*?[^\\])\n", beam, re.S).group(1)
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', body))


def shapes(text):
    """Tag, class and numbers of every shape, in order."""
    found = []
    for tag, rest in re.findall(r"<(path|circle|g|svg)\b([^>]*)>", text):
        pairs = dict((k, v.strip("'\"")) for k, v in re.findall(r"([\w-]+)=('[^']*'|\"[^\"]*\"|[^\s/>]+)", rest))
        found.append((tag, sorted((k.lower(), v) for k, v in pairs.items())))
    return found


# A small stand-in for the document, enough for signalView().
stub = """
const el = tag => ({tag, at:{}, kids:[], setAttribute(k, v) { this.at[k] = v; }, append(...c) { this.kids.push(...c); },
  set className(v) { this.at.class = v; }, out() { return "<" + tag + Object.entries(this.at).map(([k, v]) => " " + k + '="' + v + '"').join("") + ">" +
  this.kids.map(k => k.out()).join("") + "</" + tag + ">"; }});
const document = {createElement:el, createElementNS:(_, tag) => el(tag)}, node = tag => el(tag);
"""
draw = art[art.index("function drawing("):].split("\n}\n")[0] + "\n}\n"
view = art[art.index("function signalView("):].split("\n}\n")[0] + "\n}\n"
made = subprocess.run(["node", "-e", stub + draw + view + "process.stdout.write(signalView().out())"],
                      check=True, capture_output=True, text=True).stdout
assert shapes(made) == shapes(macro("SIGNAL")), "host/art.js and policy/beam.h draw different pictures"

moving = lambda css: {name: re.sub(r"\s+", "", body) for name, body in re.findall(r"@keyframes (\w+)\{((?:[^{}]*\{[^{}]*\})*)\}", css)}
ours, theirs = moving(lux), moving(macro("SIGNAL_STYLE"))
assert theirs and all(ours.get(k) == v for k, v in theirs.items()), "the movements differ"

names = re.findall(r'"/look/([\w.-]+)"', (root / "native/look.h").read_text())
folder = sorted(p.name for p in (root / "host/look").iterdir() if p.suffix in (".webp", ".woff2"))
assert sorted(names) == folder, "native/look.h and host/look differ"
assert "data:" not in lux, "the panel refuses pictures inside the style, see GUARDS in native/panel/panel.h"
used = set(re.findall(r"url\(/look/([\w.-]+)\)", lux))
assert used == set(names), f"lux.css and native/look.h differ: {used ^ set(names)}"
for name in re.findall(r"url\(/look/([\w.%-]+)\)", page):
    for hour in ("night", "morning", "afternoon"):
        assert name.replace("%s", hour) in names, name
# They travel over slow links and lie in the flash memory of the router.
assert "preview/" not in (root / "openwrt/stage.sh").read_text(), "samples never go on the router"
size = sum((root / "host/look" / name).stat().st_size for name in names)
assert size < 640000, size
print(f"PASS one picture for the panel and the customer page, {len(names)} files of {size // 1024} KB")
