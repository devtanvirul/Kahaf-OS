"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs"), vm = require("node:vm");
const panel = {card() {}};
vm.runInNewContext(fs.readFileSync("host/reports.js", "utf8"), panel);
for (const [bytes, expected] of [["0","0.00"],["1","<0.01"],["4999999","<0.01"],
  ["5000000","0.01"],["995000000","1.00"],["999994999999","999.99"],["999995000000","1.00 TB"],["1000000000000","1.00 TB"],
  ["10601870000000","10.60 TB"],["9007199254741003","9007.20 TB"],
  ["18446744073709551615","18446744.07 TB"]])
  assert.equal(panel.usageGB(bytes), / TB$/.test(expected) ? expected : expected + " GB");
const rows = Array.from({length:29}, (_, i) => ({
  id:String(i+1), usage:{first:20240201+i, last:20240201+i, recorded:1, elapsed:1,
    down:"1", up:i ? "0" : "9007199254740993"}
}));
const summary = {first:20240201,last:20240229,elapsed:29,recorded:29,down:"29",up:"9007199254740993"};
const series = [];
for (let i=0; i<29; i+=3)
  panel.appendIntervals(series, {rows:rows.slice(i,i+3), summary, next:i<27}, 2);
assert.equal(series.length,29);
for (const patch of [{down:"30"}, {up:"9007199254740992"}, {elapsed:28}, {recorded:28}])
  assert.throws(() => panel.appendIntervals(series.slice(0,27),
    {rows:rows.slice(27), summary:{...summary,...patch}},2), /Inconsistent/);
assert.throws(() => panel.appendIntervals([], {rows:rows.slice(0,3), summary},2), /continuation/);
assert.throws(() => panel.appendIntervals([], {rows:rows.slice(1,4), summary},2), /interval/);
console.log("PASS byte rounding, leap month, missing pages and chart reconciliation");
