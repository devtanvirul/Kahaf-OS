// Packaged billing only. Reports appear once the router has saved readings.
// Always state whether collection works, and never show absent data as zero.
const trafficNote = node("div", "");
trafficNote.id = "traffic";
trafficNote.setAttribute("role", "status");
byId("filters").before(trafficNote);
let trafficSession = -1, trafficStored = false;

function describeTraffic(mode, stored, recording, mismatched, excess, stamp) {
  const devices = n => n + (n === 1 ? " device" : " devices");
  const lines = [[
    "Data usage collection is not running. Turn it on from the System page.",
    "Collecting data usage for " + devices(recording) + ".",
    "Data usage collection is waiting for the router clock to synchronize.",
    "Data usage collection is stopped. Flow offloading is on, so counts would be too low.",
    "Data usage collection is stopped. The router counters are not available. Check the system log.",
    "Data usage collection cannot use its records or the billing records. Check the system log.",
    "Data usage collection is on. There are no registered devices to count."][mode]];
  if (mode === 1 && stamp) lines.push("Last saved " + new Date(stamp * 1000).toLocaleString("en-GB",
    {timeZone:"Asia/Dhaka", dateStyle:"medium", timeStyle:"short"}) + ".");
  if (!stored && mode) lines.push("No usage records available yet.");
  if (stored && mode !== 1) lines.push("Earlier records remain available. Traffic is not being recorded now.");
  if (mismatched) lines.push(devices(mismatched) + " not recorded because billing and usage records disagree. Check the system log.");
  if (excess) lines.push(devices(excess) + " not recorded. The limit is 256.");
  return lines;
}

async function readTraffic() {
  const session = generation;
  let lines, stored = false;
  try {
    const {frame} = await post("usage-status", {frame:"01"});
    if (typeof frame !== "string" || !/^[0-9a-f]{44}$/.test(frame)) throw new Error("Invalid status");
    const at = (from, size) => parseInt(frame.slice(2 * from, 2 * (from + size)), 16);
    if (at(0, 1) > 6 || at(1, 1) > 1) throw new Error("Invalid status");
    stored = at(1, 1) === 1;
    lines = describeTraffic(at(0, 1), stored, at(2, 4), at(6, 4), at(10, 4), at(14, 8));
  } catch {
    if (session !== generation || !csrf) return;
    lines = ["Data usage status is not available."];
  }
  if (session !== generation) return;
  trafficSession = session;
  trafficStored = stored;
  const again = iconButton("refresh", "Check again");
  again.setAttribute("aria-label", "Check data usage status again");
  again.onclick = async () => { again.disabled = true; await readTraffic(); };
  trafficNote.replaceChildren(...lines.map(text => node("p", text)));
  if (stored) {
    const about = document.createElement("details");
    about.append(node("summary", "What is counted"), node("p",
      "IPv4 and IPv6 traffic that registered devices send and receive through the router, measured on the customer " +
      "connection. Traffic with the router itself and directly between customers is not counted. Uploads that the " +
      "firewall blocks and downloads that a speed limit drops can be included. Days marked Incomplete miss some traffic."));
    trafficNote.append(about);
  }
  trafficNote.append(again);
  for (const item of cards.querySelectorAll(".usage-area")) item.hidden = !stored;
}

// Learn the state before the first card is shown in each session.
const loadCards = more.onclick;
more.onclick = async () => {
  if (csrf && trafficSession !== generation) {
    trafficNote.replaceChildren();
    // The cards need not wait: the answer shows or hides the usage on all of them.
    return Promise.all([readTraffic(), loadCards()]);
  }
  return loadCards();
};

const billingCard = card;
card = function trafficCard(customer) {
  const article = billingCard(customer);
  const area = node("div", "");
  area.className = "usage-area";
  area.hidden = !trafficStored;
  const {open, panel} = usageReport(customer);
  area.append(open, panel);
  article.append(area);
  return article;
};
