#!/usr/bin/env python3
"""The panel draws the customer pages with its own styles. Every text and every
ring of the sample pages has the size, weight and colour of the real page, as the
C code of the router writes it. Needs a C compiler, SQLite, Node.js, Playwright."""
import mimetypes
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parent.parent
LOOKS = """root => {
  const out = [], px = text => parseFloat(text) || 0, rings = root.querySelectorAll(".trip circle");
  root.querySelectorAll("details").forEach(one => one.open = true);
  const walk = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  while (walk.nextNode()) {
    const text = walk.currentNode.data.trim(), at = walk.currentNode.parentElement;
    if (!text || at.closest("header, .preview-head, style, select, .preview-input") || !at.checkVisibility()) continue;
    const s = getComputedStyle(at);
    out.push([text, px(s.fontSize), s.fontWeight, s.color, at.closest("dt, dd") ? s.borderTopWidth : ""]);
  }
  rings.forEach((one, at) => {
    const s = getComputedStyle(one);
    out.push([`ring ${at}`, px(s.strokeWidth), s.fill, s.stroke, ""]);
  });
  return [out, root.querySelectorAll("input:not([type=hidden]), select, .preview-input").length];
}"""
COPY = """html => {
  const box = document.createElement("div");
  box.style.width = "390px";
  box.append(portalCopy(portalMain(html)));
  return document.body.appendChild(box);
}"""


def serve(folders):
    def answer(route):
        name = re.sub(r"^https?://[^/]+/", "", route.request.url)
        file = next((one / name for one in folders if (one / name).is_file()), None)
        route.fulfill(body=file.read_bytes(), content_type=mimetypes.guess_type(name)[0]) if file else route.fulfill(status=404)
    return answer


def check(browser, panel, samples, scheme):
    page = browser.new_page(viewport={"width": 1280, "height": 900}, color_scheme=scheme)
    page.route("**/*", serve([panel, ROOT / "host"]))
    page.goto("http://panel.test/index.html")
    page.wait_for_function("typeof portalCopy === 'function'")
    real = browser.new_page(viewport={"width": 390, "height": 900})
    real.route("**/*", serve([samples, ROOT / "host"]))
    faults, count, pages = [], 0, sorted(samples.glob("sample-*.html"), key=lambda one: int(one.stem[7:]))
    for sample in pages:
        html = sample.read_text()
        if "<header" not in html:  # The short pages about a link have no preview.
            continue
        real.goto("http://portal.test/" + sample.name)
        want, fields = real.locator("main").evaluate(LOOKS)
        box = page.evaluate_handle(COPY, html)
        shown, drawn = box.evaluate(LOOKS)
        box.evaluate("box => box.remove()")
        have = {}
        for text, *look in shown:
            have.setdefault(text, []).append(look)
        for text, *look in want:
            if not any(abs(one[0] - look[0]) <= 1 and one[1:] == look[1:] for one in have.get(text, [])):
                faults.append((scheme, sample.stem, text, look, have.get(text)))
            count += 1
        if fields != drawn:
            faults.append((scheme, sample.stem, "fields", fields, drawn))
    page.close()
    real.close()
    assert count > 200, count
    return faults


def main():
    with tempfile.TemporaryDirectory() as name:
        tmp = Path(name)
        samples = tmp / "samples"
        samples.mkdir()
        subprocess.run(["node", "--input-type=module", "-e",
                        'import {drawPages} from "./preview/draw.mjs"; drawPages(process.argv[1], "words")', samples],
                       cwd=ROOT, check=True)
        subprocess.run(["bash", ROOT / "openwrt/stage.sh", tmp / "pkg"], check=True, stdout=subprocess.DEVNULL)
        with sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=shutil.which("google-chrome"))
            faults = check(browser, tmp / "pkg/src/billing", samples, "light") + check(browser, tmp / "pkg/src/billing", samples, "dark")
            browser.close()
    for fault in faults:
        print("FAIL", *fault)
    if faults:
        sys.exit(1)
    print("PASS the customer pages inside the panel look like the real ones, light and dark")


if __name__ == "__main__":
    main()
