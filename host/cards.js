// Packaged billing only. One customer: a line in the list with the days left,
// the speed now, Pay and Open. Open shows the sheet with everything else: what
// was used today, the plan, the devices and all actions.
// Totals and presence are read once for all cards when the page opens.
let cardsUsed = null, cardsUsedAt = 0, cardsBusy = false;
const cardPaints = new WeakMap();
let sheetOwner = "", sheetInert = [], sheetWanted = "";

const sheetOf = owner => records.find(item => item.row.id === owner)?.el.querySelector(".sheet");

// The page behind an open sheet takes no key and no click. Messages stay.
function openSheet(owner) {
  if (sheetOwner && sheetOwner !== owner) closeSheet();
  const sheet = sheetOf(owner);
  if (!sheet || !csrf) return;
  releaseSheet();
  sheetOwner = owner;
  sheet.hidden = false;
  document.body.classList.add("sheet-open");
  for (let el = sheet; el !== document.body; el = el.parentElement)
    for (const other of el.parentElement.children)
      if (other !== el && other !== message && !other.inert && !/^(DIALOG|SCRIPT)$/.test(other.tagName)) {
        other.inert = true;
        sheetInert.push(other);
      }
  if (!sheet.contains(document.activeElement)) sheet.querySelector(".sheet-close").focus({preventScroll:true});
  const ready = sheetReady;
  sheetReady = null;
  ready?.(owner);
}

function releaseSheet() {
  for (const el of sheetInert) el.inert = false;
  sheetInert = [];
  document.body.classList.remove("sheet-open");
}

function closeSheet() {
  if (!sheetOwner) return;
  const sheet = sheetOf(sheetOwner);
  sheetOwner = "";
  releaseSheet();
  if (!sheet) return;
  sheet.hidden = true;
  if (typeof discardPayment === "function" && !confirming) discardPayment();
  sheet.parentElement.querySelector(".open")?.focus({preventScroll:true});
}

// Closed by the owner. order.js goes back to the page and the filters from before.
let leaveSheet = closeSheet;
// Called once with the customer whose sheet has just opened.
let sheetReady = null;

document.addEventListener("keydown", event => {
  if (event.key === "Escape" && sheetOwner && !document.querySelector("dialog[open]")) leaveSheet();
});

// How long the paid month still runs, or how long the bill is due.
function customerTrip(row) {
  const end = row.end.replace(/(....)(..)(..)/, "$1-$2-$3"), today = new Date(Date.now() + 21600000).toISOString().slice(0, 10);
  const left = Math.round((Date.parse(end) - Date.parse(today)) / 86400000), late = row.state === "Grace" || row.state === "Expired";
  if (row.fee === "0" || !Number.isFinite(left)) return block("trip free", node("span", "Free, no end date"));
  const days = n => n + (n === 1 ? " day" : " days"), over = late || left < 0;
  // As on the customer page: orange in the last three days, red on the last one.
  const look = !over && row.state === "Active" && left < 4 ? left ? "warn" : "bad" : stateColors[row.state] || "plain";
  return block("trip " + look, daysRing(over ? 100 : Math.min(100, left / 30 * 100)), block("trip-text",
    node("b", left < 0 ? days(-left) + (late ? " late" : " ago") : left ? days(left) + " left" : "Last day"), node("span", (left < 0 ? "Ended " : "Until ") + recordDate(row.end))));
}

{
  const arranged = card;
  card = function customerCard(...given) {
    const article = arranged(...given), {row} = records.find(item => item.el === article);
    const press = text => [...article.querySelectorAll(".manage button")].find(el => el.textContent === text)?.click();
    const devices = [...article.children].find(el => el.tagName === "BUTTON" && el.textContent.startsWith("Devices ·"));
    const plan = article.querySelector(".plan"), usage = article.querySelector(".usage-area"), list = devices?.nextElementSibling;
    const top = article.querySelector(".card-top"), amount = node("strong", ""), state = node("span", "");

    const parts = plan.textContent.split(" · ");
    if (parts.length === 2) {
      const gap = node("span", " · ");
      gap.className = "gap";
      plan.replaceChildren(node("span", parts[0]), gap, node("span", parts[1]));
    }
    if (usage) {
      const today = block("today", node("small", "Today’s total"), amount);
      usage.prepend(today);
      top.after(usage);
    }
    usage?.after(plan);
    const title = row.name || customerId(row.id), strip = () => liveStrip("owner", row.id, title);
    if (Number(row.devices)) top.after(strip());
    state.className = "live-state presence";
    if (devices) {
      plan.after(state, devices);
      if (list && !list.className) devices.after(list);
    }

    const edit = iconButton("edit", "Edit", () => press("Edit profile")), portal = iconButton("phone", "Portal", () => press("Portal preview"));
    const actions = [edit, portal, article.querySelector(":scope>.pay")].filter(Boolean), daily = block("daily", ...actions);
    const history = article.querySelector(".billing"), open = article.querySelector(".manage-open");
    if (open) {
      article.append(daily, history, open, article.querySelector(".manage"));
      if (actions.length === 2) daily.classList.add("two");
    }

    // Everything but the line itself goes into the sheet.
    const close = iconButton("close", "Close", () => leaveSheet()), choose = article.querySelector(":scope>.choose"), box = block("folio sheet-box");
    const heading = node("strong", title), sheet = block("sheet", box);
    heading.id = "sheet" + row.id;
    close.className = "sheet-close";
    // Who it is, what is done most and the tabs stay in sight while the rest scrolls.
    const head = block("sheet-top", block("sheet-head", block("", heading, node("small", top.querySelector("small").textContent), chip(row.state, stateColors[row.state] || "plain")), close), customerTrip(row), ...(actions.length ? [daily] : []));
    daily.addEventListener("click", () => article.showOverview?.(), true);
    box.append(head, ...[...article.children].filter(el => el !== top && el !== choose));
    sheet.hidden = true;
    sheet.setAttribute("role", "dialog");
    sheet.setAttribute("aria-modal", "true");
    sheet.setAttribute("aria-labelledby", heading.id);
    sheet.onclick = event => { if (event.target === sheet) leaveSheet(); };
    const pay = box.querySelector(".pay") ? iconButton("wallet", "Pay", () => { openSheet(row.id); box.querySelector(".pay").click(); }) : node("span", "");
    pay.className = row.state === "Grace" || row.state === "Expired" ? "quick primary" : "quick";
    if (pay.tagName === "BUTTON") pay.setAttribute("aria-label", "Pay bill of " + title);
    const show = iconButton("users", "Open", () => openSheet(row.id));
    show.className = "open";
    show.setAttribute("aria-label", "Open " + title);
    article.classList.remove("folio");
    // What the customer used today, at the free end of the line with the days.
    const line = customerTrip(row), spent = node("b", ""), today = block("spent", node("small", "Today"), spent);
    line.append(today);
    article.append(line, Number(row.devices) ? strip() : block("live-none", "No device"), pay, show, sheet);
    // Saved from its own sheet: the new record stays open.
    if (sheetOwner === row.id) queueMicrotask(() => { if (article.isConnected && sheetOwner === row.id) openSheet(row.id); });

    cardPaints.set(article, () => {
      const used = cardsUsed?.get(row.id), online = liveOnline(row.id);
      amount.textContent = spent.textContent = !cardsUsed ? "—" : usageGB(used || 0n);
      today.hidden = !Number(row.devices) && !used;
      state.textContent = !Number(row.devices) ? "No device" : !presence ? "Not checked" : online ? online + " online now" : "Offline";
      state.classList.toggle("on", online > 0);
    });
    cardPaints.get(article)();
    return article;
  };
}

function paintCards() {
  for (const {el} of records) cardPaints.get(el)?.();
}

// Today's bytes of every customer. Null when a part of it cannot be read, so
// that a missing number never looks like zero.
async function readCardsUsed() {
  return new Map([...await readAllShares(0, 0)].map(([owner, {up, down}]) => [owner, up + down]));
}

async function readCards(now) {
  if (cardsBusy || !csrf || directory.hidden) return;
  if (!now && cardsUsed && performance.now() - cardsUsedAt < 60000) return paintCards();
  const session = generation;
  cardsBusy = true;
  try {
    const [used] = await Promise.all([readCardsUsed().catch(() => null), readPresence().catch(() => null)]);
    if (session !== generation) return;
    cardsUsed = used;
    cardsUsedAt = performance.now();
    paintCards();
  } finally { cardsBusy = false; }
}

{
  const show = showView, close = closeLive, sift = filterCards;
  filterCards = () => {
    const pending = sift(), wanted = records.find(item => item.row.id === sheetWanted);
    if (sheetOwner && (sheetOf(sheetOwner)?.parentElement.hidden ?? true)) closeSheet();
    if (wanted && !wanted.el.hidden) {
      sheetWanted = "";
      openSheet(wanted.row.id);
    }
    return pending;
  };
  showView = function showCards(section) {
    closeSheet();
    sheetWanted = "";
    show(section);
    if (section === directory) readCards();
  };
  closeLive = function closeCards() {
    sheetWanted = "";
    closeSheet();
    close();
    cardsUsed = null;
    cardsUsedAt = 0;
  };
}
