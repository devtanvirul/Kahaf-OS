"""Inspect native renderer output directly. No live DNS or interception."""
import shutil
import sys
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

root = Path(sys.argv[1]).resolve()
with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
    page = browser.new_page(viewport={"width":360,"height":740})
    network = []
    page.on("request",lambda req: network.append(req.url) if not req.url.startswith("file:") else None)
    for state in ("grace","expired"):
        page.goto((root/(state+".html")).as_uri())
        grace = state=="grace"
        expect(page.get_by_role("heading")).to_have_text(
            "বিল পরিশোধের সময় হয়েছে" if grace else "ইন্টারনেটের মেয়াদ শেষ")
        expect(page.locator("img,script,form,iframe")).to_have_count(0)
        expect(page.locator("strong")).to_have_text("৳517" if grace else "৳458")
        # What the bill is made of, then how to pay it: each opens on a tap.
        expect(page.locator("article dl")).to_be_hidden()
        page.locator("article summary").click()
        expect(page.locator("article dl")).to_be_visible()
        expect(page.locator("details p")).to_be_hidden()
        page.locator("main > details > summary").click()
        expect(page.locator("details p")).to_have_text("রিমা <img> {bill} · " + ("৳517" if grace else "৳458") + " · " +
                                                     ("04/03/2024" if grace else "28/02/2024"))
        if grace:
            assert page.locator("main > article > p").first.inner_text()=="প্রথম লাইন\nদ্বিতীয় লাইন ৳517"
            expect(page.locator("main > a")).to_have_attribute("href","tel:+8801700000000")
            assert "01711112222" not in page.content()
        else:
            expect(page.locator("main > a")).to_have_count(0)
            expect(page.locator("main")).to_contain_text("01711112222")
            # 500 taka, 5 days of grace and the credit.
            expect(page.locator("main")).to_contain_text("মাসিক বিল৳500বাড়তি ৫ দিনের বিল৳83জমা আছে৳125")
        expect(page.locator("footer")).to_have_text("Developed by Tanvirul Islamdevtanvirul.com")
        # Names left and values right, each pair on one line.
        assert page.evaluate("""[...document.querySelectorAll('dt')].every(dt => {
            const a = dt.getBoundingClientRect(), b = dt.nextElementSibling.getBoundingClientRect();
            return dt.nextElementSibling.tagName === 'DD' && a.top === b.top && a.right <= b.left; })""")
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
    assert not network
    browser.close()
print("PASS Bengali portal pages, instructions, escaping, contact and privacy at 360px")
