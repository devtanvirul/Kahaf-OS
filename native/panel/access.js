// Packaged billing only. Always say whether access is really enforced. Never
// claim it when the service is off, failed or silent.
const scopeNote = byId("scope");
scopeNote.setAttribute("role", "status");
let scopeSession = -1;

function describeAccess(mode, installed, allowed, denied, day) {
  const devices = n => n + (n === 1 ? " device" : " devices");
  const counts = devices(allowed) + " allowed. " + denied + " registered " +
    (denied === 1 ? "device" : "devices") + " blocked or expired.";
  const strangers = "Unregistered devices have no internet on the customer network.";
  const date = String(day).replace(/(....)(..)(..)/, "$3/$2/$1");
  return [
    ["Internet access is not enforced. Blocked, expired and unregistered devices can still use the internet."],
    ["Internet access is enforced.", counts, strangers],
    ["Internet access is enforced, but the router clock is not reliable yet. Plans are checked against " + date +
      ", so an ended plan may stay open for now. Blocks apply.", counts, strangers],
    ["Internet access is not reliably enforced. Flow offloading is on, so blocked and expired devices may stay " +
      "online. Turn off software and hardware flow offloading."],
    ["Internet access is not up to date. The billing records cannot be used. Check the system log.", installed ?
      "The last rules stay in place. New payments, blocks and devices have no effect yet." :
      "No rules are confirmed on the router."],
    ["Internet access is not enforced correctly. The router rules cannot be installed or checked. Check the system log.",
      "Earlier rules may still be in place."],
    ["Access enforcement stopped responding. Earlier rules may still be in place. New payments, blocks and devices " +
      "have no effect until it runs again. Check the system log."]][mode];
}

async function readAccess() {
  const session = generation;
  let lines, off = false, quiet = false, limits = "Speed limits are saved but not enforced.";
  try {
    const {frame} = await post("access-status", {frame:"01"});
    if (typeof frame !== "string" || !/^[0-9a-f]{30}$/.test(frame)) throw new Error("Invalid status");
    const at = (from, size) => parseInt(frame.slice(2 * from, 2 * (from + size)), 16);
    const mode = at(0, 1);
    if (mode > 6 || at(1, 1) > 1 || at(14, 1) > 4 || (mode >= 1 && mode <= 3 && !at(1, 1))) throw new Error("Invalid status");
    off = mode === 0;
    if (mode === 1 || mode === 2) limits = "Download and upload limits are enforced per customer, shared by all of " +
      "the customer's devices. " + [
      "Priority is saved but not used, because customers do not share the line speed. See the System page.",
      "Customers share the line speed fairly, and priority is used.",
      "Sharing the line speed failed. It needs the packages kmod-sched-core and tc-tiny. Check the system log.",
      "The line speed is not shared, because another program, such as SQM, manages this interface.",
      "Customers share the download speed. No internet connection was found, so upload is not shared."][at(14, 1)];
    // Nothing is wrong, so the explanation can stay folded.
    quiet = mode === 1 && at(14, 1) < 2;
    lines = describeAccess(mode, at(1, 1) === 1, at(2, 4), at(6, 4), at(10, 4));
  } catch {
    if (session !== generation || !csrf) return;
    lines = ["Access enforcement status is not available."];
  }
  if (session !== generation) return;
  scopeSession = session;
  const checked = "Checked at " + new Date().toLocaleTimeString("en-GB", {timeZone:"Asia/Dhaka", timeStyle:"short"}) + ".";
  const folded = quiet ? [lines.pop(), limits] : [];
  lines.push(quiet ? checked : limits + " " + checked);
  const again = iconButton("refresh", "Check again");
  again.setAttribute("aria-label", "Check internet access status again");
  again.onclick = async () => { again.disabled = true; await readAccess(); };
  scopeNote.replaceChildren(...lines.map(text => node("p", text)));
  if (off) {
    const about = document.createElement("details");
    about.append(node("summary", "Before turning it on"), node("p",
      "Access and speed limit enforcement starts when it is turned on under System. Every device on the customer network that is not " +
      "registered here then loses internet at once, and so do blocked and expired customers. Register all " +
      "customer devices first, including access points and routers behind this one. Turn off flow offloading. The " +
      "router itself, the customer notice page and other networks stay reachable."));
    scopeNote.append(about);
  }
  if (quiet) {
    const about = document.createElement("details");
    about.append(node("summary", "What is enforced"), ...folded.map(text => node("p", text)));
    scopeNote.append(about);
  }
  scopeNote.append(again);
}

const loadScope = more.onclick;
more.onclick = async () => {
  if (csrf && scopeSession !== generation) {
    scopeNote.replaceChildren();
    await readAccess();
  }
  return loadScope();
};
