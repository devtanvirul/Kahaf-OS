// Standalone customer design sample. Same drawing and paper styles as the panel.
// No admin bundle, external font, real customer, account change or payment flow.
import fs from "node:fs";
const read = name => fs.readFileSync(new URL("../"+name,import.meta.url),"utf8");
const asset=read("policy/landscape.h").split("landscape[]={")[1];
const svg=[...asset.matchAll(/"(.*)"/g)].map(t=>t[1]).join("").replace("class=sky",'class="ridge"');
const colors=read("host/style.css").split("\n").filter(t=>t.startsWith(":root[data-sky=")).join("");
const styles=read("host/reports.css").split("\n").filter(t=>/^\.(portal-page|preview-)/.test(t)&&!t.includes(".pay")&&!t.includes(" ol")&&!t.includes(" li")&&!t.includes(".open")).join("");
const version=read("openwrt/kahaf-admin/Makefile").match(/^PKG_VERSION:=(.*)/m)[1];
const art=read("host/art.js"), clock=art.slice(art.indexOf("function riverTime"),art.indexOf("function setRiverTime"));
const file=`<!doctype html><html lang="bn"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; form-action 'none'; base-uri 'none'">
<title>কাহাফ · পোর্টাল ডেমো</title><style>
*{box-sizing:border-box}body{background:#f4f7fc;margin:0;padding:16px 12px;font:14px system-ui,sans-serif;color:#122442}
nav{display:flex;gap:8px;max-width:362px;margin:0 auto 12px}
select{flex:1;min-width:0;border:1px solid #c8d5e8;border-radius:12px;background:#fff;color:#14335a;padding:6px 8px;min-height:44px;font:inherit;font-size:16px}
:focus-visible{outline:2px solid #2258ce;outline-offset:2px}
:root[data-sky=night] body{background:#09172e}h3{letter-spacing:0}
[hidden]{display:none!important}.ridge{display:block;stroke:none}.preview-head b{overflow-wrap:anywhere}
small.note{display:block;text-align:center;color:#576887;font-size:12px;margin:15px 0}
:root[data-sky=night] .note{color:#b5c8e6}
${colors}${styles}</style>
<nav><select aria-label="সময়" id="time"><option value="">স্বয়ংক্রিয় · ঢাকা</option><option value="morning">সকাল</option><option value="afternoon">বিকেল</option><option value="night">রাত</option></select>
<select aria-label="সংযোগের অবস্থা" id="pick"><option>অতিরিক্ত সময়</option><option>মেয়াদ শেষ</option><option>সক্রিয়</option><option>বন্ধ</option><option>নতুন ডিভাইস</option></select></nav>
<main class="portal-page warn">
<div class="preview-head">${svg}<b>নীলাকাশ নেটওয়ার্ক</b><em id="tag">অতিরিক্ত সময়</em></div>
<svg class="preview-sign" viewBox="0 0 24 24" aria-hidden="true"><path id="sign" d="M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2"/></svg>
<h3 id="title"></h3><p id="desc"></p>
<section id="amount">মোট বিল<strong id="total"></strong></section>
<dl id="list"></dl>
<section hidden class="preview-mac" id="device">আপনার ডিভাইসের MAC<strong>02:CA:11:00:00:31</strong><span>Private MAC</span></section>
<details id="help"><summary>বিল পরিশোধের তথ্য</summary><p>বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।</p></details>
<p class="preview-author">Developed by <b>Tanvirul Islam</b><br><strong>devtanvirul.com</strong></p>
</main><small class="note">Kahaf OS ${version} · নমুনা পোর্টাল</small>
<script>
const el=id=>document.getElementById(id), pick=el("pick"), time=el("time");
${clock}
const paint=()=>document.documentElement.dataset.sky=time.value||riverTime();
paint();time.onchange=paint;setInterval(paint,60000);document.addEventListener("visibilitychange",paint);
const clock=el("sign").getAttribute("d"),lock="M4 11h16v10H4zM7 11V8a5 5 0 0 1 10 0v3",wifi="M2 9q10-9 20 0M5 13q7-6 14 0M9 17q3-3 6 0M12 20h.01";
function show(){
 const i=pick.selectedIndex, bill=i<2;
 document.querySelector("main").className="portal-page "+(i===0?"warn":i===2?"good":"bad");
 el("tag").textContent=i===4?"অনিবন্ধিত":pick.options[i].text;
 el("sign").setAttribute("d",[clock,lock,wifi,lock,wifi+"M3 3l18 18"][i]);
 el("title").textContent=["বিল পরিশোধের সময় হয়েছে","ইন্টারনেটের মেয়াদ শেষ","ইন্টারনেট চালু আছে","সংযোগ বন্ধ আছে","আপনার ইন্টারনেট এখনও সচল হয়নি"][i];
 el("desc").textContent=["প্রিয় রহিম উদ্দিন, সংযোগ চালু রাখতে আগামী ৩ দিনের মধ্যে ৳৫৬৭ পরিশোধ করুন।","ইন্টারনেট চালু করতে অনুগ্রহ করে বকেয়া বিল পরিশোধ করুন।","এই ডিভাইস থেকে ইন্টারনেট ব্যবহার করতে পারবেন।","সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।","ইন্টারনেট চালু করতে এই MAC ঠিকানাটি অ্যাডমিনকে দিন।"][i];
 el("amount").hidden=el("help").hidden=!bill;el("help").open=false;
 el("device").hidden=i!==4;el("list").hidden=i===4;el("list").replaceChildren();
 el("total").textContent=i?"৳৬১৭":"৳৫৬৭";
 const date=new Intl.DateTimeFormat("bn-BD",{timeZone:"Asia/Dhaka",day:"numeric",month:"short",year:"numeric"}).format(Date.now()+(i?-8:3)*86400000);
 const rows=[["গ্রাহক","রহিম উদ্দিন"]];
 if(bill)rows.push(["মাসিক বিল","৳৫০০"],[i?"বাড়তি ৭ দিনের বিল":"বাড়তি ৪ দিনের বিল",i?"৳১১৭":"৳৬৭"],["জমা আছে","৳০"],[i?"মেয়াদ শেষ":"শেষ সময়",date]);
 for(const pair of rows)pair.forEach((v,n)=>{const item=document.createElement(n?"dd":"dt");item.textContent=v;el("list").append(item)});
}
pick.onchange=show;show();
</script></html>`;
fs.writeFileSync(process.argv[2]||`Kahaf-Portal-${version}.html`,file);
console.log("Standalone customer preview",Buffer.byteLength(file),"bytes");
