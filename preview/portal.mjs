// The customer pages in one file for a browser: the real pages of policy/portal_page.c,
// drawn by preview/pages.c with made-up data. Needs a C compiler and SQLite, runs offline.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {execFileSync} from "node:child_process";
const root = path.join(import.meta.dirname, ".."), work = fs.mkdtempSync(path.join(os.tmpdir(), "kahaf-pages-"));
const read = name => fs.readFileSync(path.join(root, name), "utf8");
const version = read("openwrt/kahaf-admin/Makefile").match(/^PKG_VERSION:=(.*)/m)[1];
const c = (folder, names) => names.split(" ").map(name => folder + "/" + name + ".c");
try {
  execFileSync(process.env.CC || "cc", ["-std=c11", "-D_DEFAULT_SOURCE", "-O1", ...c("backend", "billing storage registry"),
    ...c("policy", "leases portal portal_page portal_settings payment_note payqr claims"), "preview/pages.c",
    process.env.SQLITE_LIB || "-lsqlite3", "-o", path.join(work, "pages")], {cwd:root, stdio:"inherit"});
  execFileSync(path.join(work, "pages"), [work]);
  const states = [["grace", "বিল বাকি"], ["soon", "বিল বাকি, নিজে বন্ধ হয়"], ["expired", "মেয়াদ শেষ, QR সহ"], ["form", "টাকা পাঠানোর পর"], ["wait", "যাচাই চলছে"],
    ["missed", "টাকা পাওয়া যায়নি"], ["paid", "বিল পাওয়া গেছে"], ["on", "ইন্টারনেট চালু"], ["blocked", "সংযোগ বন্ধ"], ["new", "নতুন ডিভাইস"],
    ["guest", "ভুল গেস্ট কোড"], ["done", "সেটিংস বদলেছে"], ["note", "অনেক অনুরোধ"]];
  // The page takes the colours of the hour from the router. Here they are chosen.
  const palettes = [...read("policy/landscape.h").split("river_palette")[1].split("landscape")[0].matchAll(/"(:root\{.*?\})"/g)].map(one => one[1]);
  if (palettes.length !== 3) throw Error("Expected three colour sets");
  const pages = states.map(([name]) => {
    const text = fs.readFileSync(path.join(work, name + ".html"), "utf8"), used = palettes.find(one => text.includes(one));
    if (!used) throw Error("No colours in " + name);
    return text.replace(used, "PALETTE").replace(/<meta http-equiv=refresh[^>]*>/, "").replace(/<meta http-equiv=Content-Security-Policy[^>]*>/, "");
  });
  const art = read("host/art.js"), clock = art.slice(art.indexOf("function riverTime"), art.indexOf("function setRiverTime"));
  const plain = value => JSON.stringify(value).replaceAll("<", "\\u003c");
  const file = `<!doctype html><html lang="bn"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; frame-src 'self'; form-action 'none'; base-uri 'none'">
<title>গ্রাহক পোর্টাল · নমুনা</title><style>
*{box-sizing:border-box}html,body{height:100%}body{display:flex;flex-direction:column;margin:0;background:#0b2239;color:#fff;font:14px system-ui,sans-serif}
nav{display:flex;gap:8px;width:100%;max-width:560px;margin:0 auto;padding:10px 14px}
select{flex:1;min-width:0;min-height:44px;padding:6px 10px;font:inherit;font-size:16px;color:#0b2239;background:#fff;border:0;border-radius:12px}
:focus-visible{outline:3px solid #7fe0ea;outline-offset:2px}iframe{flex:1;width:100%;border:0}
p{margin:0;padding:0 14px 8px;text-align:center;font-size:13px;color:#d5e0e6}</style>
<nav><select id="time" aria-label="সময়"><option value="">স্বয়ংক্রিয় · ঢাকা</option><option value="morning">সকাল</option><option value="afternoon">বিকেল</option><option value="night">রাত</option></select>
<select id="pick" aria-label="অবস্থা">${states.map(([, label]) => "<option>" + label + "</option>").join("")}</select></nav>
<p>নমুনা · সংস্করণ ${version} · বানানো তথ্য, কোনো বোতাম টাকা বা অনুরোধ পাঠায় না</p>
<iframe id="page" title="গ্রাহকের পাতা" sandbox="allow-same-origin"></iframe>
<script>
const pages = ${plain(pages)}, palettes = ${plain(palettes)};
${clock}
const el = id => document.getElementById(id), page = el("page");
let shown = "";
// Links of the page lead to the state that follows, as on the router.
const next = {"/bill":3, "/done":11, "/guest#guest":10};
function show() {
  const hour = el("time").value || riverTime(), text = pages[el("pick").selectedIndex].replace("PALETTE", palettes[["morning", "afternoon", "night"].indexOf(hour)]);
  if (text === shown) return;
  shown = page.srcdoc = text;
}
page.onload = () => page.contentDocument.addEventListener("click", event => {
  const link = event.target.closest("a, button");
  if (!link) return;
  event.preventDefault();
  const to = next[link.getAttribute("href")];
  if (to) { el("pick").selectedIndex = to; show(); }
});
el("time").onchange = el("pick").onchange = show;
setInterval(show, 60000);
show();
</script></html>`;
  fs.writeFileSync(process.argv[2] || `Kahaf-Portal-${version}.html`, file);
  console.log("Customer pages", version, "·", states.length, "states ·", Buffer.byteLength(file), "bytes");
} finally {
  fs.rmSync(work, {recursive:true, force:true});
}
