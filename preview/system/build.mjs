// Run with Node 20+ after build.sh: node build.mjs OUT_FOLDER FILE.html
// Joins the compiled programs, the panel's own scripts and the page around them.
import fs from "node:fs";
import z from "node:zlib";
import vm from "node:vm";
const [out, target] = process.argv.slice(2), here = new URL(".", import.meta.url);
const near = name => fs.readFileSync(new URL(name, here), "utf8"), made = name => fs.readFileSync(out + "/" + name, "utf8");
const swap = (code, from, to, least = 1) => {
  const parts = code.split(from);
  if (parts.length <= least) throw Error("Not found any more: " + from);
  return parts.join(to);
};
let scripts = made("pkg/src/billing/theme.js").replace('"use strict";', "") + "\n" + made("pkg/src/billing/app.js").replace('"use strict";', "");
scripts = swap(scripts, '"DOMContentLoaded"', '"panel-ready"');
scripts = swap(scripts, "location.reload()", "panelAgain()", 3);
scripts = swap(scripts, "location.hostname", '"192.168.1.1"', 2);
const version = /const kahafVersion="([\d.]+)-r\d+"/.exec(scripts)?.[1];
if (version !== "0.66.0") throw Error("The guide in page.html tells of 0.66.0. Look at it before a newer version");
const panel = 'function openPanel(panelAgain,fetch){"use strict";\n' + scripts + `
return {signed:()=>Boolean(csrf),here:()=>views.find(v=>!v.section.hidden)?.name,view:name=>views.find(v=>v.name===name)?.tabs[0].click(),
customer:id=>showCustomer(id),devices:which=>openDevices(which),backups:()=>backupButton.click()};
}`;
const main = fs.readFileSync(new URL("../../host/index.html", here), "utf8").split("defer></script>")[1].split("</html>")[0].replace("<button class=\"primary\" disabled>", "<button class=\"primary\">");
const lean = css => css.replace(/\/\*[^]*?\*\//g, "").replace(/\s+/g, " ");
const code = "const demoPanel=" + JSON.stringify(main) + ",demoStyle=" + JSON.stringify(lean(near("page.css"))) + ",demoFrame=" + JSON.stringify(near("page.html").replace(/>\s+</g, "> <")) + ";\n" +
  // The programs keep the browser's own clock: the page moves the other one.
  "const kahafSystem=(Date=>{" + made("system.js") + "\nreturn kahafSystem})(Date);\n" + panel + "\n" + near("page.js");
new vm.Script(code);
const original = Buffer.from(JSON.stringify([lean(made("pkg/src/billing/style.css") + near("around.css")), code]));
const payload = z.gzipSync(original, {level:9}).toString("base64");
fs.writeFileSync(target, `<!DOCTYPE html>
<html lang="bn">
<head>
<meta charset="utf-8">
<title>Kahaf OS ${version} · পুরো সিস্টেমের ডেমো</title>
<meta name="claude:search" content="Kahaf OS ${version} emulator demo: ISP owner panel, customer phone pages, billing, grace, payments, guide in Bengali. Kahaf OS ডেমো, এমুলেটর, বিলিং, কাস্টমারের ফোন। Sample data only.">
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>body{margin:0}#waiting{margin:28vh 20px;text-align:center;font:18px/1.6 system-ui,"Noto Sans Bengali",sans-serif}</style>
</head>
<body>
<p id="waiting">Kahaf OS ডেমো খুলছে…</p>
<script>
(async () => {
  const waiting = document.getElementById("waiting");
  try {
    const bytes = Uint8Array.from(atob(${JSON.stringify(payload)}), c => c.charCodeAt(0));
    const [css, code] = await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"))).json();
    const style = document.createElement("style"), script = document.createElement("script");
    style.textContent = css;
    document.head.append(style);
    waiting.remove();
    script.textContent = code;
    document.body.append(script);
  } catch (error) {
    waiting.textContent = "ডেমোটা খুলতে পারেনি। নতুন ভার্সনের Chrome, Edge, Firefox বা Safari লাগবে। (" + error.message + ")";
  }
})();
</script>
</body>
</html>
`);
console.log(version, Math.round(fs.statSync(target).size / 1024) + " KB");
