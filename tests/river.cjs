// Exercise the production clock code without a browser or the local timezone.
const fs=require("node:fs"), vm=require("node:vm"), assert=require("node:assert/strict");
const art=fs.readFileSync(__dirname+"/../host/art.js","utf8");
const root={dataset:{}};
const code=art.slice(art.indexOf("function riverTime"),art.indexOf("// Only paths and solid fills"));
let callback;
const hour=vm.runInNewContext(code+"\nriverTime",{
  document:{documentElement:root,addEventListener(){}},
  setInterval(fn,ms){assert.equal(ms,60000);callback=fn;}
});
for (const [time,name] of [["00:00","night"],["05:59","night"],["06:00","morning"],["15:59","morning"],
                           ["16:00","afternoon"],["18:59","afternoon"],["19:00","night"],["23:59","night"]])
  assert.equal(hour(Date.parse("2026-12-29T"+time+":00+06:00")),name);
root.dataset.sky="";callback();
assert.equal(root.dataset.sky,hour());
console.log("PASS morning, afternoon and night in Dhaka");
