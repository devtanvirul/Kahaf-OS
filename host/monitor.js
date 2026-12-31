// Packaged billing only. Monitoring settings on the System page. They only
// change what the live speeds show and how often the router reads its counters
// for them. Accounting, bills, access and limits do not depend on them.
const monitorBlock = document.createElement("form"), monitorStatus = node("p", ""), monitorNow = node("p", "");
const monitorEvery = document.createElement("select"), monitorKeep = document.createElement("select");
const monitorOwnEvery = document.createElement("input"), monitorOwnKeep = document.createElement("input");
const monitorSave = node("button", "Save settings"), monitorReset = overviewButton("Restore defaults", () => saveMonitor(3, 300, 15));
const monitorPause = iconButton("pause", "Pause on this page", () => { pauseLive(!livePaused); showPause(); });
const monitorFlags = [["Live monitoring", "Reads the counters while a page with live speeds is open. Off stops it for everybody."],
  ["Customer speeds", "On the Overview and on the customer cards."], ["Device speeds", "On the Devices page and in the details of a customer."],
  ["Mini graphs", "The small lines beside the speeds."]].map(([name, about]) => {
  const label = document.createElement("label"), box = document.createElement("input"), text = node("span", name);
  box.type = "checkbox";
  text.append(node("small", about));
  label.className = "switch";
  label.append(box, text);
  return {label, box};
});
let monitorBusy = false;

{
  const field = (name, select, own, unit, options) => {
    const label = node("label", name), other = node("label", "Custom, seconds");
    for (const [value, text] of [...options, ["", "Custom"]]) select.add(new Option(text, value));
    Object.assign(own, {inputMode:"numeric", maxLength:5, autocomplete:"off"});
    label.append(select);
    other.append(own);
    select.onchange = () => { other.hidden = select.value !== ""; fitMonitor(); };
    own.oninput = fitMonitor;
    return block("monitor-field", label, other);
  };
  monitorBlock.id = "monitor";
  monitorBlock.hidden = true;
  monitorStatus.setAttribute("role", "status");
  monitorSave.className = "primary";
  monitorNow.className = "monitor-now";
  monitorBlock.append(cardTop("pulse", "good", node("h2", "Monitoring settings"), null, node("small", "Live speeds of the router, customers and devices")), monitorNow,
    block("monitor-switches", ...monitorFlags.map(one => one.label)),
    block("monitor-fields", field("Read the counters every", monitorEvery, monitorOwnEvery, "s", [1, 2, 3, 5, 10, 15, 30, 60].map(s => [s, s + (s === 1 ? " second" : " seconds") + (s === 3 ? " (default)" : "")])),
      field("Graph history", monitorKeep, monitorOwnKeep, "s", [[30, "30 seconds"], [60, "1 minute"], [300, "5 minutes (default)"], [600, "10 minutes"], [900, "15 minutes"]])),
    monitorStatus, block("actions", monitorSave, monitorReset, monitorPause),
    node("p", "A shorter time shows changes sooner and costs the router a little more work. A longer time shows an average over that time. " +
      "The graph history lives in the browser and needs at least five readings. Usage totals, bills, access and speed limits stay the same with every setting."));
  systemList.after(monitorBlock);
  monitorBlock.onsubmit = event => {
    event.preventDefault();
    const [every, keep] = typedMonitor(), problem = monitorProblem(every, keep);
    if (problem) monitorStatus.textContent = problem;
    else saveMonitor(every, keep, monitorFlags.reduce((sum, {box}, i) => sum | (box.checked ? 1 << i : 0), 0));
  };
  monitorFlags[0].box.onchange = fitMonitor;
  const load = loadSystem;
  loadSystem = async () => { askMonitor(1); await load(); };
  systemRefresh.onclick = () => loadSystem();
  const close = closeLive;
  closeLive = () => { close(); monitorBlock.hidden = true; monitorBusy = false; monitorStatus.textContent = ""; };
}

function typedMonitor() {
  return [[monitorEvery, monitorOwnEvery], [monitorKeep, monitorOwnKeep]].map(([select, own]) => {
    const text = select.value || whole(own.value);
    return /^[0-9]{1,4}$/.test(text) ? Number(text) : NaN;
  });
}

// The same rules as policy/live.c.
function monitorProblem(every, keep) {
  return !(every >= 1 && every <= 300) ? "The interval must be a whole number from 1 to 300 seconds." :
    !(keep >= 30 && keep <= 3600) ? "The graph history must be a whole number from 30 to 3600 seconds." :
    keep < 5 * every ? "The graph needs at least five readings. Choose a history of " + liveSpan(5 * every) + " or more, or a shorter interval." :
    keep > 1200 * every ? "This history would hold more than 1200 readings. Choose a shorter history or a longer interval." : "";
}

// Choices that cannot show a truthful line are not offered.
function fitMonitor() {
  const [every, keep] = typedMonitor();
  for (const option of monitorKeep.options) option.disabled = option.value !== "" && Boolean(monitorProblem(every || 3, Number(option.value)));
  for (const {box} of monitorFlags.slice(1)) box.disabled = !monitorFlags[0].box.checked;
  monitorStatus.textContent = monitorOwnEvery.value || monitorOwnKeep.value || every && keep ? monitorProblem(every, keep) : "";
}

function showPause() {
  monitorPause.firstChild.replaceWith(icon(livePaused ? "play" : "pause"));
  monitorPause.lastChild.textContent = livePaused ? "Resume on this page" : "Pause on this page";
}

function saveMonitor(every, keep, flags) { return askMonitor(2, every, keep, flags); }

async function askMonitor(action, every = 0, keep = 0, flags = 0) {
  if (monitorBusy || !csrf) return;
  const session = generation, hex = (n, size) => n.toString(16).padStart(size, "0");
  monitorBusy = monitorSave.disabled = monitorReset.disabled = true;
  monitorStatus.textContent = action === 1 ? "Checking…" : "Saving…";
  try {
    const {frame} = await post("monitor", {frame:hex(action, 2) + hex(every, 4) + hex(keep, 4) + hex(flags, 2)});
    if (typeof frame !== "string" || !/^[0-9a-f]{10}0[01]$/.test(frame)) throw new Error("Invalid monitoring reply");
    if (session !== generation) return;
    const n = (at, size) => parseInt(frame.slice(at, at + size), 16), seen = {every:n(0, 4), keep:n(4, 4), flags:n(8, 2)};
    for (const [select, own, value] of [[monitorEvery, monitorOwnEvery, seen.every], [monitorKeep, monitorOwnKeep, seen.keep]]) {
      select.value = [...select.options].some(option => option.value === String(value)) ? value : "";
      own.value = select.value ? "" : value;
      own.parentElement.hidden = select.value !== "";
    }
    monitorFlags.forEach(({box}, i) => { box.checked = Boolean(seen.flags & 1 << i); });
    monitorBlock.hidden = false;
    fitMonitor();
    monitorBlock.dispatchEvent(new CustomEvent("settled", {detail:action === 1}));
    showPause();
    monitorNow.textContent = seen.flags & 1 ? "Now: every " + liveSpan(seen.every) + ", graphs of the last " + liveSpan(seen.keep) + "." : "Now: live monitoring is off.";
    monitorStatus.textContent = action === 2 ? "Saved. The router uses it at once, and keeps it after a restart and an update." : "";
    if (action === 2) { live = null; scheduleLive(); }
  } catch (error) {
    if (session !== generation) return;
    monitorBlock.hidden = false;
    monitorStatus.textContent = error.status === 507 ? error.message : error.status === 400 ? "These settings were refused." :
      action === 2 ? "The answer was lost. Refresh to see the present settings." : "Could not read the monitoring settings.";
  } finally {
    if (session === generation) monitorBusy = monitorSave.disabled = monitorReset.disabled = false;
  }
}

function openMonitor() {
  views.find(view => view.section === system).tabs[0].click();
  monitorBlock.hidden = false;
  monitorBlock.scrollIntoView({block:"start"});
}
