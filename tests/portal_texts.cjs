// The panel shows what the router will show: same standard texts, same words
// for days and same stored row. The router's side is tests/portal_texts.c.
const assert = require("assert"), fs = require("fs"), {execFileSync} = require("child_process");
const source = fs.readFileSync("host/payments.js", "utf8");
const from = source.indexOf("// The standard texts of policy/portal_settings.c"), to = source.indexOf("const portalOffset");
const more = source.indexOf("// Standard texts and times of the last fields"), end = source.indexOf("async function reviewPortal");
assert(from > 0 && to > from && more > to && end > more);
const {standard, first, payload, fill} = new Function(source.slice(from, to) + source.slice(more, end) +
  "return {standard:portalStandard, first:portalFirst, payload:portalPayload, fill:portalFill}")();
const fields = change => {
  const all = {0:"Kahaf OS", 1:"", 2:"", ...standard, 7:"0", ...change};
  return Array.from({length:11}, (_, i) => all[i]);
};
const count = row => row.split("\x1f").length;
// The row of an untouched installation is the one that every earlier package can read.
const c = fs.readFileSync("policy/portal_settings.c", "utf8");
assert(c.includes(`#define FIRST_GRACE "${first}"`) && count(payload(fields())) === 8 && payload(fields()).includes(first));
assert(count(payload(fields({8:"নতুন"}))) === 10 && count(payload(fields({10:"5"}))) === 11);

const own = "{name}|{bill}|{date}|{due}|{days}|{left}|আগামী {left} দিনের মধ্যে|{left} দিনের মধ্যে|{days} দিন পার হ\u09dfে গেছে|" +
  "{days} দিন পার হ\u09af\u09bcে গেছে|{Name}|{{name}}|{left} দিন|<b>&\"'";
const cases = [];
for (const [grace, end, due, days, left] of [[1, 20261220, 20261227, 4, 3], [1, 20261220, 20261227, 7, 0], [1, 20261220, 0, 400, -1],
  [0, 20261220, 20261220, 9, 0], [0, 20261230, 20261224, 0, 0]])
  for (const change of [{}, {3:"{days} {left}", 4:own, 5:"{days} {date}", 6:own, 10:"60"}])
    cases.push({grace, end, due, days, left, values:fields(change)});
const input = cases.map(k => [k.grace, k.end, k.due, k.days, k.left, Buffer.from(payload(k.values)).toString("hex")].join(" ")).join("\n") + "\n";
const lines = execFileSync(process.argv[2], {input, encoding:"utf8"}).split("\n");
const day = n => n ? [n % 100, Math.floor(n / 100) % 100, Math.floor(n / 10000)].map(x => String(x).padStart(2, "0")).join("/") : "সীমাহীন";
const escape = s => s.replace(/[&<>"']/g, x => ({"&":"&amp;", "<":"&lt;", ">":"&gt;", '"':"&quot;", "'":"&#39;"})[x]);
cases.forEach((k, i) => {
  const sample = {name:"রহিম <উদ্দিন>", bill:500, days:k.days, left:k.left, date:day(k.due), due:day(k.grace ? k.end : k.due)};
  const at = k.grace ? 3 : 5;
  assert.strictEqual(lines[i], `${k.values[10]} <h1>${escape(fill(k.values[at], sample))}</h1><p>${escape(fill(k.values[at + 1], sample))}`);
});
console.log("PASS the panel previews the portal texts like the router: standard texts, days, dates and stored row");
