// Packaged billing only. Counted data of all customers together, and each
// customer's share of it. Days without counting are missing, never zero.
const totals = document.createElement("section");
totals.id = "totals";
totals.hidden = true;
totals.setAttribute("aria-labelledby", "totalsTitle");
const totalsStatus = node("p", ""), totalsView = document.createElement("div"), totalsPeriod = document.createElement("select");
const totalsEarlier = overviewButton("← Previous period", () => moveTotals(-1));
const totalsLater = overviewButton("Next period →", () => moveTotals(1));
let totalsBusy = false, totalsBack = 0;

{
  const heading = node("h1", "Data usage"), bar = document.createElement("div"), label = node("label", "Period ");
  heading.id = "totalsTitle";
  bar.className = "overview-bar";
  totalsStatus.setAttribute("role", "status");
  ["Daily", "Weekly", "Monthly", "Yearly"].forEach(text => totalsPeriod.add(new Option(text)));
  totalsPeriod.selectedIndex = 2;
  totalsPeriod.onchange = () => { totalsBack = 0; loadTotals(); };
  label.append(totalsPeriod);
  bar.append(label, totalsEarlier, totalsLater);
  totals.append(node("small", "ALL CUSTOMERS · DHAKA TIME"), heading, bar, totalsStatus, totalsView,
    node("p", "Traffic of registered devices through the router. It is not the total of the internet provider: " +
      "the router's own traffic and unregistered devices are not in it."));
  nearby.after(totals);
  addView("Usage", totals, () => loadTotals());
}

function moveTotals(step) {
  if (totalsBusy || totalsBack + step > 0) return;
  totalsBack += step;
  loadTotals();
}

const totalsDate = b => b.first === b.last ? recordDate(b.first) : recordDate(b.first) + " – " + recordDate(b.last);

// Read every interval first, so a partial period never looks complete.
async function readTotals(period, offset) {
  const series = [];
  let summary, next = "";
  do {
    const page = await post("usage", {kind:"chart", owner:"0", device:"0", period, offset, next});
    appendIntervals(series, page, period);
    summary = page.summary;
    next = page.next;
  } while (next);
  return {series, summary};
}

async function readShares(period, offset, skip) {
  const {frame} = await post("usage-totals", {frame:[[period, 1], [-offset, 2], [skip, 2]]
    .map(([n, size]) => n.toString(16).padStart(2 * size, "0")).join("")});
  if (typeof frame !== "string" || !/^[0-9a-f]{404}$/.test(frame)) throw new Error("Invalid totals");
  const at = (from, size) => BigInt("0x" + frame.slice(2 * from, 2 * (from + size)));
  const count = Number(at(0, 1));
  if (count > 8 || at(1, 1) > 1n) throw new Error("Invalid totals");
  const rows = [];
  for (let i = 0; i < count; i++) {
    const owner = at(10 + 24 * i, 8).toString(), up = at(18 + 24 * i, 8), down = at(26 + 24 * i, 8);
    // The directory answers with the next existing record, so compare the ID.
    const known = await post("customers", {after:(BigInt(owner) - 1n).toString()});
    rows.push({owner, up, down, name:known && known.id === owner ? known.name || "Unnamed customer" : null});
  }
  return {rows, more:at(1, 1) === 1n};
}

function shareRow({owner, up, down, name}, total) {
  const row = document.createElement("article"), used = up + down;
  const percent = total ? Number(used * 1000n / total) / 10 : 0, bar = document.createElement("meter");
  Object.assign(bar, {min:0, max:100, value:percent});
  bar.setAttribute("aria-hidden", "true");
  row.append(node("h3", (name === null ? "Deleted customer" : name) + " · " + customerId(owner)), bar,
    node("p", usageGB(used) + " · " + percent.toFixed(1) + "% of all"),
    node("p", "↓ Download " + usageGB(down) + " · ↑ Upload " + usageGB(up)));
  if (name !== null) row.append(overviewButton("Show customer", () => {
    showView(byId("directory"));
    find.value = customerId(owner);
    accountState.value = "";
    changeFilters();
    if (!scan.hidden) scan.click();
    find.focus();
  }));
  return row;
}

async function loadTotals() {
  if (totalsBusy || !csrf) return;
  const session = generation, period = totalsPeriod.selectedIndex, offset = totalsBack;
  const buttons = [totalsPeriod, totalsEarlier, totalsLater];
  totalsBusy = true;
  for (const el of buttons) el.disabled = true;
  totalsStatus.textContent = "Loading…";
  let first = 0;
  try {
    // A new reading during the walk ends it. Then start over once.
    const {series, summary} = await readTotals(period, offset).catch(e => {
      if (e.status !== 400) throw e;
      return readTotals(period, offset);
    });
    const hourly = period ? null : await usageHours("0", -offset, summary);
    first = summary.first;
    const total = BigInt(summary.total), shares = await readShares(period, offset, 0);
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
    chart.append(hourly || trafficChart(series, period, false, totalsDate));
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
    totalsView.replaceChildren(panel);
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
  totalsBack = 0;
  totalsPeriod.selectedIndex = 2;
  totalsStatus.textContent = "";
  totalsView.replaceChildren();
}
