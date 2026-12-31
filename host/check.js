// Packaged billing only. Follows one device from the internet to its account
// and names the first thing that stands in the way. Reads only.
function checkSteps({probe, rows, row, account, access}) {
  const good = (name, text) => ({name, text, state:"good"}), bad = (name, text) => ({name, text, state:"bad"});
  const unsure = (name, text) => ({name, text, state:"unsure"}), steps = [];
  // The router itself.
  steps.push(!probe ? unsure("Internet", "Could not be checked.") :
    probe.dns === 1 ? good("Internet", "A server outside answered the router in " + probe.took + " ms.") :
    !probe.route ? bad("Internet", "The router has no internet route. Check the internet connection first.") :
    probe.dns === 3 ? bad("Internet", "The router's own DNS service is not running, so names cannot be looked up.") :
    bad("Internet", "The router has a route, but no DNS server outside " + (probe.dns === 2 ? "gives a usable answer." :
      "answers. The provider may be down.")));
  // The device in the local network.
  if (!row || row.state > 2) steps.push(bad("Connection", "The router does not see this device now. Check its Wi-Fi or cable."));
  else {
    const where = row.via ? " On " + (row.via === 2 ? "Wi-Fi" : "cable") + ", " + row.port + "." : "";
    steps.push(row.state === 1 ? good("Connection", "Online." + where) :
      unsure("Connection", "Seen recently, but quiet now." + where));
    const twin = row.address && rows.find(one => one !== row && one.address === row.address);
    steps.push(!row.address ? bad("Address", "It has no address. Let it get one automatically (DHCP).") :
      twin ? bad("Address", row.address + " is also used by " + twin.mac + ". Reconnect both devices.") :
      good("Address", row.address));
  }
  // The account. Access is only decided by it while enforcement runs.
  const enforced = access !== null && access >= 1 && access <= 3;
  const known = row && row.owner !== "0" ? row.owner : "";
  const note = enforced ? "" : access === 0 ? " Access is not enforced now, so this does not stop the device." :
    " Whether access is enforced now is not certain.";
  const denied = (text) => (enforced ? bad : unsure)("Account", text + note);
  if (!known) steps.push(denied("Not registered to a customer."));
  else if (!account) steps.push(unsure("Account", customerId(known) + ". The account could not be read."));
  else if (account.state === "Blocked" || account.state === "Expired")
    steps.push(denied(customerId(known) + " is " + account.state.toLowerCase() + "."));
  else steps.push(good("Account", customerId(known) + " · " + account.state + note));
  return steps;
}

function checkResult(steps) {
  const first = steps.find(one => one.state === "bad") || steps.find(one => one.state === "unsure");
  return !first ? "Nothing on the router stands in the way of this device." :
    first.state === "bad" ? "Look at this first: " + first.name.toLowerCase() + "." : "No clear fault. One point is not certain.";
}

async function readCheck(mac) {
  const quiet = promise => promise.catch(error => { if (!csrf) throw error; return null; });
  const probe = await quiet(post("check", {frame:"01"}).then(({frame}) => {
    if (typeof frame !== "string" || !/^0[01]0[0-3][0-9a-f]{4}$/.test(frame)) throw new Error("Invalid check");
    return {route:frame[1] === "1", dns:Number(frame[3]), took:parseInt(frame.slice(4), 16)};
  }));
  const rows = (await readNearby()) || [], row = rows.find(one => one.mac === mac);
  const access = await quiet(post("access-status", {frame:"01"}).then(({frame}) => {
    if (typeof frame !== "string" || !/^0[0-6][0-9a-f]{28}$/.test(frame)) throw new Error("Invalid status");
    return Number(frame[1]);
  }));
  const account = row && row.owner !== "0" ?
    await quiet(post("customers", {after:(BigInt(row.owner) - 1n).toString()}).then(one => one.id === row.owner ? one : null)) : null;
  return {probe, rows, row, account, access};
}

// One line of a check, also used by host/tools.js.
// fix is [text of the button, what it does], the place where this can be solved.
function checkLine({name, text, state, fix}) {
  const line = document.createElement("div"), mark = node("b", {good:"✓", bad:"✕", unsure:"?"}[state]);
  mark.setAttribute("aria-label", {good:"In order", bad:"Problem", unsure:"Not certain"}[state]);
  mark.setAttribute("role", "img");
  line.className = state;
  line.append(mark, node("dt", name), node("dd", text));
  if (fix) line.lastChild.append(" ", overviewButton(fix[0], fix[1]));
  return line;
}

function openCheck(mac, name) {
  if (!csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), list = document.createElement("dl");
  const result = node("p", ""), again = overviewButton("Check again", () => run());
  box.className = "customer-editor";
  box.id = "check";
  box.setAttribute("aria-label", "Connection check");
  result.setAttribute("role", "status");
  list.className = "check-steps";
  const run = async () => {
    again.disabled = true;
    result.textContent = "Checking…";
    try {
      const steps = checkSteps(await readCheck(mac));
      if (session !== generation || !box.isConnected) return;
      list.replaceChildren(...steps.map(checkLine));
      result.textContent = checkResult(steps);
    } catch {
      if (session === generation && box.isConnected) {
        list.replaceChildren();
        result.textContent = "The check could not be completed.";
      }
    }
    again.disabled = false;
  };
  box.append(node("h2", "Connection check"), node("p", name || "Unnamed device"), node("code", mac), result, list,
    node("p", "The router checks itself and what it knows about the device. It cannot see the device's own settings, " +
      "a fault behind another router, or how fast a page loads."), again, " ", overviewButton("Close", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
  run();
}
