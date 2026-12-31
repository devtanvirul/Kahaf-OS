// Packaged billing only. Turns the optional services on and off through the
// root helper. The helper reads the saved options, so this page never guesses.
const system = document.createElement("section");
system.id = "system";
system.hidden = true;
const systemList = document.createElement("div"), systemStatus = node("p", "");
const systemRefresh = iconButton("refresh", "Refresh", () => loadSystem());
let systemBusy = false;
const switches = [
  ["Data usage collection", "Counts download and upload per registered device.", "Usage since the last saved reading may be lost."],
  ["Customer notice page", "Serves the Bengali billing page on the customer network. With access enforcement on, most phones of expired customers offer to open it.", "Customers can no longer open the notice page."],
  ["Access and speed limit enforcement", "Blocked, expired and unregistered devices lose internet. Saved speed limits apply.",
    "Every device on the customer network gets internet, also blocked and expired customers. Speed limits stop."]];
const switchResults = ["", "The change was refused.", "The setting had already changed. Check it and try again.",
  "Other unsaved changes to the Kahaf configuration are waiting on the router. Save or discard them in LuCI first, or sign out there.",
  "The router configuration is not complete for this service. Set the customer and management interfaces first, and the " +
    "customer address for the notice page.",
  "The change failed or could not be confirmed. Check the system log.",
  "This page is not switched on. In LuCI open Services → Kahaf OS, tick \"System page\" under \"What runs\", then press Save & Apply. If it is ticked already, restart the router."];

{
  systemList.className = "nearby-list";
  systemStatus.setAttribute("role", "status");
  systemStatus.id = "systemStatus";
  system.append(pageHead(system, "System", node("p", "Optional services on this router."), systemRefresh), systemStatus, systemList);
  byId("directory").before(system);
  addView("System", system, () => {
    loadSystem();
    askRestart(11).then(() => askKeep(14)).then(() => askConsole(20)).then(() => askLine(24));
  }, "gear", "Router");
}

function readSwitches({frame}) {
  if (typeof frame !== "string" || !/^[0-9a-f]{8}$/.test(frame)) throw new Error("Invalid services");
  const [result, on, ready, waiting] = frame.match(/../g).map(v => parseInt(v, 16));
  if (result > 6 || on > 7 || ready > 7 || waiting > 1) throw new Error("Invalid services");
  return {result, on, ready, waiting};
}

function renderSystem({result, on, ready, waiting}) {
  systemStatus.textContent = switchResults[result] || (waiting ? switchResults[3] : "");
  systemList.replaceChildren(...(result === 6 ? [] : switches.map(([name, about], i) => {
    const card = document.createElement("article"), active = Boolean(on & 1 << i);
    const button = overviewButton(active ? "Turn off" : "Turn on", () => reviewSwitch(i, active));
    button.setAttribute("aria-label", (active ? "Turn off " : "Turn on ") + name.toLowerCase());
    button.disabled = Boolean(waiting) || (!active && !(ready & 1 << i));
    if (!active) button.className = "primary";
    card.append(cardTop(["chart", "phone", "lock"][i], active ? "good" : "plain", node("h2", name),
      chip(active ? "Setting: on" : "Setting: off", active ? "good" : "plain")), node("p", about), button);
    if (!active && !(ready & 1 << i)) card.append(node("p", switchResults[4]));
    return card;
  })));
}

async function loadSystem() {
  if (systemBusy || !csrf) return;
  const session = generation;
  systemBusy = systemRefresh.ariaDisabled = true;
  systemStatus.textContent = "Checking…";
  try {
    const state = readSwitches(await post("services", {frame:"01"}));
    if (session === generation) renderSystem(state);
  } catch {
    if (session === generation) {
      systemList.replaceChildren();
      systemStatus.textContent = "Could not read the services.";
    }
  } finally {
    if (session === generation) systemBusy = systemRefresh.ariaDisabled = false;
  }
}

// Say what the change does before it is made. For enforcement also say how
// many devices would lose internet now.
async function reviewSwitch(i, active) {
  if (systemBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, [name, about, end] = switches[i];
  const box = document.createElement("dialog"), info = node("p", "");
  const apply = overviewButton(active ? "Turn off now" : "Turn on now"), cancel = overviewButton("Cancel", () => box.close());
  box.className = "customer-editor";
  box.id = "switchReview";
  box.setAttribute("aria-label", (active ? "Turn off " : "Turn on ") + name.toLowerCase());
  info.setAttribute("role", "status");
  box.append(node("h2", box.getAttribute("aria-label")), node("p", active ? end : about), info, apply, " ", cancel);
  box.onclose = () => box.remove();
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  apply.onclick = async () => {
    if (busy) return;
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the router. This can take a few seconds…";
    let state;
    try {
      state = readSwitches(await post("service-set", {frame:"0" + i + (active ? "0001" : "0100")}));
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    if (state) renderSystem(state);
    else {
      await loadSystem();
      if (session === generation) systemStatus.textContent = "The answer was lost. The settings below were read again.";
    }
    if (state && !state.result) systemStatus.textContent = "Saved. The service may need a few seconds. Its page shows whether it works.";
  };
  document.body.append(box);
  if (!active && i === 2) {
    apply.disabled = true;
    info.textContent = "Checking the devices on the network…";
  }
  box.showModal();
  if (active || i !== 2) return;
  const text = await strangerNote();
  if (session !== generation || !box.isConnected) return;
  info.textContent = text;
  apply.disabled = false;
}

// What enforcement would do to the devices that are on the network now.
async function strangerNote() {
  let rows = null;
  try { rows = await readNearby(); } catch { /* reported below */ }
  const strangers = rows ? rows.filter(row => row.owner === "0").length : 0;
  return !rows ? "The devices on the network could not be checked. Every unregistered device will lose internet at once." :
    strangers ? strangers + (strangers === 1 ? " device" : " devices") + " on the network now " + (strangers === 1 ? "is" : "are") +
      " not registered and will lose internet at once. See the Devices page. Access points and routers count too." :
      "All devices seen now are registered. Blocked and expired customers will lose internet at once.";
}

function closeSystem() {
  closeRestart();
  closeConsole();
  closeKeep();
  closeLine();
  systemBusy = systemRefresh.ariaDisabled = false;
  systemStatus.textContent = "";
  systemList.replaceChildren();
  byId("switchReview")?.remove();
}
