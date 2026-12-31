// Packaged billing only. Kahaf mode or plain OpenWrt on the System page. Plain
// mode pauses the rules for customers. Every saved switch and record stays.
const consoleBlock = document.createElement("div"), consoleTitle = node("h2", ""), consoleAbout = node("p", "");
const consoleStatus = node("p", ""), consoleSwitch = overviewButton("", () => reviewConsole());
let consoleBusy = false, consolePlain = false;

consoleBlock.id = "console";
consoleBlock.hidden = true;
consoleStatus.setAttribute("role", "status");
consoleBlock.append(consoleTitle, consoleAbout, consoleStatus, consoleSwitch);
systemStatus.before(consoleBlock);

async function askConsole(action, plain = false) {
  if (consoleBusy || !csrf) return;
  const session = generation, bit = on => on ? "01" : "00";
  consoleBusy = consoleSwitch.disabled = true;
  if (action === 21) consoleStatus.textContent = "Changing the router. This can take a few seconds…";
  try {
    const {frame} = await post("mode", {frame:(action === 21 ? "15" : "14") + bit(plain) + bit(consolePlain)});
    if (typeof frame !== "string" || !/^0[0-6]0[01]$/.test(frame)) throw new Error("Invalid mode reply");
    if (session !== generation) return;
    const result = Number(frame[1]);
    consolePlain = frame[3] === "1";
    consoleBlock.hidden = result === 6;
    consoleTitle.textContent = consolePlain ? "Plain OpenWrt mode" : "Kahaf mode";
    consoleAbout.textContent = consolePlain ? "Customer rules are paused: no registration check, block, expiry, speed limit or notice page. " +
      "Payments and customers can still be managed, and data usage is still counted if it is on." :
      "The switches of the services decide which customer rules apply.";
    consoleSwitch.textContent = consolePlain ? "Switch to Kahaf mode" : "Switch to plain OpenWrt";
    consoleStatus.textContent = switchResults[result] || (action === 21 ? "Saved. The services may need a few seconds." : "");
  } catch {
    if (session !== generation) return;
    consoleStatus.textContent = action === 21 ? "The answer was lost. Refresh to see the present mode." : "Could not read the mode.";
  } finally {
    if (session === generation) consoleBusy = consoleSwitch.disabled = false;
  }
}

async function reviewConsole() {
  if (consoleBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, back = consolePlain, box = document.createElement("dialog"), info = node("p", "");
  const apply = overviewButton("Switch now", () => { box.close(); askConsole(21, !back); });
  box.className = "customer-editor";
  box.id = "consoleReview";
  box.setAttribute("aria-label", consoleSwitch.textContent);
  info.setAttribute("role", "status");
  box.append(node("h2", consoleSwitch.textContent), node("p", back ?
    "The saved switches apply again: access and speed limit enforcement and the notice page, if they are on." :
    "Every device on the customer network gets internet, also blocked, expired and unregistered ones. Speed limits and the notice " +
      "page stop. Accounts, payments and switches stay saved. This stays on after a restart until you switch back."),
    info, apply, " ", overviewButton("Cancel", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  apply.disabled = back;
  if (back) info.textContent = "Checking the devices on the network…";
  box.showModal();
  if (!back) return;
  const text = await strangerNote();
  if (session !== generation || !box.isConnected) return;
  info.textContent = "If enforcement is on: " + text;
  apply.disabled = false;
}

function closeConsole() {
  consoleBusy = consoleSwitch.disabled = consolePlain = false;
  consoleBlock.hidden = true;
  consoleStatus.textContent = "";
  byId("consoleReview")?.close();
}
