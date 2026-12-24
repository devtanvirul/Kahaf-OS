// Packaged billing only. Part of the Network page: the sign-in pages of
// customer routers through the owner's own ZeroTier network. At home they open
// without this, see the links on the Devices page.
const reachBlock = document.createElement("div"), reachStatus = node("p", ""), reachState = node("p", "");
const reachRoute = document.createElement("div"), reachButton = overviewButton("", () => setReach());
let reachNow = null, reachBusy = false;

{
  reachBlock.id = "reach";
  reachBlock.hidden = true;
  reachStatus.setAttribute("role", "status");
  reachBlock.append(node("h2", "Customer routers from outside"),
    node("p", "Opens the sign-in pages of customer routers through your ZeroTier network, also while you are away. " +
      "The Devices page has a link for each router. At home, on your own network, this can stay off."),
    reachState, reachButton, reachStatus, reachRoute,
    node("p", "While this is on, every device that you approved at ZeroTier can reach these sign-in pages, so give each router a password of its own. " +
      "Only web pages open (ports 80, 443, 8080 and 8443). Customers get no way back to you."));
  wifi.append(reachBlock);
}

const reachMissing = ["", "Set up ZeroTier first: in LuCI open Services → Kahaf OS and finish line 5.",
  "The firewall of the router has no zone for the customer network alone. In LuCI open Services → Kahaf OS and create the customer network there."];

async function askReach(on) {
  const byte = n => (n ? "01" : "00");
  const {frame} = await post("reach", {frame:on === undefined ? "210000" : "22" + byte(on) + byte(reachNow.on)});
  if (typeof frame !== "string" || !/^0[0-7]0[01]0[0-2][0-9a-f]{18}$/.test(frame)) throw new Error("Invalid reply");
  const bytes = frame.match(/../g).map(v => parseInt(v, 16));
  return {result:bytes[0], on:bytes[1] === 1, missing:bytes[2], route:bytes.slice(3, 7).join(".") + "/" + bytes[7], via:bytes.slice(8).join(".")};
}

function renderReach(row) {
  reachNow = row;
  reachBlock.hidden = row.result === 6;
  reachState.textContent = row.missing ? (row.on ? "On, but it does not work now. " : "Off. ") + reachMissing[row.missing] : row.on ? "On." : "Off.";
  reachButton.textContent = row.on ? "Turn off" : "Turn on";
  reachButton.disabled = !row.on && row.missing > 0;
  reachRoute.replaceChildren();
  if (!row.on || row.missing) return;
  const list = document.createElement("ul");
  list.append(node("li", "Destination: " + row.route), node("li", "Via: " + row.via));
  reachRoute.append(node("p", "Once, at my.zerotier.com: open your network, Settings, Managed Routes, and add this route. Without it your phone does not know the way."), list);
}

async function loadReach(message = "") {
  if (reachBusy || !csrf) return;
  const session = generation;
  reachBusy = true;
  try {
    const row = await askReach();
    if (session !== generation) return;
    renderReach(row);
    reachStatus.textContent = message || wifiResults[row.result];
  } catch {
    if (session !== generation) return;
    reachBlock.hidden = false;
    reachButton.disabled = true;
    reachState.textContent = "";
    reachRoute.replaceChildren();
    reachStatus.textContent = "Could not read this setting.";
  } finally {
    if (session === generation) reachBusy = false;
  }
}

async function setReach() {
  if (reachBusy || !csrf || !reachNow) return;
  const session = generation, on = !reachNow.on;
  let message = "The answer was lost. The setting above was read again.";
  reachBusy = reachButton.disabled = true;
  reachStatus.textContent = "Saving…";
  try {
    const row = await askReach(on);
    if (session !== generation) return;
    message = wifiResults[row.result] || "Saved.";
  } catch { /* The next read shows what really happened. */ }
  if (session !== generation) return;
  reachBusy = false;
  await loadReach(message);
}

function closeReach() {
  reachNow = null;
  reachBusy = false;
  reachBlock.hidden = true;
  reachState.textContent = reachStatus.textContent = "";
  reachRoute.replaceChildren();
}
