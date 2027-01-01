// Packaged billing only. The month in numbers on Billing and Overview, and what
// waits for the owner today. Every number opens the list behind it.
let businessTurn = 0;
function businessTile(label, value, note, action) {
  const tile = overviewButton("", action);
  tile.append(node("span", label), node("b", value), node("small", note));
  return tile;
}
const businessSum = (rows, of) => rows.reduce((sum, row) => sum + of(row), 0n);

// How much of the month is in, as one line.
function businessRate(cash, expected) {
  const share = expected ? Math.min(100, Number(cash * 1000n / expected) / 10) : 0, bar = node("i", ""), text = node("span", taka(cash) + " of " + taka(expected) + " collected"), line = block("rate", text, node("b", expected ? share.toFixed(0) + "%" : "—"), block("rate-bar", bar));
  bar.style.width = share + "%";
  return line;
}

// What came in belongs to the chosen month. What is open is as of now.
async function businessTiles(month) {
  const today = folioToday(), first = month.replace("-", "") + "01", end = laterEnd(first, 0, 31), now = month === today.slice(0, 7);
  const [page, {rows}] = await Promise.all([readStatement(first, now ? laterPlain(today) : end), readDues()]);
  const open = kind => () => { showView(byId("billing")); openDues(kind); };
  const report = () => businessReport("0", "Business report");
  const promised = rows.filter(row => row.promised), previous = businessSum(rows, row => row.periods > 1 && row.due > row.fee ? row.due - row.fee : 0n);
  const people = (count, text) => count + (count === 1 ? " customer" : " customers") + text;
  const due = rows.filter(row => row.due), credit = rows.filter(row => row.credit);
  const discount = page.sums[4] + page.sums[5];
  return {rate:businessRate(page.cash, page.expected), month:[
    businessTile("Collected", taka(page.cash), page.ways.reduce((sum, way) => sum + way.count, 0) + " payments", report),
    businessTile("Expected", taka(page.expected), people(page.accounts, " with a bill"), open("All customers")),
    businessTile("Collection rate", page.expected ? (Number(page.cash * 1000n / page.expected) / 10).toFixed(1) + "%" : "—", "Collected of expected", report),
    businessTile("Discounts", taka(discount), "Discounts and waived dues", report)], now:[
    businessTile("Outstanding", taka(businessSum(due, row => row.due)), people(due.length, ""), open("Unpaid")),
    businessTile("Previous dues", taka(previous), "Part of outstanding, from earlier months", open("Previous dues")),
    businessTile("Promised", taka(businessSum(promised, row => row.due)), "Part of outstanding, " + people(promised.length, ""), open("Pay next month")),
    businessTile("Advance balance", taka(businessSum(credit, row => row.credit)), people(credit.length, " with credit"), open("With credit"))]};
}

const businessPanel = document.createElement("section");
{
  const month = document.createElement("input"), into = block("business-tiles"), now = block("business-tiles"), status = node("p", ""), rules = node("p", ""), nowTitle = node("h3", "Open now");
  businessPanel.className = "panel business";
  businessPanel.setAttribute("aria-label", "Billing summary");
  Object.assign(month, {type:"month", min:"2020-01"});
  month.setAttribute("aria-label", "Month of the summary");
  status.setAttribute("role", "status");
  rules.className = "hint";
  businessPanel.append(block("panel-head", node("h2", "Billing summary"), month), into, nowTitle, now, rules, status);
  billingTools.after(businessPanel);
  async function load() {
    const attempt = ++businessTurn, session = generation;
    month.max = folioToday().slice(0, 7);
    if (!month.value || month.value > month.max) month.value = month.max;
    status.textContent = into.childElementCount ? "" : "Reading…";
    try {
      const tiles = await businessTiles(month.value);
      if (attempt !== businessTurn || session !== generation) return;
      into.replaceChildren(tiles.rate, ...tiles.month);
      now.replaceChildren(...tiles.now);
      nowTitle.hidden = false;
      status.textContent = "";
      const rule = await tariffRead("0");
      if (attempt !== businessTurn || session !== generation) return;
      rules.textContent = rule.monthly ? "Monthly bills" + (rule.defaultDay ? " until day " + rule.defaultDay : "") + (rule.defaultGrace ? ", grace through day " + rule.defaultGrace + " of the next month" : "") + ". No extra charge for overdue days." :
        "Overdue days are charged extra now. Billing settings can turn this off.";
    } catch { if (attempt === businessTurn && session === generation) status.textContent = "The summary could not be read. Open this page again."; }
  }
  month.onchange = load;
  const show = showView, close = closeLive;
  showView = function showBusiness(section) {
    show(section);
    if (section.id === "billing") load();
  };
  closeLive = () => {
    close();
    businessTurn++;
    into.replaceChildren();
    now.replaceChildren();
    nowTitle.hidden = true;
    status.textContent = rules.textContent = month.value = "";
  };
  nowTitle.hidden = true;
}

// ---- Overview ----

const deskPanel = document.createElement("section"), deskTiles = block("business-tiles"), deskTasks = block("folio-list"), deskRecent = block("folio-list");
{
  const tasks = block("panel", block("panel-head", node("h2", "Today’s tasks")), deskTasks);
  const recent = block("panel", block("panel-head", node("h2", "Recent activity")), deskRecent);
  deskPanel.className = "desk";
  deskPanel.hidden = true;
  deskPanel.setAttribute("aria-label", "Business today");
  deskPanel.append(block("panel business", block("panel-head", node("h2", "This month"), linkButton("Billing", () => showView(byId("billing")))), deskTiles), block("overview-columns wide", tasks, recent));
  attention.before(deskPanel);
}

function deskTask(count, text, color, action) {
  const row = overviewButton("", action);
  row.append(chip(String(count), color), node("span", text), icon("right"));
  return row;
}

async function loadDesk(session) {
  const alive = () => session === generation && csrf, today = laterPlain(folioToday());
  const quiet = promise => promise.catch(() => null);
  for (const el of [deskTiles, deskTasks, deskRecent]) if (!el.childElementCount) el.append(node("p", "Reading…"));
  deskPanel.hidden = false;
  try {
    // All at once: over a phone line each question costs a round trip. A part
    // that cannot be read leaves only its own place empty.
    const [{rows}, copies, flash, names, recent] = await Promise.all([businessTiles(folioToday().slice(0, 7)).then(tiles => {
      if (alive()) deskTiles.replaceChildren(tiles.rate, tiles.month[0], tiles.now[0], tiles.now[1], tiles.now[3]);
      return readDues();
    }), quiet(post("ledger-list", {frame:"01"}).then(({frame}) => backupRows(frame))), quiet(readForeign()), quiet(readNames()),
      quiet(readBook({first:laterPlain(shiftDate(folioToday(), -31)), last:today, what:1}, 1)), todayReady]);
    if (!alive()) return;
    const list = kind => () => { showView(byId("billing")); openDues(kind); }, tasks = [];
    const add = (count, one, more, color, action) => { if (count) tasks.push(deskTask(count, count === 1 ? one : more, color, action)); };
    add(claimList.querySelectorAll(".claim").length, "payment to check", "payments to check", "warn", () => claims.scrollIntoView({block:"start"}));
    add(rows.filter(row => row.state === "Grace" && !row.promised && row.last === today).length, "grace period ends today", "grace periods end today", "bad", list("Grace ends today"));
    add(rows.filter(row => row.promised && row.last === today).length, "promise to pay is for today", "promises to pay are for today", "warn", list("Pay next month"));
    add(rows.filter(row => row.promised && row.last < today && row.due).length, "promise to pay was missed", "promises to pay were missed", "bad", list("Pay next month"));
    add(rows.filter(row => row.fee && row.end === today).length, "bill is due today", "bills are due today", "warn", list("Due today"));
    add((presence || []).filter(row => row.owner === "0").length, "device without a customer", "devices without a customer", "warn", () => openDevices("new"));
    add(flash?.rows.length || 0, "warning on the customer network", "warnings on the customer network", "bad", () => foreignNotes[0].scrollIntoView({block:"center"}));
    if (copies) {
      const daily = Math.max(copies[5].saved, copies[6].saved), saved = backupSaved.read(), days = Math.floor((Date.now() - saved) / 86400000);
      if (daily && Date.now() / 1000 - daily > 2 * 86400) tasks.push(deskTask("!", "The automatic backup does not work", "bad", () => backupButton.click()));
      if (days > 13) tasks.push(deskTask("!", saved ? "Last backup download was " + days + " days ago" : "Download a backup to this device", "warn", () => backupButton.click()));
    }
    deskTasks.replaceChildren(...tasks);
    if (!tasks.length) deskTasks.append(node("p", "Nothing waits for you today."));
    const entries = (recent?.rows || []).filter(row => row.day !== "0").slice(0, 8);
    deskRecent.replaceChildren(...entries.map(row => {
      const line = overviewButton("", () => showCustomer(row.id));
      line.append(node("span", (names?.get(row.id) || customerId(row.id)) + " · " + bookLine(row)), node("small", recordDate(row.day)));
      return line;
    }));
    if (!entries.length) deskRecent.append(node("p", recent ? "No entry in the last 31 days." : "Could not read the entries."));
  } catch {
    if (!alive()) return;
    // Never look as if nothing waits.
    deskTasks.replaceChildren(node("p", "The tasks could not be read. Press Refresh."));
    if (!deskTiles.childElementCount) deskTiles.append(node("p", "The month could not be read. Press Refresh."));
  }
}

{
  const load = loadAttention, close = closeLive;
  loadAttention = async session => {
    await Promise.all([loadDesk(session), load(session)]);
  };
  closeLive = () => {
    close();
    deskPanel.hidden = true;
    for (const el of [deskTiles, deskTasks, deskRecent]) el.replaceChildren();
  };
}
