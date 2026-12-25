// Packaged billing only. What the router sees now, for the Overview: devices on
// the customer network and today's data. Read when the page opens or on
// Refresh, never by the timer, so an open page still ends its session.
const todayEvery = 60000;
let todayBusy = false, todayAgain = false, todayAt = 0;
const todayOnline = overviewTile("Online now", "wifi", "good", () => openDevices("here"));
const todayNew = overviewTile("Not registered", "devices", "warn", () => openDevices("new"));
const todayUsed = iconButton("chart", "", () => openUsage()), todayUsedText = todayUsed.lastElementChild;
const todayTotal = node("b", ""), todayChart = block("usage"), todayTop = block("top-list");
const todayPanels = block("overview-columns",
  block("panel", node("h2", "Today's data"), todayTotal, todayChart,
    overviewButton("Open data usage", () => openUsage())),
  block("panel", node("h2", "Top customers today"), todayTop));

function openDevices(which) {
  showView(nearby);
  nearbyShow.value = which;
  nearbyFind.value = "";
  loadNearby();
}

function openUsage() {
  showView(totals);
  totalsPeriod.selectedIndex = totalsBack = 0;
  loadTotals();
}

{
  const tiles = overview.querySelector(".tiles");
  tiles.classList.add("more");
  tiles.setAttribute("aria-label", "Customers and devices");
  tiles.append(todayOnline.tile, todayNew.tile);
  tiles.nextElementSibling.append(" Online now and Not registered are read when this page opens and on Refresh.");
  heroLinks.append(todayUsed);
  healthPanel.after(todayPanels);
  const refresh = overviewRefresh.onclick;
  overviewRefresh.onclick = () => { refresh(); loadToday(true); };
}

function topRow({owner, up, down, name}, total) {
  const row = overviewButton("", () => showCustomer(owner)), bar = document.createElement("meter"), used = up + down;
  Object.assign(bar, {min:0, max:100, value:total ? Number(used * 1000n / total) / 10 : 0});
  bar.setAttribute("aria-hidden", "true");
  row.append(node("strong", name === null ? "Deleted customer" : name), node("b", usageGB(used)), node("small", customerId(owner)), bar);
  row.disabled = name === null;
  return row;
}

async function readToday(session) {
  const {series, summary} = await readTotals(0, 0);
  const hourly = await usageHours("0", 0, summary), shares = await readShares(0, 0, 0, 5);
  if (session !== generation) return;
  const total = BigInt(summary.total), legend = block("legend",
    node("small", "↓ Download " + usageGB(summary.down)), node("small", "↑ Upload " + usageGB(summary.up)));
  todayUsedText.textContent = usageGB(total) + " today";
  todayTotal.textContent = summary.recorded ? usageGB(total) : "Nothing counted yet";
  todayChart.replaceChildren(legend, hourly || trafficChart(series, 0, false, totalsDate));
  todayTop.replaceChildren(...shares.rows.map(row => topRow(row, total)));
  if (!shares.rows.length) todayTop.append(node("p", "No customer has used data today."));
  todayUsed.hidden = heroLinks.hidden = !summary.recorded;
  todayPanels.hidden = false;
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
  try {
    const rows = await readNearby().catch(() => null);
    if (session !== generation) return;
    loadForeign();
    const put = ({count}, fits) => {
      count.textContent = rows ? rows.filter(fits).length : "Unavailable";
      count.classList.toggle("missing", !rows);
    };
    put(todayOnline, row => row.state === 1);
    put(todayNew, row => row.owner === "0");
    // Without a usage store there is nothing to show, and nothing is invented.
    await readToday(session).catch(() => { if (session === generation) hideToday(); });
  } finally {
    if (session === generation) {
      todayBusy = false;
      todayAt = performance.now();
      if (todayAgain) loadToday(true);
    }
  }
}

function hideToday() {
  todayPanels.hidden = heroLinks.hidden = true;
}

function closeToday() {
  todayBusy = todayAgain = false;
  todayAt = 0;
  hideToday();
  todayTop.replaceChildren();
  todayChart.replaceChildren();
  todayTotal.textContent = todayUsedText.textContent = "";
  for (const {count} of [todayOnline, todayNew]) {
    count.textContent = "Checking…";
    count.classList.remove("missing");
  }
}
closeToday();
