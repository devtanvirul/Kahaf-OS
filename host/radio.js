// Packaged billing only. Part of the Network page: channel, width, power and
// country of the radios. The question to keep a change is the one in wifi.js,
// because the router stores both together.
const radioBlock = document.createElement("div"), radioStatus = node("p", ""), radioList = document.createElement("div");
const radioSame = 255;
const radioKinds = {4: "Wi-Fi 4 (n)", 5: "Wi-Fi 5 (ac)", 6: "Wi-Fi 6 (ax)", 7: "Wi-Fi 7 (be)"};
const radioChoices = {
  2: {channels: [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], kinds: [6, 4], widths: [20, 40]},
  5: {channels: [36, 40, 44, 48, 149, 153, 157, 161], kinds: [6, 5], widths: [20, 40, 80]}
};
// Bangladesh allows only these on 5 GHz, and some phones there show no others.
// Without a country the router can use only the lower ones.
const radioUpper = n => n >= 149, radioHome = "BD";
const radioFits = (row, country, n) => row.band !== 5 || !n || (country === radioHome ? radioUpper(n) : country ? true : !radioUpper(n));
const radioPowers = {0: "High, as much as allowed", 17: "Medium, 17 dBm", 10: "Low, 10 dBm"};
let radioBusy = false;

{
  radioBlock.id = "radio";
  radioBlock.hidden = true;
  radioStatus.id = "radioStatus";
  radioStatus.setAttribute("role", "status");
  radioList.className = "nearby-list";
  radioBlock.append(node("h2", "Radios"), radioStatus, radioList);
  wifi.append(radioBlock);
}

function radioFrame(action, index = 0, change) {
  const hex = n => n.toString(16).padStart(2, "0"), start = hex(action) + hex(index);
  return change ? start + change.revision + [change.channel, change.kind, change.width, change.power,
    ...(change.country ? [66, 68] : [0, 0])].map(hex).join("") : start.padEnd(32, "0");
}

async function askRadio(frame) {
  const {frame: reply} = await post("radio", {frame});
  if (typeof reply !== "string" || !/^[0-9a-f]{40}$/.test(reply)) throw new Error("Invalid radio reply");
  const n = reply.match(/../g).map(v => parseInt(v, 16));
  if (n[0] > 7 || n[1] > 8 || ![0, 2, 5, 6].includes(n[12])) throw new Error("Invalid radio reply");
  return {result:n[0], count:n[1], index:n[2], left:n[3], revision:reply.slice(8, 24), band:n[12], channel:n[13],
    kind:n[14], width:n[15], power:n[16], off:Boolean(n[17] & 1), shared:Boolean(n[17] & 2),
    country:n[18] ? String.fromCharCode(n[18], n[19]) : ""};
}

function radioName(row) {
  return row.band ? (row.band === 2 ? "2.4" : row.band) + " GHz radio" : "Radio " + (row.index + 1);
}

function radioChannel(n) {
  return n === radioSame ? "Other value" : n ? String(n) : "Automatic";
}

function radioMode(row) {
  return row.kind === radioSame ? "Other value" : radioKinds[row.kind] + ", " + row.width + " MHz";
}

function radioPower(n) {
  return n === radioSame ? "Other value" : radioPowers[n] || n + " dBm";
}

function renderRadios(rows) {
  radioList.replaceChildren(...rows.map(row => {
    const card = document.createElement("article"), button = overviewButton("Edit", () => editRadio(row));
    button.setAttribute("aria-label", "Edit " + radioName(row));
    button.disabled = row.left > 0 || !radioChoices[row.band];
    card.append(cardTop("pulse", "blue", node("h2", radioName(row))), node("p", "Channel: " + radioChannel(row.channel)),
      node("p", "Mode: " + radioMode(row)), node("p", "Power: " + radioPower(row.power)),
      node("p", "Country: " + (row.country || "not set") + (row.off ? " · switched off" : "")), button);
    if (row.band === 5 && (row.country !== radioHome || (row.channel && !radioUpper(row.channel)))) {
      const fix = overviewButton("Use a channel for Bangladesh", () => editRadio(row, true));
      fix.disabled = row.left > 0;
      card.append(" ", fix, node("p", "Some phones in Bangladesh do not show 5 GHz on this setting. They need the country BD and a channel from 149 on."));
    }
    return card;
  }));
}

async function loadRadios() {
  if (radioBusy || !csrf) return;
  const session = generation;
  radioBusy = true;
  // Otherwise a press meanwhile would be lost without a word.
  for (const one of radioList.querySelectorAll("button")) one.disabled = true;
  try {
    const rows = [], first = await askRadio(radioFrame(22));
    if (session !== generation) return;
    for (let row = first; row.index < row.count; ) {
      rows.push(row);
      if (row.index + 1 >= first.count) break;
      row = await askRadio(radioFrame(22, row.index + 1));
      if (session !== generation) return;
      if (row.revision !== first.revision || row.count !== first.count) throw new Error("Changed while reading");
    }
    // Without a radio or without the gate the part above says so.
    radioBlock.hidden = !rows.length;
    renderRadios(rows);
    radioStatus.textContent = "";
  } catch {
    if (session !== generation) return;
    radioBlock.hidden = false;
    radioList.replaceChildren();
    radioStatus.textContent = "Could not read the radio settings.";
  } finally {
    if (session === generation) radioBusy = false;
  }
}

function editRadio(row, local = false) {
  if (radioBusy || wifiBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), form = document.createElement("form");
  const choice = radioChoices[row.band], info = node("p", "");
  const apply = node("button", "Apply"), cancel = overviewButton("Cancel", () => box.close());
  // A present value that is not offered stays in the list, and stays as it is.
  const field = (text, values, present, name) => {
    const label = node("label", text), select = document.createElement("select");
    const offer = (list, value) => {
      select.replaceChildren(...(value === radioSame ? [new Option("Keep: " + name(present), radioSame)] : []),
        ...list.map(one => new Option(name(one), one)));
      select.value = value;
    };
    offer(values, values.includes(present) ? present : radioSame);
    label.append(select);
    return {label, select, offer, value: () => Number(select.value)};
  };
  const modes = choice.kinds.flatMap(kind => choice.widths.map(width => kind * 1000 + width));
  const channel = field("Channel", [0, ...choice.channels.filter(n => radioFits(row, row.country, n))], row.channel, radioChannel);
  const mode = field("Mode", modes, row.kind === radioSame ? radioSame : row.kind * 1000 + row.width, n =>
    n === radioSame ? radioMode(row) : radioMode({kind:Math.floor(n / 1000), width:n % 1000}));
  const power = field("Power", [0, 17, 10], row.power, radioPower);
  const country = field("Country", [0, 1], 0, n => n ? "Bangladesh (BD)" : "Keep: " + (row.country || "not set"));
  country.label.hidden = row.band !== 5 || row.country === radioHome;
  // The channel, the width and the country have to fit together, or the radio stays silent.
  const fit = () => {
    const now = country.value() ? radioHome : row.country, list = [0, ...choice.channels.filter(n => radioFits(row, now, n))];
    const old = channel.value(), wide = modes.includes(row.kind * 1000 + row.width);
    channel.offer(list, list.includes(old) ? old : country.value() ? 149 : list.includes(row.channel) ? row.channel : radioSame);
    if (country.value() && mode.value() === radioSame && !wide) mode.offer(modes, 6080);
  };
  country.select.onchange = fit;
  if (local) {
    country.select.value = row.country === radioHome ? 0 : 1;
    fit();
    channel.select.value = 149;
    if (mode.value() === radioSame) mode.offer(modes, 6080);
  }
  box.className = "customer-editor";
  box.id = "radioEditor";
  box.setAttribute("aria-label", "Edit " + radioName(row));
  info.setAttribute("role", "status");
  cancel.type = "button";
  form.append(node("h2", "Edit " + radioName(row)), country.label, channel.label, mode.label, power.label,
    node("p", "The allowed channels and power depend on the country of the router (" + (row.country || "not set") +
      "). On a channel that is not allowed this Wi-Fi does not start. Very old devices may need the older mode."),
    node("p", (row.shared ? "Your other Wi-Fi networks on this radio change too. " : "") +
      "Every device on this radio disconnects for a few seconds. " +
      "You then have two minutes to confirm, otherwise the earlier settings return."), info, apply, " ", cancel);
  box.append(form);
  box.onclose = () => box.remove();
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  form.onsubmit = async event => {
    event.preventDefault();
    if (busy) return;
    const kind = mode.value();
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the radio…";
    let message = "The answer was lost. The settings below were read again.";
    try {
      const {result} = await askRadio(radioFrame(23, row.index, {revision:row.revision, channel:channel.value(),
        kind:kind === radioSame ? radioSame : Math.floor(kind / 1000), width:kind === radioSame ? radioSame : kind % 1000,
        power:power.value(), country:country.value()}));
      message = wifiResults[result];
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    await loadWifi(message);
    await loadRadios();
  };
  document.body.append(box);
  box.showModal();
}

function closeRadio() {
  radioBusy = false;
  radioBlock.hidden = true;
  radioStatus.textContent = "";
  radioList.replaceChildren();
  byId("radioEditor")?.close();
}
