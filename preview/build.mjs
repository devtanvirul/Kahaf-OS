// Run with Node 20+ from a checkout. The result is never staged for OpenWrt.
import fs from "node:fs";
import z from "node:zlib";
import vm from "node:vm";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import os from "node:os";
import path from "node:path";
import { drawPages, withLook } from "./draw.mjs";
const __dirname = fileURLToPath(new URL(".",import.meta.url));
const read = file => fs.readFileSync(__dirname + "/../" + file,"utf8");
const stage = read("openwrt/stage.sh").split("\n").find(line=>line.startsWith("{ cat native/panel/") && line.endsWith('/billing/app.js"'));
const source = [...stage.matchAll(/(native\/panel|host)\/\{([^}]+)\}\.js/g)]
  .flatMap(([,dir,names]) => names.split(",").map(name=>dir+"/"+name+".js"));
if (!source.includes("host/pocket.js") || !source.includes("host/app.js")) throw Error("Check panel file order");
const config = read("openwrt/kahaf-admin/Makefile");
const version = config.match(/^PKG_VERSION:=(.*)/m)[1]+"-r"+config.match(/^PKG_RELEASE:=(.*)/m)[1];
const main = read("host/index.html").split("defer></script>")[1].split("</html>")[0];
const lean = code => code.split("\n").map(row=>row.trimStart()).filter(row=>row && !row.startsWith("//")).join("\n");
const production = lean('const kahafVersion="'+version+'";\n'+source.map(read).join("\n"));
const css = "@layer river{"+read("host/style.css")+read("host/reports.css")+read("host/order.css")+"}"+withLook(read("host/lux.css"));
// What the router would send for the page of texts. The picture is drawn by the panel.
const work = fs.mkdtempSync(path.join(os.tmpdir(),"kahaf-demo-"));
drawPages(work,"words");
const file = name => fs.readFileSync(path.join(work,name),"utf8");
const samples = [];
for (let i=0;fs.existsSync(path.join(work,"sample-"+i+".html"));i++)
  samples.push(file("sample-"+i+".html").replace(/^[^]*?<main/,"<main").replace(/<figure class='?sky[^]*?<\/figure>/,""));
const words = [null,...file("words.tsv").trimEnd().split("\n").map(line => {
  const [,group,sample,hides,letters,label,standard=""] = line.split("\t");
  return {group:+group,sample:+sample,hides:hides==="1",letters:+letters,label,standard,own:null};
})];
fs.rmSync(work,{recursive:true,force:true});
if (samples.length!==31 || words.length!==120) throw Error("Check preview/pages.c");
const preview = lean(read("host/theme.js")+"\n"+production+"\nconst demoPages="+JSON.stringify({samples,words})+";\n"+read("preview/demo.js"))
  .replaceAll('"DOMContentLoaded"', '"preview-ready"').replaceAll('"kahaf.', '"demo.kahaf.');
new vm.Script(preview);
const gzip = bytes => z.gzipSync(bytes,{level:9});
// Terser 5.31, build time only. Leave public property names intact.
const compact = process.env.DEBUG_PREVIEW ? preview : (await import(process.env.TERSER || "../openwrt/pack/node_modules/terser/main.js")).minify_sync(preview,{
  ecma:2022, toplevel:true, compress:{passes:2}, mangle:true, format:{comments:false}
}).code;
new vm.Script(compact);
const styles=(css+read("preview/demo.css")).replace(/\/\*[\s\S]*?\*\//g,"").replace(/\s+/g," ");
const original = Buffer.from(JSON.stringify([main,styles,compact]));
const packed = spawnSync("python3",["-c","import sys,zopfli.gzip;sys.stdout.buffer.write(zopfli.gzip.compress(sys.stdin.buffer.read(),numiterations=18))"],{input:original});
const payload = packed.status===0 ? packed.stdout : gzip(original);
if (!z.gunzipSync(payload).equals(original)) throw Error("Preview compression failed");
const offline = `<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content="width=device-width, initial-scale=1">
<meta http-equiv=Content-Security-Policy content="default-src 'none'; style-src 'unsafe-inline'; img-src data:; font-src data:; script-src 'unsafe-inline'; form-action 'none'; base-uri 'none'">
<title>Kahaf OS · ${version} · Offline demo</title>
<body><p id=waiting style="margin:15vh auto;text-align:center;font:16px system-ui">Kahaf OS · Open this file in a recent Chrome, Edge, Safari or Firefox browser.</p>
<script>
(async()=>{
try{
const bytes=Uint8Array.from(atob("${payload.toString("base64")}"),c=>c.charCodeAt(0));
const [html,css,code]=await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"))).json();
const style=document.createElement("style"),app=document.createElement("script");
style.textContent=css;document.head.append(style);document.body.innerHTML=html;
app.textContent=code;document.body.append(app)
}catch(e){document.body.textContent="Open the downloaded HTML in an up-to-date browser. "+e.message}
})();
</script></body></html>`;
fs.writeFileSync(process.argv[2] || "Kahaf-OS-"+version.split("-")[0]+".html",offline);
console.log(version,source.length,"modules · demo gzip",payload.length,"· standalone",Buffer.byteLength(offline));
