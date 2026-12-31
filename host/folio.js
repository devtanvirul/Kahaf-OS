// Packaged billing only. The tabs of an open customer. Overview keeps what the
// card had before. Every other tab is read when it is opened.
const folioTabs = ["Overview", "Billing", "Payments", "Devices", "Usage", "Activity", "Notes"];
const folioToday = () => new Date(Date.now() + 21600000).toISOString().slice(0, 10);
const folioYears = 3, folioFrom = () => laterPlain(shiftDate(folioToday(), -366 * folioYears));
// What each customer has used this month, read once for all.
let monthUsed = null, monthUsedAt = 0;
async function readMonthUsed() {
  if (monthUsed && performance.now() - monthUsedAt < 300000) return monthUsed;
  const session = generation, used = await readAllShares(2, 0);
  if (session === generation) { monthUsed = used; monthUsedAt = performance.now(); }
  return used;
}

function sumsOf(lines) {
  const list = document.createElement("dl");
  list.className = "sums";
  for (const [name, value] of lines) list.append(...laterLine(name, value));
  return list;
}

const folioPages = {
  async Billing(row, title) {
    const [{by}, {rows}] = await Promise.all([readDues(), readBook({first:folioFrom(), last:laterPlain(folioToday()), owner:row.id, what:1})]);
    const due = by.get(row.id), promises = rows.filter(entry => entry.promised !== "0"), out = [];
    if (due && due.fee) {
      out.push(sumsOf([["Monthly fee", taka(due.fee)], ["Previous dues", taka(due.due > due.fee ? due.due - due.fee : 0n)], ...(due.extra ? [["Extra for overdue days", taka(due.extra)]] : []),
        ["Credit", taka(due.credit)], ["Total due", taka(due.due)], ["Paid through", recordDate(due.end)], ["Grace last day", due.last === "0" ? "Unlimited" : recordDate(due.last)],
        ["Last payment", due.paid === "0" ? "None on record" : recordDate(due.paid) + " · " + taka(due.amount)]]));
      // A promise was missed when the next entry after it came later than its last day.
      const kept = entry => { const next = rows[rows.indexOf(entry) - 1]; return (next ? next.day : laterPlain(folioToday())) <= entry.promised; };
      if (promises.length) {
        const missed = promises.filter(entry => !kept(entry)).length;
        out.push(node("h3", "Pay next month"), node("p", promises.length + (promises.length === 1 ? " promise" : " promises") + " in " + folioYears + " years" + (missed ? " · " + missed + " missed" : "")),
          ...promises.slice(0, 6).map(entry => block("folio-row", node("span", recordDate(entry.day) + " · until " + recordDate(entry.promised)), chip(...(!kept(entry) ? ["Missed", "bad"] : rows[0] === entry ? ["Open", "warn"] : ["Kept", "good"])))));
      }
    } else out.push(node("p", "Free plan. There is nothing to collect."));
    if (row.fee !== "0") out.push(block("actions", overviewButton("Pay next month", () => openLater(row.id, title)), overviewButton("Billing settings", () => tariffEditor(row.id, title)),
      overviewButton("Account statement", () => businessReport(row.id, title)), overviewButton("Adjust balance", () => adjustBalance(row.id, title))));
    return out;
  },
  async Payments(row, title, again) {
    const {rows, more} = await readBook({first:"20000101", last:laterPlain(folioToday()), owner:row.id}, 4);
    if (!rows.length) return [node("p", "No payment on record.")];
    return [...rows.map(entry => {
      const edit = overviewButton("Edit details", () => editReceipt(entry, title, again)), paper = overviewButton("Receipt", () => showReceipt(entry, title));
      for (const button of [edit, paper]) button.setAttribute("aria-label", button.textContent + " #" + entry.revision);
      return block("folio-row" + (entry.reversed ? " reversed" : ""), block("", node("strong", taka(entry.amount) + (entry.reversed ? " · Reversed" : "")),
        node("small", recordDate(entry.paid) + " · #" + entry.revision + (entry.method ? " · " + bookWays[entry.method] : "") + (entry.reference ? " · " + entry.reference : "") + (entry.edit ? " · Edited" : "")),
        node("small", entry.months + (entry.months === 1 ? " month" : " months") + " · Paid through " + recordDate(entry.end) + (entry.credit ? " · Credit " + taka(entry.credit) : ""))), block("folio-act", paper, ...(entry.reversed ? [] : [edit])));
    }), ...(more ? [node("p", "Older payments are in the account statement.")] : []),
      node("p", "To change an amount or take a payment back, use Pay, then Correction or Reverse payment.")];
  },
  async Devices(row, title) {
    const [seen, near, {rows}] = await Promise.all([readSeen(), readPresence().catch(() => []), readBook({first:"20000101", last:laterPlain(folioToday()), owner:row.id, what:2}, 4)]);
    const mine = [...seen].filter(([, device]) => device.owner === row.id), out = [];
    for (const [mac, device] of mine) {
      const here = near?.find(one => one.mac === mac), first = rows.findLast(change => change.to === mac), random = Boolean(parseInt(mac.slice(0, 2), 16) & 2);
      const act = action => overviewButton(action, async () => {
        const {entry} = await deviceEntry(row.id, mac).catch(() => ({}));
        if (!entry) { message.textContent = "The device list changed. Open the customer again."; return; }
        if (action === "Replace") editCustomer(row.id, {device:entry});
        else moveDevice(row, entry, title);
      });
      out.push(block("folio-row", block("", node("strong", here?.name || "Device"), node("code", mac),
        node("small", (here?.state === 1 ? "Online now" + (here.address ? " · " + here.address : "") + (here.port ? " · " + (here.via === 2 ? "Wi-Fi " : "cable ") + here.port : "") : seenText(device)) + (first ? " · Added " + recordDate(first.day) : "")),
        ...(random ? [node("small", "Private address. The phone may change it, and then it needs approval again. Turn off \"Private address\" for this Wi-Fi on the phone.")] : [])),
        block("folio-act", act("Replace"), act("Move"))));
    }
    if (!mine.length) out.push(node("p", "No device is registered."));
    const past = rows.filter(change => change.from || change.to);
    if (past.length) out.push(node("h3", "Device history"), ...past.slice(0, 30).map(change => block("folio-row", node("span", bookLine(change)), node("small", recordDate(change.day)))));
    return out;
  },
  async Usage(row) {
    const used = await readMonthUsed(), mine = used.get(row.id), today = cardsUsed?.get(row.id);
    const rank = [...used].sort((a, b) => a[1].up + a[1].down < b[1].up + b[1].down ? 1 : -1).findIndex(([id]) => id === row.id) + 1;
    return [sumsOf([["This month", usageGB(mine ? mine.up + mine.down : 0n)], ["Download", usageGB(mine?.down || 0n)], ["Upload", usageGB(mine?.up || 0n)],
      ["Today", cardsUsed ? usageGB(today || 0n) : "Not read yet"], ...(rank ? [["Place among all customers", rank + " of " + used.size]] : [])]),
      node("p", "The report below shows days, hours and single devices. Totals leave out the router itself and devices that are not registered.")];
  },
  async Activity(row) {
    const range = {first:folioFrom(), last:laterPlain(folioToday()), owner:row.id}, [money, changes] = await Promise.all([readBook({...range, what:1}, 4), readBook({...range, what:2}, 4)]);
    const rows = [...money.rows, ...changes.rows].sort((a, b) => b.day - a.day);
    return rows.length ? rows.slice(0, 80).map(entry => block("folio-row", node("span", bookLine(entry)), node("small", entry.day === "0" ? "" : recordDate(entry.day)))) : [node("p", "Nothing on record.")];
  },
  async Notes(row, title, again) {
    const all = await readFolios(true), mine = all.get(row.id) || emptyCard(row.id);
    return [folioForm(mine, [...new Set([...all.values()].map(one => one.group).filter(Boolean))].sort(), async () => { await again("Saved."); paintFolios(); })];
  },
};

// The entry of a device in the list of its customer, as the forms need it.
async function deviceEntry(owner, mac) {
  const plainMac = mac.replaceAll(":", "");
  for (let after = "0", n = 0; n < 1000; n++) {
    const entry = await post("devices", {owner, after});
    if (!entry) break;
    if (entry.mac === plainMac) return {entry};
    after = entry.id;
  }
  return {};
}

// To another customer. Both steps have their own review, so a stop in between
// leaves a device without a customer, never with two.
function moveDevice(row, entry, title) {
  const mac = entry.mac.match(/../g).join(":");
  pickCustomer("Move device", {note:mac + " leaves " + title + ". First confirm the removal, then the new owner.", chosen:async target => {
    if (target.id === row.id) { message.textContent = "This device already belongs to " + title + "."; return; }
    const session = generation, open = editing;
    await editCustomer(row.id, {device:entry, detach:true});
    const modal = editor;
    if (!modal || editing === open) return;
    const wait = setInterval(async () => {
      if (session !== generation) return clearInterval(wait);
      if (modal.isConnected || confirming) return;
      clearInterval(wait);
      const still = await deviceEntry(row.id, mac).catch(() => ({entry}));
      if (session === generation && !still.entry && !editor) editCustomer(target.id, {device:{id:"0", mac:""}, address:mac});
    }, 200);
  }});
}

// ---- The lines on the cards ----

const folioPaints = new WeakMap();
function paintFolios() {
  for (const {el} of records) folioPaints.get(el)?.();
}
let folioBusy = false;
async function loadFolios() {
  if (folioBusy || !csrf || directory.hidden) return;
  folioBusy = true;
  try { await Promise.all([readDues(), readFolios()]); paintFolios(); }
  catch { /* The cards work without these lines. */ }
  finally { folioBusy = false; }
}

{
  const made = card;
  card = function folioCard(...given) {
    const article = made(...given), {row} = records.find(item => item.el === article), box = article.querySelector(".sheet-box");
    if (!box) return article;
    const title = row.name || customerId(row.id), tabs = block("tabs folio-tabs"), pane = block("sheet-pane"), line = node("small", "");
    tabs.setAttribute("role", "group");
    tabs.setAttribute("aria-label", "Parts of " + title);
    pane.hidden = true;
    line.className = "card-line";
    line.hidden = true;
    let serial = 0;
    async function pick(name, text = "") {
      const attempt = ++serial, session = generation;
      box.classList.toggle("other-tab", name !== "Overview");
      box.dataset.tab = name;
      box.scrollTop = 0;
      for (const tab of tabs.children) tab.setAttribute("aria-pressed", String(tab.textContent === name));
      const here = [...tabs.children].find(tab => tab.textContent === name);
      tabs.scrollLeft = here.offsetLeft - tabs.offsetLeft - (tabs.clientWidth - here.offsetWidth) / 2;
      pane.hidden = name === "Overview";
      if (pane.hidden) return;
      if (!text) pane.replaceChildren(node("p", "Reading…"));
      try {
        const parts = await folioPages[name](row, title, note => pick(name, note || " "));
        if (attempt !== serial || session !== generation) return;
        const status = node("p", text.trim());
        status.setAttribute("role", "status");
        pane.replaceChildren(...parts, status);
        // The report of the days stands right below.
        const report = article.querySelector(".usage");
        if (name === "Usage" && report && !report.hasChildNodes()) report.show("0");
      } catch { if (attempt === serial && session === generation) pane.replaceChildren(node("p", "Could not read this. Try again."), overviewButton("Try again", () => pick(name))); }
    }
    tabs.append(...folioTabs.map(name => overviewButton(name, () => { if (!confirming) pick(name); })));
    tabs.firstChild.setAttribute("aria-pressed", "true");
    box.querySelector(".sheet-top").append(tabs);
    box.querySelector(".sheet-top").after(pane);
    // Pay and saved changes belong to the Overview.
    article.showOverview = () => pick("Overview");
    article.showTab = pick;
    article.querySelector(".card-top small").after(line);
    folioPaints.set(article, () => {
      const due = dues?.by.get(row.id), group = folios?.get(row.id)?.group, parts = [];
      if (due?.due) parts.push(taka(due.due) + " due");
      if (due?.promised) parts.push("pays next month");
      if (due && due.paid !== "0") parts.push("last paid " + recordDate(due.paid));
      if (group) parts.push(group);
      line.textContent = parts.join(" · ");
      line.hidden = !parts.length;
    });
    folioPaints.get(article)();
    return article;
  };
  const open = openSheet, show = showView, close = closeLive;
  openSheet = function openFolio(owner) {
    if (sheetOwner !== owner) records.find(item => item.row.id === owner)?.el.showOverview?.();
    open(owner);
  };
  showView = function showFolios(section) {
    show(section);
    if (section === directory) loadFolios();
  };
  closeLive = () => { close(); folios = dues = monthUsed = null; };
}

// ---- Groups ----

async function openGroups() {
  const modal = journalDialog("Groups"), list = block("folio-list"), info = node("p", "Reading…"), session = generation;
  info.setAttribute("role", "status");
  modal.append(info, list, node("p", "Set the group on the Notes tab of a customer, or for several with Select customers and Edit selected plans."), overviewButton("Close", () => modal.close()));
  modal.showModal();
  try {
    const [{rows}, cards] = await Promise.all([readDues(true), readFolios(true)]), groups = new Map();
    if (session !== generation || !modal.open) return;
    for (const row of rows) {
      const name = cards.get(row.id)?.group || "", sum = groups.get(name) || {count:0, fee:0n, due:0n, month:0n};
      sum.count++;
      for (const key of ["fee", "due", "month"]) sum[key] += row[key];
      groups.set(name, sum);
    }
    info.textContent = "";
    list.replaceChildren(...[...groups].sort((a, b) => !a[0] - !b[0] || a[0].localeCompare(b[0])).map(([name, sum]) => {
      const open = overviewButton(name || "No group", () => { modal.close(); showView(byId("billing")); openDues("All customers", name || "-"); });
      open.className = "link";
      return block("folio-row", block("", open, node("small", sum.count + (sum.count === 1 ? " customer" : " customers") + " · " + taka(sum.fee) + " / month")),
        block("", node("strong", taka(sum.due) + " due"), node("small", taka(sum.month) + " paid this month")));
    }));
  } catch { info.textContent = "Could not read the groups. Try again."; }
}
customerTools.append(iconButton("users", "Groups", openGroups));
