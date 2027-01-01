// Packaged billing only. What the router sees now, for the Overview: devices on
// the customer network and counted data. Read when the page opens or on
// Refresh, never by the timer, so an open page still ends its session.
const todayEvery = 60000;
let todayReady = Promise.resolve();
let todayBusy = false, todayAgain = false, todayAt = 0, todayPeriod = 0, todayBack = 0;
const todayOnline = overviewTile("Online devices", "wifi", "good", () => openDevices("here"), true);
const todayNew = overviewTile("Unassigned", "devices", "warn", () => openDevices("new"), true);
const todayUsed = iconButton("chart", "", () => openUsage()), todayUsedText = todayUsed.lastElementChild;
const todayTotal = node("b", ""), todayChart = block("usage"), todayTop = block("top-list"), todayDate = node("span", "");
const todayTopNote = node("span", ""), todayTabs = [block("tabs"), block("tabs")];
const todayEarlier = iconButton("left", "Previous period", () => moveToday(-1));
const todayLater = iconButton("right", "Next period", () => moveToday(1));
const todayTraffic = block("panel", block("panel-head", node("h2", "Router traffic"), linkButton("Report", () => openUsage(todayPeriod, todayBack))),
    block("panel-head", todayTotal, todayTabs[1]), todayChart, block("panel-head steps", todayEarlier, todayDate, todayLater));
const todayBest = block("panel", block("panel-head", node("h2", "Top customers"), todayTopNote), todayTabs[0], todayTop);

// A small text link with an arrow, as in the headings of the cards.
function linkButton(text, action) {
  const button = overviewButton(text, action);
  button.className = "link";
  button.append(icon("right"));
  return button;
}

function openDevices(which) {
  showView(nearby);
  if (nearbyNet) pickNetwork(0);
  pickDevices(which);
  loadNearby();
}

function openUsage(period = 0, back = 0) {
  showView(totals);
  totalsPeriod.selectedIndex = period;
  totalsBack = back;
  loadTotals();
}

{
  overviewTilesBox.setAttribute("aria-label", "Customers and devices");
  overviewFacts.prepend(todayOnline.tile);
  overviewFacts.lastElementChild.before(todayNew.tile);
  overviewNote.append(" Online devices and Unassigned are read when this page opens and on Refresh.");
  todayUsed.classList.add("first");
  heroLinks.append(todayUsed);
  heroLinks.hidden = false;
  quay.before(block("overview-columns", todayBest), block("overview-columns", todayTraffic));
  // The two cards stand apart and show the same period.
  todayTabs.forEach((tabs, k) => {
    tabs.setAttribute("role", "group");
    tabs.setAttribute("aria-label", k ? "Period of the traffic" : "Period of the top customers");
    ["Day", "Week", "Month", "Year"].forEach((text, i) => tabs.append(overviewButton(text, () => {
      todayPeriod = i;
      todayBack = 0;
      showPeriod();
    })));
  });
  for (const button of [todayEarlier, todayLater]) {
    button.setAttribute("aria-label", button.textContent);
    button.lastChild.remove();
  }
  const refresh = overviewRefresh.onclick;
  overviewRefresh.onclick = () => { refresh(); loadToday(true); };
}

function moveToday(step) {
  if (todayBack + step > 0) return;
  todayBack += step;
  showPeriod();
}

// Another period reads only the usage, not the devices.
async function showPeriod() {
  markPeriod();
  const session = generation, asked = todayPeriod + "," + todayBack;
  try { await readToday(session); }
  catch { if (session === generation && asked === todayPeriod + "," + todayBack) todayDate.textContent = "Could not read this period."; }
}

function markPeriod() {
  for (const tabs of todayTabs) [...tabs.children].forEach((tab, i) => tab.setAttribute("aria-pressed", String(i === todayPeriod)));
  todayLater.disabled = !todayBack;
}

function topRow({owner, up, down, name}, most) {
  const row = overviewButton("", () => showCustomer(owner)), bar = document.createElement("meter"), used = up + down;
  Object.assign(bar, {min:0, max:100, value:most ? Number(used * 1000n / most) / 10 : 0});
  bar.setAttribute("aria-hidden", "true");
  const badge = node("i", [...(name || "?")][0].toUpperCase());
  badge.setAttribute("aria-hidden", "true");
  row.append(badge, node("strong", name === null ? "Deleted customer" : name), node("b", usageGB(used)), node("small", customerId(owner)), bar);
  row.disabled = name === null;
  return row;
}

async function readToday(session) {
  const period = todayPeriod, back = todayBack;
  const [{series, summary}, shares] = await Promise.all([readTotals(period, back), readShares(period, back, 0, 5)]);
  const hourly = period ? null : await usageHours("0", -back, summary);
  if (session !== generation || period !== todayPeriod || back !== todayBack) return;
  const total = BigInt(summary.total), legend = block("legend",
    node("small", "↓ Download " + usageGB(summary.down)), node("small", "↑ Upload " + usageGB(summary.up)));
  todayTotal.textContent = summary.recorded ? usageGB(total) : "Nothing counted yet";
  todayChart.replaceChildren(legend, hourly || trafficChart(series, period, false, totalsDate));
  const rows = shares.rows, most = rows.length ? rows[0].up + rows[0].down : 0n;
  todayTop.replaceChildren(...rows.map(row => topRow(row, most)));
  if (!rows.length) todayTop.append(node("p", period || back ? "No customer has used data in this period." :
    "No customer has used data today."));
  todayDate.textContent = totalsDate(summary);
  todayTopNote.textContent = back ? totalsDate(summary) : ["Today", "This week", "This month", "This year"][period];
  todayEarlier.disabled = !summary.first || summary.first <= 20200101;
  if (!period && !back) {
    todayUsedText.textContent = usageGB(total) + " today";
    todayUsed.hidden = !summary.recorded;
  }
  todayBest.hidden = todayTraffic.hidden = false;
}

async function loadToday(now) {
  if (todayBusy) {
    todayAgain ||= Boolean(now);
    return;
  }
  if (!csrf || (!now && todayAt && performance.now() - todayAt < todayEvery)) return;
  const session = generation;
  todayBusy = true;
  todayAgain = false;
  todayPeriod = todayBack = 0;
  markPeriod();
  try {
    const seen = readPresence(true).catch(() => null).then(rows => {
      if (session !== generation) return;
      loadForeign();
      const put = ({count}, fits) => {
        count.textContent = rows ? rows.filter(fits).length : "Unavailable";
        count.classList.toggle("missing", !rows);
      };
      put(todayOnline, row => row.state === 1);
      put(todayNew, row => row.owner === "0");
    });
    // The parts do not wait for each other. The list of tasks counts the
    // devices and the payments to check, so it waits for those two.
    todayReady = Promise.all([seen, loadClaims(session)]);
    // Without a usage store there is nothing to show, and nothing is invented.
    await Promise.all([todayReady, readToday(session).catch(() => { if (session === generation) hideToday(); }), loadAttention(session)]);
  } finally {
    if (session === generation) {
      todayBusy = false;
      todayAt = performance.now();
      if (todayAgain) loadToday(true);
    }
  }
}

function hideToday() {
  todayBest.hidden = todayTraffic.hidden = todayUsed.hidden = true;
}

function closeToday() {
  todayBusy = todayAgain = false;
  todayAt = todayPeriod = todayBack = 0;
  markPeriod();
  hideToday();
  todayTop.replaceChildren();
  todayChart.replaceChildren();
  todayTotal.textContent = todayUsedText.textContent = todayDate.textContent = todayTopNote.textContent = "";
  for (const {count} of [todayOnline, todayNew]) {
    count.textContent = "Checking…";
    count.classList.remove("missing");
  }
}
closeToday();
