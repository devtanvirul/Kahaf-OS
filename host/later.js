// Packaged billing only. "Pay next month": after a call the owner lets a
// customer go on until a day of the owner's choice. The router keeps the day,
// counts the months and switches the internet off. See backend/billing.h.
const laterMost = 366, laterMonths = n => n + (n === 1 ? " month" : " months");
const laterWords = row => laterMonths(row.months) + " due";
let laterRows = null, laterBusy = false, laterAgain = false;
const laterPaints = new WeakMap();

// Whole customers who pay next month, by number, or only the given one.
async function readLater(only) {
  const rows = new Map();
  let after = only ? BigInt(only) - 1n : 0n, today = "";
  for (let more = true; more;) {
    const {frame} = await post("postponed", {frame:after.toString(16).padStart(16, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid list");
    const n = (at, size) => BigInt("0x" + frame.slice(2 * at, 2 * (at + size)));
    const count = Number(n(0, 1));
    today = String(n(2, 4));
    more = n(1, 1) === 1n;
    if (more && !count) throw new Error("Invalid list");
    for (let i = 0, at = 6; i < count; i++) {
      const size = Number(n(at + 43, 1)), id = n(at, 8);
      if (id <= after || size > 128 || at + 44 + size > 1610) throw new Error("Invalid list");
      after = id;
      const name = Uint8Array.from(frame.slice(2 * at + 88, 2 * (at + 44 + size)).match(/../g) || [], h => parseInt(h, 16));
      rows.set(String(id), {id:String(id), fee:n(at + 16, 8), due:n(at + 24, 8), end:String(n(at + 32, 4)), last:String(n(at + 36, 4)),
        months:Number(n(at + 40, 1)), anchor:Number(n(at + 41, 1)), on:n(at + 42, 1) === 1n, name:new TextDecoder("utf-8", {fatal:true}).decode(name)});
      at += 44 + size;
    }
    if (only) break;
  }
  return {rows, today};
}
const readLaterOne = async id => { const {rows, today} = await readLater(id); return {row:rows.get(id) || null, today}; };

// The dates of the router, as text without signs. The same steps as in backend/billing.c.
const laterDashed = day => String(day).replace(/(....)(..)(..)/, "$1-$2-$3"), laterPlain = day => day.replaceAll("-", "");
const laterNext = (day, by) => laterPlain(shiftDate(laterDashed(day), by));
function laterEnd(end, months, anchor) {
  const month = Number(end.slice(0, 4)) * 12 + Number(end.slice(4, 6)) - 1 + months, year = Math.floor(month / 12);
  const last = new Date(Date.UTC(year, month % 12 + 1, 0)).getUTCDate();
  return String(year * 10000 + (month % 12 + 1) * 100 + Math.min(anchor, last));
}

function laterLine(name, value) {
  return [node("dt", name), node("dd", value)];
}

// Every unpaid month and the total, on the card of the Overview.
// Part of a month pays for its first days, a thirtieth of the fee each.
function paidUpTo(row, months, credit) {
  const end = months ? laterEnd(row.end, months, row.anchor) : row.end, next = laterEnd(row.end, months + 1, row.anchor);
  const days = Number(credit * 30n / row.fee), day = laterNext(end, days);
  return {days, day:day < next ? day : laterNext(next, -1)};
}
const laterCredit = row => row.fee * BigInt(row.months) - row.due;

function laterSums(row) {
  const list = document.createElement("dl"), shown = Math.min(row.months, 6), credit = laterCredit(row), part = credit > 0n && credit < row.fee;
  list.className = "sums";
  for (let i = 1; i <= shown; i++)
    list.append(...laterLine(recordDate(laterNext(i > 1 ? laterEnd(row.end, i - 1, row.anchor) : part ? paidUpTo(row, 0, credit).day : row.end, 1)) + " – " + recordDate(laterEnd(row.end, i, row.anchor)),
      taka(i === 1 && part ? row.fee - credit : row.fee)));
  if (row.months > shown) list.append(...laterLine(laterMonths(row.months - shown) + " more", taka(row.fee * BigInt(row.months - shown))));
  if (credit && !part) list.append(...laterLine("Credit", "− " + taka(credit)));
  const total = laterLine("Total due", taka(row.due));
  for (const el of total) el.className = "sum";
  list.append(...total);
  return list;
}

// The dialog. stop asks to switch the internet off at once instead of choosing a day.
// days offers the internet for so many days from today, as after a part payment.
async function openLater(id, name, stop = false, paidDays = 0) {
  if (confirming || !csrf) return;
  discardPayment();
  const current = editing, session = generation;
  let plan, had, today;
  try {
    plan = await post("plan", {owner:id});
    ({row:had, today} = await readLaterOne(id));
  } catch { if (csrf && current === editing) message.textContent = "Could not open this customer. Try again."; return; }
  if (current !== editing || !csrf) return;
  const modal = document.createElement("dialog"), alive = () => session === generation && editor === modal;
  editor = modal;
  modal.className = "customer-editor later";
  const title = stop ? "Turn off now" : "Pay next month", info = node("p", ""), list = document.createElement("dl"), days = block("day-options");
  modal.setAttribute("aria-label", title);
  info.setAttribute("role", "status");
  list.className = "sums";
  const label = node("label", "Last day with internet"), day = document.createElement("input");
  Object.assign(day, {type:"date", min:laterDashed(today), max:shiftDate(laterDashed(today), laterMost)});
  label.append(day);
  const yes = overviewButton("Confirm", save), no = overviewButton("Cancel", closeEditor), back = overviewButton("Back to the usual grace days", () => { usual = true; look(); });
  yes.className = "primary";
  back.className = "link";
  back.hidden = !had || stop;
  // Only for somebody who is without internet now.
  const skip = document.createElement("input"), skipLabel = node("label", ""), usualDays = Number(plan.graceCode) - 1;
  skip.type = "checkbox";
  skip.onchange = () => { touched = true; look(); };
  skipLabel.append(skip, node("span", "Do not charge the days without internet"));
  skipLabel.hidden = stop || (had ? had.on : plan.forced !== "1" && (usualDays < 0 || laterNext(plan.end, usualDays) >= today));
  let serial = 0, wait, review = null, reviewed = 0, busy = false, touched = false, usual = false, chosen = "";
  const wanted = () => stop ? laterNext(today, -1) : usual ? "0" : laterPlain(day.value);
  // The end of the month that runs now, and the end of that calendar month.
  function options(end, months, anchor) {
    // Day 5 of the next month comes first: until then the owner gives time for the bill.
    const first = laterEnd(end, Math.max(months, 1), anchor), second = laterEnd(first.slice(0, 6) + "01", 0, 31);
    const known = [...new Set([laterEnd(today.slice(0, 6) + "01", 1, 5), first, second])].filter(value => value >= today && laterDashed(value) <= day.max);
    const other = overviewButton("Other date", () => { day.focus(); day.showPicker?.(); });
    days.replaceChildren(...known.map(value => {
      const quick = overviewButton(recordDate(value).slice(0, 5), () => { day.value = laterDashed(value); touched = true; usual = false; look(); });
      quick.setAttribute("aria-label", "Until " + recordDate(value));
      quick.dataset.day = value;
      return quick;
    }), other);
    return known[0];
  }
  function mark() {
    for (const quick of days.children) quick.setAttribute("aria-pressed", String(!usual && (quick.dataset.day ? quick.dataset.day === chosen : ![...days.children].some(el => el.dataset.day === chosen))));
  }
  const ask = until => laterReview(id, plan.revision, until, until !== "0" && !stop && skip.checked);
  const failed = error => refused(error) ? error.message : [400, 404].includes(error.status) ?
    "The router did not accept this. Choose another day. If that fails, the account changed meanwhile: close and open this again." : "The router did not answer. Try again.";
  async function look() {
    const attempt = ++serial;
    clearTimeout(wait);
    chosen = wanted();
    review = null;
    yes.disabled = true;
    info.textContent = "";
    list.replaceChildren();
    mark();
    if (!usual && !stop && (!day.value || day.value < day.min || day.value > day.max)) {
      info.textContent = "Choose a day from today to " + recordDate(laterPlain(day.max)) + ".";
      return;
    }
    if (had && chosen === had.last && had.on) { info.textContent = "This is the day that is set now."; return; }
    try {
      const result = await ask(chosen);
      if (attempt !== serial || !alive()) return;
      // The router counts the months. The proposed days follow that count.
      if (!touched && !stop && !usual && result.months && (result.end !== plan.end || result.months !== (had ? had.months : 1))) {
        const best = options(result.end, result.months, result.anchor);
        touched = true;
        if (best && best !== chosen) { day.value = laterDashed(best); return look(); }
      }
      mark();
      review = result;
      reviewed = performance.now();
      if (usual) list.append(...laterLine("Internet until", result.last === "0" ? "No last day" : recordDate(result.last)), ...laterLine("Due now, with the overdue days", taka(result.due)));
      else {
        list.append(...laterLine("Due now · " + laterMonths(result.months), taka(result.due)));
        if (result.from !== "0") list.append(...laterLine("From " + recordDate(result.from) + " · " + laterMonths(result.months + 1), taka(result.then)));
        if (!stop) list.append(...laterLine("Extra for overdue days", taka(0)));
      }
      yes.disabled = false;
    } catch (error) { if (attempt === serial && alive()) info.textContent = failed(error); }
  }
  day.oninput = () => { touched = true; usual = false; serial++; yes.disabled = true; clearTimeout(wait); wait = setTimeout(() => { if (alive()) look(); }, 250); };
  async function save() {
    if (busy || !review || confirming) return;
    busy = confirming = true;
    for (const el of modal.querySelectorAll("button,input")) el.disabled = true;
    info.textContent = "Saving…";
    let asked = false, saved = false;
    try {
      // The router forgets a review after a minute. Another one must say the same.
      if (performance.now() - reviewed > 50000) {
        const again = await ask(chosen);
        if (again.sums !== review.sums) throw Object.assign(new Error("Changed"), {status:400});
        review = again;
      }
      asked = true;
      const result = await post("customer-confirm", {owner:id, approval:review.approval});
      saved = true;
      if (result.owner !== id) throw new Error("Customer mismatch");
    } catch (error) {
      if (session !== generation) return;
      busy = confirming = false;
      if (asked && !(!saved && [400, 404, 409, 507].includes(error.status))) {
        leave(error.status === 403 && !saved ? "Nothing was saved." : "Outcome uncertain. Sign in again and check customer details.");
        return;
      }
      for (const el of modal.querySelectorAll("button,input")) el.disabled = false;
      yes.disabled = true;
      info.textContent = "Nothing was saved. " + failed(error);
      return;
    }
    if (session !== generation) return;
    staleOverview();
    closeCollection();
    const text = customerId(id) + " · " + (stop ? "The internet is off." : usual ? "Back to the usual grace days." : "Internet until " + recordDate(review.last) + ".");
    closeEditor();
    confirming = false;
    await renewCard(id, session);
    if (session !== generation) return;
    message.textContent = text;
    loadLater();
    if (!overview.hidden) overviewRefresh.click();
  }
  modal.oncancel = event => { event.preventDefault(); if (!busy) closeEditor(); };
  modal.append(node("h2", title), node("p", stop ? name + ". The internet goes off now. The customer page asks for the bill, and a payment turns it on again." :
    name + ". The internet stays on until the day you choose."));
  if (!stop) modal.append(label, days, skipLabel);
  modal.append(list);
  if (!stop) {
    const note = node("p", "The payment page opens each time a phone joins the Wi-Fi, as in the grace period.");
    note.className = "later-note";
    modal.append(note);
  }
  modal.append(info, block("actions", yes, no), back);
  const best = options(had ? had.end : plan.end, had ? had.months : 1, had ? had.anchor : Number(plan.end.slice(6)));
  day.value = laterDashed(paidDays ? laterNext(today, paidDays - 1) : had?.on ? had.last : best || laterNext(today, 7));
  touched = Boolean(paidDays);
  document.body.append(modal);
  modal.showModal();
  (stop ? no : day).focus();
  look();
}

// ---- The list on the Billing page ----

const laterPanel = document.createElement("section"), laterList = block("later-list"), laterSum = chip("", "warn"), laterNote = node("p", "");
laterPanel.className = "panel later-panel";
laterPanel.hidden = true;
laterPanel.setAttribute("aria-label", "Paying next month");
laterPanel.append(block("panel-head", node("h2", "Paying next month"), laterSum), laterNote, laterList);
receipts.before(laterPanel);

function paintLater() {
  for (const {el} of records) laterPaints.get(el)?.();
  const rows = [...(laterRows?.values() || [])].sort((a, b) => a.last.localeCompare(b.last));
  laterPanel.hidden = !rows.length;
  laterSum.textContent = taka(rows.reduce((sum, row) => sum + row.due, 0n));
  laterNote.textContent = rows.length + (rows.length === 1 ? " customer" : " customers");
  laterList.replaceChildren(...rows.map(row => {
    const el = overviewButton("", () => showCustomer(row.id));
    el.append(node("strong", row.name || "Unnamed customer"), node("b", taka(row.due)),
      node("small", (row.on ? "Off after " : "Off since ") + recordDate(row.on ? row.last : laterNext(row.last, 1))), node("small", laterMonths(row.months)));
    return el;
  }));
}

async function loadLater() {
  if (!csrf) return;
  if (laterBusy) { laterAgain = true; return; }
  const session = generation;
  laterBusy = true;
  let rows = null;
  try { ({rows} = await readLater()); } catch { /* Old figures would mislead. The page works without the list. */ }
  if (session !== generation) return;
  laterBusy = false;
  laterRows = rows;
  paintLater();
  if (laterAgain) { laterAgain = false; loadLater(); }
}

{
  const made = card, show = showView, close = closeLive;
  card = function laterCard(...given) {
    const article = made(...given), {row} = records.find(item => item.el === article);
    if (row.state !== "Grace" && row.state !== "Expired") return article;
    const text = node("strong", ""), small = node("small", "Pay next month");
    const change = overviewButton("", () => openLater(row.id, row.name || customerId(row.id)));
    article.querySelector(".plan").after(block("guest-code later-strip", block("", small, text), change));
    laterPaints.set(article, () => {
      const now = laterRows?.get(row.id);
      const credit = now ? laterCredit(now) : 0n;
      text.textContent = now ? laterWords(now) + (credit > 0n && credit < now.fee ? " · paid up to " + recordDate(paidUpTo(now, 0, credit).day) : "") + " · " + (now.on ? "off after " : "off since ") + recordDate(now.on ? now.last : laterNext(now.last, 1)) : laterRows ? "Not agreed" : "—";
      change.textContent = now ? "Change date" : "Choose a day";
    });
    laterPaints.get(article)();
    return article;
  };
  showView = function showLater(section) {
    show(section);
    if (section === directory || section.id === "billing") loadLater();
  };
  closeLive = () => {
    close();
    laterRows = null;
    laterBusy = laterAgain = false;
    paintLater();
  };
}
