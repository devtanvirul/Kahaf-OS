// Packaged billing only. Three pages of the Ridge design: the portal as
// customers see it, a test of the router, and the way to a newer firmware.

// ---- Portal preview ----

const portalView = document.createElement("section"), portalStage = block("portal-stage"), portalFacts = document.createElement("dl"), portalStatus = node("p", "");
const portalTabs = block("tabs"), portalKinds = ["Actual", "Grace", "Expired", "Active", "Blocked", "New device"], portalChoice = overviewButton("Choose customer", () => choosePortal());
const portalPay = iconButton("wallet", "Record payment", () => withCustomer(portalRow.id, payCustomer));
const portalEdit = iconButton("edit", "Edit customer", () => editCustomer(portalRow.id));
let portalRow = null, portalKind = 0, portalSerial = 0;
{
  portalView.id = "portal";
  portalView.hidden = true;
  portalStatus.setAttribute("role", "status");
  portalTabs.setAttribute("role", "group");
  portalTabs.setAttribute("aria-label", "Page to show");
  portalChoice.className = "chooser";
  portalPay.classList.add("primary");
  portalKinds.forEach((text, i) => portalTabs.append(overviewButton(text, () => { portalKind = i; showPortal(); })));
  const full = iconButton("phone", "Full view", () => fullPortal()), text = iconButton("edit", "Edit text & phone", () => openWords({Grace:"Bill due", Expired:"Expired", Active:"Internet on", Blocked:"Blocked", "New device":"New device"}[portalKind ? portalKinds[portalKind] : portalRow?.state] || "Name & phone"));
  full.className = text.className = "link";
  portalView.append(pageHead(portalView, "Portal preview", node("p", "What customers see on their phone. The page itself is in Bengali.")),
    block("portal-columns", block("panel", node("h2", "Preview a customer"), portalChoice, portalTabs, block("panel-head", full, text), portalStatus, portalFacts,
      block("actions", portalPay, portalEdit)), portalStage));
  byId("directory").before(portalView);
  addView("Portal preview", portalView, () => openPortal(), "phone", "Insights");
}

async function openPortal() {
  if (!csrf) return;
  if (portalRow) {
    // The account can have changed since the page was open.
    const id = portalRow.id, row = await post("customers", {after:(BigInt(id) - 1n).toString()}).catch(() => null);
    if (row?.id === id) portalRow = row;
  } else portalRow = await post("customers", {after:"0"}).catch(() => null);
  showPortal();
}

function choosePortal() {
  pickCustomer("Preview a customer", {chosen:row => { portalRow = row; portalKind = 0; showPortal(); }});
}

async function showPortal() {
  const attempt = ++portalSerial, session = generation, live = () => attempt === portalSerial && session === generation;
  [...portalTabs.children].forEach((tab, i) => tab.setAttribute("aria-pressed", String(i === portalKind)));
  portalChoice.replaceChildren(node("span", portalRow ? (portalRow.name || "Unnamed customer") + " · " + portalRow.state : "Choose customer"), icon("right"));
  portalPay.hidden = portalEdit.hidden = !portalRow;
  portalPay.hidden ||= portalRow?.fee === "0";
  const fact = (name, value) => { const line = document.createElement("div"); line.append(node("dt", name), node("dd", "")); line.lastChild.append(value); return line; };
  portalFacts.replaceChildren(...(portalRow ? [fact("Account", chip(portalRow.state, stateColors[portalRow.state] || "plain")),
    fact("Paid through", portalRow.fee === "0" ? "Free" : recordDate(portalRow.end)), fact("Devices", portalRow.devices)] : []));
  portalStatus.textContent = "Reading…";
  // Never the page of another customer or state while the new one is read.
  portalStage.setAttribute("aria-busy", "true");
  portalStage.replaceChildren(node("p", "Reading the page…"));
  try {
    let page, text;
    if (portalKind) {
      const {values} = await readPortal(editing), words = wordOf(await readWords());
      page = sampleCopy(await readSample(portalPages[portalKinds[portalKind]], true), values, words);
      text = "A sample with invented details. Nothing is saved, and no access changes.";
    } else if (portalRow) {
      const {kind, html} = await readPreview(portalRow.id);
      page = html ? portalCopy(portalMain(html)) : null;
      text = previewKinds[kind] || "The page of today, with the saved portal text.";
    } else text = "No customers yet. The samples show the pages.";
    if (!live()) return;
    portalStage.replaceChildren(page || node("p", portalRow ? "This customer sees no page now." : "Choose a customer, or one of the samples."));
    portalStage.classList.toggle("empty", !page);
    portalStage.scrollTop = 0;
    portalStatus.textContent = text;
  } catch {
    if (!live()) return;
    portalStage.classList.add("empty");
    portalStage.replaceChildren(node("p", "Nothing to show."), overviewButton("Try again", () => showPortal()));
    portalStatus.textContent = "The portal page could not be read. Try again.";
  } finally { if (live()) portalStage.removeAttribute("aria-busy"); }
}

function fullPortal() {
  if (!portalStage.querySelector(".portal-page") || document.querySelector("dialog")) return;
  const top = scrollY, inner = portalStage.scrollTop;
  const box = document.createElement("dialog");
  box.className = "portal-full";
  box.id = "portalFull";
  box.setAttribute("aria-label", "Portal, full view");
  box.append(portalStage.firstChild.cloneNode(true), overviewButton("Close", () => box.close()));
  // The full view starts at the top, and the page behind it stays where it was.
  box.onclose = () => { box.remove(); scrollTo(0, top); portalStage.scrollTop = inner; };
  document.body.append(box);
  box.showModal();
  box.scrollTop = 0;
}

// ---- Router test ----

const testView = document.createElement("section"), testList = document.createElement("dl"), testStatus = node("p", "");
// The result of the last test stands above its steps, with its time.
const testMark = node("b", "?"), testAge = node("small", "");
function showResult(look, text) {
  testMark.className = look;
  testMark.textContent = {good:"✓", bad:"✕"}[look] || "?";
  testStatus.textContent = text;
}
const testRun = iconButton("pulse", "Run test", () => runTest()), testDevices = document.createElement("select");
const testDevice = overviewButton("Check this device", () => { if (testDevices.value) openCheck(testDevices.value, testDevices.selectedOptions[0].text); });
let testBusy = false;
{
  testView.id = "test";
  testView.hidden = true;
  testRun.classList.add("primary");
  testStatus.setAttribute("role", "status");
  testList.className = "check-steps";
  testDevices.setAttribute("aria-label", "Device");
  testView.append(pageHead(testView, "Router test", node("p", "Reads the present state. It changes nothing on the router."), testRun),
    block("panel test-result", testMark, block("", testStatus, testAge)),
    block("overview-columns", block("panel", node("h2", "Router and services"), testList),
      block("panel", node("h2", "One device"), node("p", "Follows a device from the internet to its account and names the first thing that stands in the way."),
        block("test-device", testDevices, testDevice))));
  byId("directory").before(testView);
  addView("Router test", testView, () => runTest(), "pulse", "Insights");
}

async function runTest() {
  if (testBusy || !csrf) return;
  const session = generation, quiet = promise => promise.catch(error => { if (!csrf) throw error; return null; });
  testBusy = testRun.disabled = true;
  showResult("unsure", "Checking…");
  try {
    const status = await quiet(post("status", {}));
    const probe = await quiet(post("check", {frame:"01"}).then(({frame}) => ({route:frame[1] === "1", dns:Number(frame[3]), took:parseInt(frame.slice(4), 16)})));
    const access = await quiet(post("access-status", {frame:"01"}).then(({frame}) => Number(frame[1])));
    const usage = await quiet(post("usage-status", {frame:"01"}).then(({frame}) => parseInt(frame.slice(0, 2), 16)));
    const foreign = await quiet(readForeign()), rows = await quiet(readPresence(true));
    if (session !== generation) return;
    const link = role => status?.links.find(one => one.role === role)?.state;
    const step = (name, state, text) => ({name, state, text}), states = {up:"The link is up.", down:"The link is down.", missing:"Not found on this router.", unset:"Not configured."};
    const wired = (name, role) => step(name, link(role) === "up" ? "good" : link(role) === "down" || link(role) === "missing" ? "bad" : "unsure", link(role) === "unset" && role === "wan" ? "No internet line found." : states[link(role)] || "Could not be read.");
    const used = status?.router.storage && status.router.storageFree !== null ? 100 * (1 - Number(status.router.storageFree) / Number(status.router.storage)) : null;
    const steps = [...checkSteps({probe, rows:[], row:null, account:null, access:null}).slice(0, 1), wired("Internet cable (WAN)", "wan"), wired("Customer network", "customer"),
      step("Clock", status?.router.synced === "1" ? "good" : "unsure", status?.router.synced === "1" ? "Synchronized." : "Not confirmed. Check the date before billing."),
      step("Access by plan", access === 1 ? "good" : access === 0 || access === null ? "unsure" : "bad", access === null ? "Could not be read." : describeAccess(access, 1, 0, 0, 0)[0]),
      step("Data usage", usage === 1 || usage === 6 ? "good" : usage === 0 || usage === null ? "unsure" : "bad", usage === null ? "Could not be read." : describeTraffic(usage, true, rows?.length || 0, 0, 0, 0)[0]),
      step("Other routers", foreign === null ? "unsure" : foreign.rows.length ? "bad" : "good", foreign === null ? "Could not be read." : foreign.rows.length ? "Another router disturbs the customer network." : "None gives out addresses on the customer network."),
      step("Storage", used === null ? "unsure" : used >= 85 ? "bad" : "good", used === null ? "Could not be read." : Math.round(used) + "% used.")];
    // Each point that is not in order leads to the page where it can be solved.
    const network = id => () => goTo("Network", () => byId(id)), services = () => goTo("System", () => systemStatus);
    const places = {Internet:["Internet connection", network("uplink")], "Internet cable (WAN)":["Internet connection", network("uplink")], "Customer network":["Customer Wi-Fi", network("wifiList")],
      "Access by plan":["Services", services], "Data usage":["Services", services], "Other routers":["Show the other router", network("dhcpStatus")], Storage:["Free some space", () => goTo("Database")]};
    for (const one of steps) if (one.state !== "good") one.fix = places[one.name];
    const order = ["bad", "unsure", "good"];
    testList.replaceChildren(...[...steps].sort((a, b) => order.indexOf(a.state) - order.indexOf(b.state)).map(checkLine));
    const bad = steps.filter(one => one.state === "bad").length;
    testAge.textContent = "Tested at " + clockNow() + ". It is not repeated by itself.";
    showResult(bad ? "bad" : steps.some(one => one.state === "unsure") ? "unsure" : "good", bad ? bad + (bad === 1 ? " point needs" : " points need") + " your attention." : steps.some(one => one.state === "unsure") ? "No clear fault. Some points are off or not certain." : "Everything checked is in order.");
    testDevices.replaceChildren(...(rows || []).slice(0, 300).map(row => new Option((liveNames.get(row.owner) || row.name || "Unassigned device") + " · " + row.mac, row.mac)));
    testDevice.disabled = !testDevices.options.length;
  } catch { if (session === generation) showResult("unsure", "The test could not be completed. The points below are from the test before."); }
  finally { if (session === generation) testBusy = testRun.disabled = false; }
}

// ---- Firmware update ----

const updateView = document.createElement("section"), updateFacts = document.createElement("dl"), updateFile = document.createElement("input"), updateSum = document.createElement("input"), updateResult = document.createElement("dl"), updateStatus = node("p", "");
const flashBox = block("flash");
let updateGood = null;
{
  updateView.id = "update";
  updateView.hidden = true;
  updateStatus.setAttribute("role", "status");
  updateResult.className = "check-steps";
  Object.assign(updateFile, {type:"file", accept:".bin"});
  Object.assign(updateSum, {type:"text", autocomplete:"off", spellcheck:false, maxLength:200, placeholder:"64 characters from the download page"});
  const fileLabel = node("label", "Firmware file"), sumLabel = node("label", "Published SHA-256"), steps = document.createElement("ol"), luci = document.createElement("a");
  fileLabel.append(updateFile);
  sumLabel.append(updateSum);
  updateFile.onchange = updateSum.onchange = () => checkUpdate();
  luci.href = "http://" + location.hostname + "/cgi-bin/luci/admin/system/flash";
  luci.target = "_blank";
  luci.rel = "noopener noreferrer";
  luci.className = "button";
  luci.textContent = "Use LuCI instead";
  steps.append(...["Create a backup here and download it. Keep it off the router.", "Download the new .bin from the Releases page of Kahaf OS on GitHub.",
    "Choose the file here. Go on only when every point is in order.", "Type the panel password. The router tests the file before it writes anything. Settings, customers and payments stay.",
    "Leave the power on. The router restarts by itself after a few minutes. Then sign in here and compare the number of customers."].map(text => node("li", text)));
  const before = document.createElement("dl"), releases = luci.cloneNode();
  releases.href = "https://github.com/devtanvirul/kahaf-os/releases";
  releases.textContent = "Releases page";
  for (const [name, text] of [["Changes", "OpenWrt and this panel. An older version than the one above is not meant for this."], ["Stays", "Customers, payments, usage history, portal, Wi-Fi and network settings, and the password."],
    ["Fits", "Only the Cudy WR3000S v1, with the file for its normal bootloader."], ["Meanwhile", "Nobody has internet for a few minutes. Choose a quiet hour, and keep the power on."]]) before.append(block("", node("dt", name), node("dd", text)));
  before.className = "before";
  const backup = iconButton("db", "Backup", () => backupButton.click());
  backup.classList.add("primary");
  updateView.append(pageHead(updateView, "Firmware update", node("p", "The router never updates by itself. You choose the file, the router tests it, and you confirm.")),
    block("overview-columns", block("panel", node("h2", "Installed now"), updateFacts, node("h2", "Before you start"), before, node("h2", "Update in five steps"), steps, block("actions", backup, releases, luci)),
      block("panel", node("h2", "Check a firmware file"), node("p", "It is checked in this browser first. Nothing is written before you confirm."), fileLabel, sumLabel, updateStatus, updateResult, flashBox)));
  byId("directory").before(updateView);
  addView("Firmware update", updateView, () => loadUpdate(), "update", "Router");
}

async function loadUpdate() {
  const session = generation, status = await post("status", {}).catch(() => null), saved = await newestBackup().catch(() => null);
  if (session !== generation) return;
  updateFacts.replaceChildren(...[["Kahaf OS", kahafVersion], ["System", status?.router.release || "Unavailable"], ["Model", status?.router.model || "Unavailable"],
    ["Newest backup", saved === null ? "Could not be read" : saved || "None yet. Make one first"], ["Last download", backupSaved.read() ? backupTime(backupSaved.read()) + ", with this browser" : "None with this browser"]].map(([name, value]) => {
    const line = document.createElement("div");
    line.append(node("dt", name), node("dd", value));
    return line;
  }));
}

// What the end of a sysupgrade file says about itself, and its checksum.
async function checkUpdate() {
  const file = updateFile.files[0], line = (name, state, text) => checkLine({name, state, text});
  updateResult.replaceChildren();
  updateStatus.textContent = "";
  updateGood = null;
  showFlash();
  if (!file) return;
  if (file.size > 64 * 1048576) { updateStatus.textContent = "This file is too large for a firmware file."; return; }
  updateStatus.textContent = "Reading the file…";
  try {
    const bytes = await file.arrayBuffer(), end = new TextDecoder("latin1").decode(bytes.slice(-65536));
    if (updateFile.files[0] !== file) return;
    const sum = Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)), b => b.toString(16).padStart(2, "0")).join("");
    const typed = updateSum.value.toLowerCase().match(/[0-9a-f]{64}/)?.[0], fits = /"supported_devices"\s*:\s*\[[^\]]*"cudy,wr3000s-v1"/.test(end);
    const other = /ubootmod/i.test(file.name) || /"supported_devices"\s*:\s*\[[^\]]*ubootmod/.test(end), ours = /^kahaf-os-(\d+\.\d+\.\d+)-r\d+-cudy_wr3000s-v1-sysupgrade.*\.bin$/i.exec(file.name);
    updateResult.append(line("Router model", fits && !other ? "good" : "bad", other ? "This file is for a changed bootloader. Do not use it." : fits ? "Made for the Cudy WR3000S v1." : "This file does not say that it fits the Cudy WR3000S v1. Do not use it."),
      line("Kahaf OS", ours ? "good" : "bad", ours ? "The name says Kahaf OS " + ours[1] + "." : "The name is not that of a Kahaf OS release. Another file would remove this panel."),
      line("Checksum", !typed ? "unsure" : typed === sum ? "good" : "bad", !typed ? "Paste the published SHA-256 above to compare." : typed === sum ? "The same as the published one." : "Different from the published one. Download the file again."),
      line("SHA-256 of this file", "unsure", sum));
    updateResult.lastChild.className = "plain-line";
    updateResult.lastChild.firstChild.remove();
    updateStatus.textContent = file.name + " · " + overviewSize(file.size);
    if (fits && !other && ours && (!typed || typed === sum)) updateGood = {file, sum, version:ours[1]};
    showFlash();
  } catch { updateStatus.textContent = "This file could not be read."; }
}

{
  const close = closeLive;
  closeLive = () => {
    close();
    portalSerial++;
    portalRow = null;
    portalKind = 0;
    portalStage.replaceChildren();
    portalFacts.replaceChildren();
    byId("portalFull")?.close();
    testBusy = testRun.disabled = false;
    testList.replaceChildren();
    testDevices.replaceChildren();
    updateFile.value = updateSum.value = "";
    updateGood = null;
    closeFlash();
    updateResult.replaceChildren();
    updateFacts.replaceChildren();
    testAge.textContent = testStatus.textContent = updateStatus.textContent = portalStatus.textContent = "";
  };
  // The links of the landscape on the Overview.
  heroLinks.append(iconButton("pulse", "Router test", () => views.find(view => view.section === testView).tabs[0].click()),
    iconButton("phone", "Portal", () => views.find(view => view.section === portalView).tabs[0].click()));
}
