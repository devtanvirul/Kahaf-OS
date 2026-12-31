// Packaged billing only. Counted data of all customers together, and each
// customer's share of it. Days without counting are missing, never zero.
const totals = document.createElement("section");
totals.id = "totals";
totals.hidden = true;
const totalsStatus = node("p", ""), totalsView = document.createElement("div"), totalsPeriod = document.createElement("select");
const totalsNote = node("p", ""), totalsAge = node("span", "");
const totalsEarlier = overviewButton("← Previous period", () => moveTotals(-1));
const totalsLater = overviewButton("Next period →", () => moveTotals(1));
let totalsBusy = false, totalsBack = 0, totalsMark = 0;

{
  const label = node("label", "Period ");
  totalsStatus.setAttribute("role", "status");
  ["Daily", "Weekly", "Monthly", "Yearly"].forEach(text => totalsPeriod.add(new Option(text)));
  totalsPeriod.selectedIndex = 2;
  totalsPeriod.onchange = () => { totalsBack = totalsMark = 0; loadTotals(); };
  label.append(totalsPeriod);
  const jump = dayJump(day => { totalsBack = periodOf(day, totalsPeriod.selectedIndex); totalsMark = Number(laterPlain(day)); loadTotals(); });
  totalsNote.className = "hint";
  totals.append(pageHead(totals, "Data usage", node("p", "All customers together. Dates follow Dhaka time.")),
    block("list-bar totals-bar", label, totalsEarlier, totalsLater, jump), totalsStatus, totalsView);
  totalsNote.append(node("span", "Traffic of registered devices through the router. It is not the total of the internet provider: " +
      "the router's own traffic and unregistered devices are not in it."), totalsAge);
  nearby.after(totals);
  addView("Usage", totals, () => loadTotals(), "chart", "Insights");
}

function moveTotals(step) {
  if (totalsBusy || totalsBack + step > 0) return;
  totalsBack += step;
  totalsMark = 0;
  loadTotals();
}

const totalsDate = b => b.first === b.last ? recordDate(b.first) : recordDate(b.first) + " – " + recordDate(b.last);

// Every interval in one answer, so a partial period never looks complete.
async function readTotals(period, offset, owner = "0", device = "0") {
  const ask = () => post("usage-chart", {kind:"chart", owner, device, period, offset, next:""});
  // A new reading, or another usage question, during the walk ends it. Then ask once more.
  const series = [], page = await ask().catch(error => { if (error.status !== 400) throw error; return ask(); });
  appendIntervals(series, page, period);
  return {series, summary:page.summary};
}

// Eight customers at most, those with the most data first.
async function readShareRows(period, offset, skip) {
  const {frame} = await post("usage-totals", {frame:[[period, 1], [-offset, 2], [skip, 2]]
    .map(([n, size]) => n.toString(16).padStart(2 * size, "0")).join("")});
  if (typeof frame !== "string" || !/^[0-9a-f]{404}$/.test(frame)) throw new Error("Invalid totals");
  const at = (from, size) => BigInt("0x" + frame.slice(2 * from, 2 * (from + size)));
  const count = Number(at(0, 1));
  if (count > 8 || at(1, 1) > 1n) throw new Error("Invalid totals");
  const rows = [];
  for (let i = 0; i < count; i++)
    rows.push({owner:at(10 + 24 * i, 8).toString(), up:at(18 + 24 * i, 8), down:at(26 + 24 * i, 8)});
  return {rows, more:at(1, 1) === 1n};
}

// Every customer with data in the period. The first answer says if there are
// more, then four questions go out together. Null rows never look like zero:
// a failed part fails the whole.
async function readAllShares(period, offset) {
  const used = new Map();
  for (let skip = 0, together = 1; skip < 4096; [skip, together] = [skip + 8 * together, 4]) {
    const parts = await Promise.all(Array.from({length:together}, (_, i) => readShareRows(period, offset, skip + 8 * i)));
    for (const {rows} of parts) for (const {owner, up, down} of rows) used.set(owner, {up, down});
    if (!parts.at(-1).more) return used;
  }
  throw new Error("Too many totals");
}

async function readShares(period, offset, skip, most = 8) {
  const {rows, more} = await readShareRows(period, offset, skip);
  rows.splice(most);
  const known = rows.length ? await customerRows(rows.map(row => row.owner)) : new Map();
  for (const row of rows) row.name = known.has(row.owner) ? known.get(row.owner).name || "Unnamed customer" : null;
  return {rows, more};
}

function shareRow({owner, up, down, name}, total) {
  const row = document.createElement("article"), used = up + down;
  const percent = total ? Number(used * 1000n / total) / 10 : 0, bar = document.createElement("meter");
  Object.assign(bar, {min:0, max:100, value:percent});
  bar.setAttribute("aria-hidden", "true");
  row.append(node("h2", (name === null ? "Deleted customer" : name) + " · " + customerId(owner)), bar,
    node("p", usageGB(used) + " · " + percent.toFixed(1) + "% of all"),
    node("p", "↓ Download " + usageGB(down) + " · ↑ Upload " + usageGB(up)));
  if (name !== null) row.append(overviewButton("Show customer", () => showCustomer(owner)));
  return row;
}

async function loadTotals() {
  if (totalsBusy || !csrf) return;
  const session = generation, period = totalsPeriod.selectedIndex, offset = totalsBack, day = totalsMark;
  const buttons = [totalsPeriod, totalsEarlier, totalsLater];
  totalsBusy = true;
  for (const el of buttons) el.disabled = true;
  totalsStatus.textContent = "Loading…";
  let first = 0;
  try {
    const [{series, summary}, shares] = await Promise.all([readTotals(period, offset), readShares(period, offset, 0)]);
    const hourly = period ? null : await usageHours("0", -offset, summary);
    first = summary.first;
    const total = BigInt(summary.total);
    if (session !== generation) return;
    const panel = document.createElement("section"), list = document.createElement("div"), chart = document.createElement("div");
    const flags = ["", "In progress", "Pending", "Overdue", "Incomplete"].filter((text, i) => text && summary.flags & (1 << i));
    panel.className = "panel";
    chart.className = "usage";
    panel.append(node("h2", totalsDate(summary)), node("b", summary.recorded ? usageGB(total) : "No recorded data"));
    if (summary.recorded) {
      const legend = document.createElement("div");
      legend.className = "legend";
      legend.append(node("small", "↓ Download " + usageGB(summary.down)), node("small", "↑ Upload " + usageGB(summary.up)));
      chart.append(legend);
    }
    chart.append(hourly || trafficChart(series, period, false, totalsDate, day));
    panel.append(chart, node("p", "Days with records: " + summary.recorded + " of " + summary.elapsed +
      (flags.length ? " · " + flags.join(" · ") : "")));
    list.className = "nearby-list";
    list.append(...shares.rows.map(row => shareRow(row, total)));
    const more = overviewButton("Show more customers", async () => {
      more.disabled = true;
      try {
        const page = await readShares(period, offset, list.childElementCount);
        if (session !== generation || !list.isConnected) return;
        list.append(...page.rows.map(row => shareRow(row, total)));
        more.hidden = !page.more;
      } catch { if (session === generation) totalsStatus.textContent = "Could not read more customers."; }
      finally { more.disabled = false; }
    });
    more.hidden = !shares.more;
    totalsAge.textContent = " Read at " + clockNow() + ". Numbers are saved every few minutes, so the newest traffic can be missing.";
    totalsView.replaceChildren(panel, totalsNote);
    if (period) panel.append(usageTable(series, totalsDate, day));
    if (shares.rows.length) totalsView.append(node("h2", "Customers by data used"), list, more);
    totalsStatus.textContent = "";
  } catch (e) {
    if (session === generation) {
      totalsView.replaceChildren();
      totalsStatus.textContent = e.status === 404 || !trafficStored ? "No usage records yet. Turn on data usage collection on the System page." :
        "Could not read the usage. Try again.";
    }
  } finally {
    if (session === generation) {
      totalsBusy = totalsPeriod.disabled = false;
      totalsEarlier.disabled = !first || first <= 20200101;
      totalsLater.disabled = !offset;
    }
  }
}

function closeTotals() {
  totalsBusy = totalsPeriod.disabled = totalsEarlier.disabled = false;
  totalsLater.disabled = true;
  totalsBack = totalsMark = 0;
  totalsPeriod.selectedIndex = 2;
  totalsStatus.textContent = "";
  totalsView.replaceChildren();
}
