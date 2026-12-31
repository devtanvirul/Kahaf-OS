// Packaged billing only. The speed that all customers share, on the System
// page. The state of the queues is shown with the access status, see access.js.
const lineBlock = document.createElement("form"), lineStatus = node("p", ""), lineSave = node("button", "Save");
const lineNeeds = node("p", "This needs the packages kmod-sched-core and tc-tiny on the router. They are not installed.");
let lineBusy = false, lineSeen = [0, 0];

function lineField(text) {
  const label = node("label", text), input = document.createElement("input");
  input.inputMode = "numeric";
  input.maxLength = 8;
  input.autocomplete = "off";
  label.append(input);
  return {label, input};
}
const lineDown = lineField("Download, Mbit/s"), lineUp = lineField("Upload, Mbit/s");

lineBlock.id = "line";
lineBlock.hidden = true;
lineStatus.setAttribute("role", "status");
lineBlock.append(node("h2", "Fair sharing of the internet line"),
  node("p", "When the line is full, every customer gets an equal part, and customers with high priority go first. " +
    "An idle customer costs the others nothing. Your own networks are not limited."),
  lineDown.label, lineUp.label, lineSave, lineStatus, lineNeeds,
  node("p", "Enter about 90% of the speed that you really measure, or less to keep some for yourself. 0 turns sharing off. " +
    "It works while access enforcement is on."));
system.append(lineBlock);

function lineFrame(action, values = [0, 0]) {
  return [action.toString(16).padStart(2, "0"), ...[...values, ...lineSeen].map(n => n.toString(16).padStart(4, "0"))].join("");
}

async function askLine(action, values) {
  if (lineBusy || !csrf) return;
  const session = generation;
  lineBusy = lineSave.disabled = true;
  lineStatus.textContent = action === 24 ? "Checking…" : "Saving…";
  try {
    const {frame} = await post("line", {frame:lineFrame(action, values)});
    if (typeof frame !== "string" || !/^0[0-6][0-9a-f]{8}0[01]$/.test(frame)) throw new Error("Invalid line reply");
    if (session !== generation) return;
    const result = Number(frame[1]);
    lineSeen = [parseInt(frame.slice(2, 6), 16), parseInt(frame.slice(6, 10), 16)];
    // What the owner typed stays when it was not saved for another reason.
    if (action === 24 || result === 0 || result === 2) {
      lineDown.input.value = lineSeen[0];
      lineUp.input.value = lineSeen[1];
      lineBlock.dispatchEvent(new CustomEvent("settled", {detail:action === 24}));
    }
    lineBlock.hidden = result === 6;
    lineNeeds.hidden = frame.endsWith("1");
    lineStatus.textContent = result === 4 ? "Not saved." : switchResults[result] || (action === 25 ? lineSeen[0] || lineSeen[1] ?
      "Saved. The state is shown above the customer list." : "Saved. Customers do not share the line speed now." : "");
  } catch {
    if (session === generation) lineStatus.textContent = action === 25 ? "The answer was lost. Refresh to see the present setting." :
      "Could not read the line speed.";
  } finally {
    if (session === generation) lineBusy = lineSave.disabled = false;
  }
}

lineBlock.onsubmit = event => {
  event.preventDefault();
  const typed = [lineDown, lineUp].map(({input}) => whole(input.value));
  if (typed.some(text => !/^[0-9]{1,4}$/.test(text))) lineStatus.textContent = "Use whole numbers from 0 to 9999.";
  else askLine(25, typed.map(Number));
};

function closeLine() {
  lineBusy = lineSave.disabled = false;
  lineSeen = [0, 0];
  lineBlock.hidden = true;
  lineStatus.textContent = "";
}
