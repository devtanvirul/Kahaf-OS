// Packaged billing only, last in the bundle. The order of the pages: what needs
// the owner first, then daily work, then settings. It moves parts that the
// earlier files made. The brief behind it: docs/ORDER.md.

// Opens a page and brings one part of it into sight, also when that part is
// still being read.
function goTo(name, pick) {
  views.find(view => view.name === name).tabs[0].click();
  if (pick) seekPart(pick);
}
function seekPart(pick) {
  const session = generation, end = performance.now() + 6000, page = views.find(view => !view.section.hidden)?.section;
  const look = () => {
    if (session !== generation || page?.hidden) return;
    const part = pick();
    if (!part || part.closest("[hidden]")) { if (performance.now() < end) setTimeout(look, 120); return; }
    part.scrollIntoView({block:"start"});
    part.tabIndex = -1;
    part.focus({preventScroll:true});
    part.classList.add("sought");
    setTimeout(() => part.classList.remove("sought"), 1800);
  };
  look();
}
const clockNow = () => new Date().toLocaleTimeString("en-GB", {timeZone:"Asia/Dhaka"});

// ---- Back to where the customer was opened ----

let sheetBack = null;
{
  const open = showCustomer, show = showView, leave = leaveSheet, close = closeLive;
  showCustomer = owner => {
    const page = views.find(view => !view.section.hidden)?.section, back = {owner, page, top:scrollY, find:find.value, state:accountState.value, focus:document.activeElement};
    open(owner);
    // From one open customer to the next: the first page is still the one to return to.
    sheetBack = back;
  };
  showView = section => {
    sheetBack = null;
    show(section);
  };
  leaveSheet = () => {
    const back = sheetBack?.owner === sheetOwner ? sheetBack : null;
    leave();
    sheetBack = null;
    if (!back?.page || sheetOwner) return;
    find.value = back.find;
    accountState.value = back.state;
    changeFilters();
    if (back.page !== directory) {
      const changed = !todayAt || !dues;
      show(back.page);
      if (changed && back.page === overview) loadToday(true);
      if (changed && back.page.id === "billing") duesAgain();
    }
    scrollTo(0, back.top);
    if (back.focus?.isConnected) back.focus.focus({preventScroll:true});
  };
  closeLive = () => { close(); sheetBack = null; };
}

// ---- Long pages: named parts, and a row of links to them ----

// parts are [title, a line about it, the nodes in it]. A part without anything
// to show, and its link, stay away until it has something.
function pageParts(section, parts) {
  const nav = document.createElement("nav"), all = parts.map(([title, about, nodes]) => {
    const part = document.createElement("section"), heading = node("h2", title), body = block("part-body", ...nodes);
    const link = overviewButton(title, () => { part.scrollIntoView({block:"start"}); heading.focus({preventScroll:true}); });
    link.setAttribute("aria-label", "Go to " + title);
    heading.id = section.id + "-" + title.toLowerCase().replace(/[^a-z]+/g, "-");
    heading.tabIndex = -1;
    part.className = "part";
    part.setAttribute("aria-labelledby", heading.id);
    part.append(heading, ...(about ? [node("p", about)] : []), body);
    if (about) heading.nextSibling.className = "part-about";
    nav.append(link);
    return {part, body, link};
  });
  nav.className = "parts";
  nav.setAttribute("aria-label", "Parts of this page");
  section.querySelector(".page-head").after(nav);
  section.append(...all.map(({part}) => part));
  const shown = el => !el.hidden && (el.childElementCount || el.textContent.trim() || /^(INPUT|SELECT|BUTTON)$/.test(el.tagName));
  const look = () => {
    for (const {part, body, link} of all) {
      const empty = ![...body.children].some(shown);
      // Written only when it changes, or the observer would call itself.
      if (part.hidden !== empty) part.hidden = link.hidden = empty;
    }
  };
  new MutationObserver(look).observe(section, {childList:true, subtree:true, attributes:true, attributeFilter:["hidden"]});
  look();
  return all.map(({part}) => part);
}
// A card with a title, what the step does, and its buttons.
const taskCard = (title, about, ...buttons) => block("panel task-card", node("h3", title), node("p", about), block("actions", ...buttons));

// ---- Overview: the state of the router in one row ----

const healthStrip = block("health-strip"), healthItems = new Map(), healthAge = node("p", "");
const accessMode = {scope:null, traffic:null};
{
  const item = (key, label, look, action) => {
    const button = overviewButton("", action), state = node("b", "Checking…"), mark = node("i", "");
    mark.append(icon(look));
    button.append(mark, block("", node("span", label), state), icon("right"));
    healthItems.set(key, {button, state});
    healthStrip.append(button);
  };
  healthStrip.setAttribute("role", "group");
  healthStrip.setAttribute("aria-label", "Health of the router");
  const health = () => healthPanel;
  item("wan", "Internet line", "globe", () => goTo("Network", () => byId("uplink")));
  item("scope", "Access by plan", "lock", () => goTo("System"));
  item("traffic", "Data counting", "chart", () => goTo("System"));
  item("storage", "Storage", "drive", () => goTo("Database"));
  item("memory", "Memory", "ram", () => seekPart(health));
  item("clock", "Clock", "clock", () => seekPart(() => overviewText.get("synced").closest(".panel")));
  healthAge.className = "hint health-age";
  overviewWarning.after(healthStrip, healthAge);
}
function setHealth(key, look, text) {
  const {button, state} = healthItems.get(key);
  button.className = look;
  state.textContent = text;
}
let healthRead = "", scopeRead = "";
function ageHealth(stale) {
  healthStrip.classList.toggle("stale", stale);
  healthAge.classList.toggle("overview-warning", stale);
  healthAge.textContent = !healthRead ? "" : (stale ? "Not current. The last reading was at " + healthRead + ". Press Refresh." : "Line, storage, memory and clock read at " + healthRead + ", again every 30 seconds.") +
    (scopeRead ? " Access and counting read at " + scopeRead + "." : "");
}
{
  const render = renderOverview, refresh = refreshOverview, access = describeAccess, traffic = describeTraffic, readScope = readAccess, readCount = readTraffic, close = closeOverview;
  renderOverview = status => {
    render(status);
    const {router, links} = status, wan = links.find(link => link.role === "wan")?.state;
    setHealth("wan", {up:"good", down:"bad", missing:"bad", unset:"warn"}[wan] || "plain", {up:"Link up", down:"Link down", missing:"Not found", unset:"No line found"}[wan] || "Unknown");
    for (const [key, total, free] of [["storage", router.storage, router.storageFree], ["memory", router.memory, router.memoryFree]]) {
      const used = total === null || free === null || !Number(total) ? null : Math.round(100 * (1 - Number(free) / Number(total)));
      setHealth(key, used === null ? "plain" : used >= 85 ? "bad" : used >= 70 ? "warn" : "good", used === null ? "Unavailable" : used + "% used" + (used >= 85 ? ", high" : used >= 70 ? ", busy" : ""));
    }
    setHealth("clock", router.synced === null ? "plain" : router.synced === "1" ? "good" : "warn", router.synced === null ? "Unknown" : router.synced === "1" ? "Synchronized" : "Not synchronized");
    healthRead = clockNow();
    ageHealth(false);
  };
  refreshOverview = async manual => {
    const before = healthRead, session = generation;
    await refresh(manual);
    if (session === generation && csrf && overviewStatus.textContent.startsWith("Could not")) {
      if (!before) for (const key of ["wan", "storage", "memory", "clock"]) setHealth(key, "plain", "Unavailable");
      ageHealth(Boolean(before));
    }
  };
  describeAccess = (mode, ...rest) => {
    accessMode.scope = mode;
    return access(mode, ...rest);
  };
  describeTraffic = (mode, ...rest) => {
    accessMode.traffic = mode;
    return traffic(mode, ...rest);
  };
  const paint = (key, looks, texts) => {
    const mode = accessMode[key];
    setHealth(key, mode === null ? "plain" : looks[mode], mode === null ? "Unavailable" : texts[mode]);
    scopeRead = clockNow();
    ageHealth(healthStrip.classList.contains("stale"));
  };
  readAccess = async () => {
    const session = generation;
    accessMode.scope = null;
    await readScope();
    if (session === generation && csrf) paint("scope", ["warn", "good", "warn", "bad", "bad", "bad", "bad"], ["Switched off", "Enforced", "Enforced, clock unsure", "Not reliable", "Not up to date", "Not correct", "No answer"]);
  };
  readTraffic = async () => {
    const session = generation;
    accessMode.traffic = null;
    await readCount();
    if (session === generation && csrf) paint("traffic", ["warn", "good", "warn", "bad", "bad", "bad", "good"], ["Switched off", "Counting", "Waits for the clock", "Stopped", "Stopped", "Stopped", "On, no devices"]);
  };
  const again = overviewRefresh.onclick;
  overviewRefresh.onclick = () => { again(); readAccess(); readTraffic(); };
  closeOverview = () => {
    close();
    healthRead = scopeRead = "";
    healthStrip.classList.remove("stale");
    healthAge.textContent = "";
    for (const key of healthItems.keys()) setHealth(key, "plain", "Checking…");
  };

  // Tasks and the month on the left, the customers to call on the right, then the counts.
  const [business, columns] = deskPanel.children, [tasks, recent] = columns.children, speeds = liveBoard.parentElement;
  columns.replaceChildren(block("stack", tasks, business), attention);
  speeds.append(liveBoard, recent);
  deskPanel.replaceChildren(columns);
  overviewTilesBox.before(claims, deskPanel, node("h2", "Customers and devices"));
  overviewTilesBox.previousElementSibling.className = "tiles-title";
  overviewNote.textContent = "Counted for today in Dhaka. Grace: the bill is due and the internet still works. Expired: the internet is off. Needs attention: both together. " +
    "Registered: saved devices, online or not. Unassigned: devices on the network without a customer. Online and Unassigned are read when this page opens and on Refresh.";
}

// ---- Customers: everything about the list in one place above it ----
{
  const sort = node("label", "Sort by"), filters = byId("filters"), results = byId("results"), notices = directory.querySelector(".notices");
  for (const option of cardOrder.options) option.textContent = option.textContent.replace(/^Sort: (.)/, (_, first) => first.toUpperCase());
  sort.append(cardOrder);
  filters.append(sort);
  const bar = block("list-bar");
  filters.before(bar);
  bar.append(filters, results);
  // How access and counting work now stands on the Overview. The details stay here, below the list.
  directory.append(notices);
}

// ---- Billing: collect first, then reports, then settings and rare steps ----
{
  const billing = byId("billing"), tool = text => [...billingTools.children].find(button => button.textContent === text);
  const desk = [...billing.children].find(el => el.getAttribute("aria-label") === "Collection list"), actions = billing.querySelector(".page-head>.actions");
  const list = tool("Collection list"), report = tool("Business report"), expense = tool("Record expense"), rules = tool("Billing settings"), undo = tool("Undo last plan batch");
  // Collect bill stands first in the row, the list of dues right beside it.
  actions.prepend(actions.querySelector(".primary"), list);
  billingTools.remove();
  const pick = overviewButton("Select receipts", () => {
    if (!receipts.hasChildNodes()) showReceipts.onclick();
    receipts.classList.add("picking");
    receipts.scrollIntoView({block:"start"});
  });
  const older = overviewButton("Delete by date", () => recordDialog("Delete receipts by date", {done:() => { if (receipts.hasChildNodes()) { closeCollection(); showReceipts.onclick(); } }, build:field => recordRange(field, "until")}));
  older.setAttribute("aria-label", "Delete receipts by date");
  pageParts(billing, [
    ["Summary", "", [businessPanel]],
    ["Collection list", "Who has to pay, who promised, and who paid ahead.", [desk, laterPanel]],
    ["Payment history", "Every recorded payment, the newest first. To correct or reverse one, open the customer and press Pay.", [receipts]],
    ["Reports and expenses", "Money in and out between two dates that you choose.", [block("task-cards",
      taskCard("Business report", "Collected, expected and outstanding money, by day, method and customer. It can be printed or saved as a CSV file.", report),
      taskCard("Expense", "Money that you spent. It lowers “After expenses” in the report and changes no customer.", expense))]],
    ["Settings and rare steps", "These change rules or remove records. Each one shows what it will do before anything is saved.", [block("task-cards",
      taskCard("Billing rules", "Extra charge for overdue days, bill day and grace for every customer without rules of their own. Past receipts stay as they are.", rules),
      taskCard("Undo the last plan change", "Takes back the last change that was made to several customers at once, as a new entry. Payments stay.", undo),
      taskCard("Delete receipts", "Removes the details of old payments. Balances and paid-through dates stay. A backup is saved first.", pick, older),
      taskCard("Customer pages and backups", "Name, phone and texts of the billing portal, and the copies of all billing records.", portalButton, backupButton), sessionsPanel)]]]);
  const close = closeCollection;
  closeCollection = () => { close(); receipts.classList.remove("picking"); };
}

// ---- System: what was changed and is not saved yet ----

// fields are [name, element]. host says "settled" when the router's own values
// are in the fields, so this compares with what is really saved. Over a slow link
// the answer to a mere reading can come while the owner types: those edits stay.
function draftBar(host, save, fields) {
  const bar = block("draft-bar"), text = node("p", ""), undo = overviewButton("Undo edits", () => fill(base));
  const fill = values => {
    fields.forEach(([, el], i) => { el[el.type === "checkbox" ? "checked" : "value"] = values[i]; });
    for (const [, el] of fields) for (const type of ["input", "change"]) el.dispatchEvent(new Event(type, {bubbles:true}));
  };
  const value = el => el.type === "checkbox" ? el.checked : el.value;
  const name = (el, one) => el.type === "checkbox" ? one ? "on" : "off" : el.options ? [...el.options].find(option => option.value === one)?.text ?? one : one || "empty";
  let base = [], typed = [], session = 0;
  const look = () => {
    typed = fields.map(([, el]) => value(el));
    session = generation;
    const changed = fields.flatMap(([title, el], i) => base.length && value(el) !== base[i] && !el.closest("label")?.hidden ? [title + ": " + (/password/i.test(title) ? "changed" : name(el, base[i]) + " to " + name(el, value(el)))] : []);
    bar.hidden = !changed.length;
    text.textContent = "Not saved yet. " + changed.join(" · ");
  };
  bar.append(text, undo);
  bar.hidden = true;
  save.before(bar);
  host.addEventListener("settled", ({detail}) => {
    const edits = detail && !bar.hidden && session === generation ? typed.map((one, i) => one === base[i] ? null : one) : [];
    base = fields.map(([, el]) => value(el));
    if (edits.some(one => one !== null)) fill(base.map((one, i) => edits[i] ?? one));
    look();
  });
  host.addEventListener("input", look);
  host.addEventListener("change", look);
}
draftBar(monitorBlock, monitorSave.parentElement, [...monitorFlags.map(({label, box}) => [label.querySelector("span").firstChild.data, box]), ["Read every", monitorEvery], ["Read every, seconds", monitorOwnEvery],
  ["Graph history", monitorKeep], ["Graph history, seconds", monitorOwnKeep]]);
draftBar(restartBlock, restartForm, [["Schedule", restartMode], ["Day", restartDay], ["Dhaka time", restartTime]]);
draftBar(keepBlock, keepSave, [["Keep", keepChoice]]);
draftBar(lineBlock, lineSave, [["Download", lineDown.input], ["Upload", lineUp.input]]);
// The forms of the Network page open as a dialog, with the present values in them.
new MutationObserver(() => {
  const form = byId("wifiEditor")?.querySelector("form");
  if (!form || form.querySelector(".draft-bar")) return;
  const fields = [...form.querySelectorAll("label")].flatMap(label => { const el = label.querySelector("input,select"); return el ? [[[...label.childNodes].find(one => one.nodeType === Node.TEXT_NODE)?.data.trim() || "Value", el]] : []; });
  draftBar(form, [...form.querySelectorAll("button")].find(button => button.textContent === "Apply"), fields);
  form.dispatchEvent(new Event("settled"));
}).observe(document.body, {childList:true});

// ---- Long pages of the router in named parts ----
{
  const restart = taskCard("Restart now", "Everybody loses internet for a few minutes, also you. Saved records and settings stay.", restartNow);
  // The answer to a restart appears beside its button, the one to a plan beside the plan.
  const ask = askRestart;
  askRestart = (action, ...rest) => {
    if (action === 13) restart.append(restartStatus);
    else restartForm.after(restartStatus);
    return ask(action, ...rest);
  };
  restart.id = "restartCard";
  const same = () => { if (restart.hidden !== restartBlock.hidden) restart.hidden = restartBlock.hidden; };
  new MutationObserver(same).observe(restartBlock, {attributes:true, attributeFilter:["hidden"]});
  same();
  restartBlock.querySelector("h2").textContent = "Planned restart";
  pageParts(system, [
    ["Services", "What this router does for your customers. Each switch shows what would happen before it changes.", [systemStatus, systemList]],
    ["Live speeds", "", [monitorBlock]],
    ["Internet line", "", [lineBlock]],
    ["History and restart plan", "", [keepBlock, restartBlock]],
    ["Telegram", "", [botBlock]],
    ["Restart and mode", "These stop the internet or the rules for everybody. Each one asks again first.", [consoleBlock, restart]]]);

  const alarm = foreignNote(), load = loadNetwork;
  const whole = " The router goes back by itself if you do not confirm the change.";
  for (const el of wifi.querySelectorAll(":scope > h2, :scope > div:not([class]) > h2:first-child")) el.remove();
  pageParts(wifi, [
    ["Customer Wi-Fi", "Customers must sign in to the Wi-Fi again after a change of name or password.", [wifiStatus, wifiList]],
    ["Personal Wi-Fi", "", [homeBlock]],
    ["Guest Wi-Fi", "", [guestBlock]],
    ["Internet connection", "A wrong value cuts off everybody." + whole, [uplinkBlock]],
    ["Address assignment (DHCP)", "The addresses that customer devices get. Only one router may give them out.", [alarm, dhcpStatus, dhcpList]],
    ["Radios", "Channel and power. Every Wi-Fi on the radio stops for a moment." + whole, [radioBlock]],
    ["Customer routers from outside", "", [reachBlock]]]);
  wifi.querySelector(".parts").after(wifiPending);
  loadNetwork = () => { loadForeign(); return load(); };
  pageParts(database, databaseParts);
}
