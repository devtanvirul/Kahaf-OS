// Packaged billing only. Last part of the System page: a planned restart in
// Dhaka time, and one on request. The root helper keeps the plan.
const restartForm = document.createElement("form"), restartStatus = node("p", "");
const restartMode = document.createElement("select"), restartDay = document.createElement("select");
const restartTime = document.createElement("input"), restartSave = node("button", "Save plan");
const restartNow = overviewButton("Restart now", () => reviewRestart());
const restartBlock = document.createElement("div");
let restartBusy = false, restartSeen = "";

{
  const field = (text, input) => {
    const label = node("label", text);
    input.setAttribute("aria-label", text);
    label.append(input);
    return label;
  };
  ["Off", "Daily", "Weekly"].forEach((name, i) => restartMode.append(new Option(name, i)));
  ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"]
    .forEach((name, i) => restartDay.append(new Option(name, i)));
  restartTime.type = "time";
  restartTime.required = true;
  restartStatus.setAttribute("role", "status");
  restartStatus.id = "restartStatus";
  restartBlock.id = "restart";
  restartBlock.hidden = true;
  restartMode.onchange = showRestart;
  restartForm.append(field("Schedule", restartMode), field("Day", restartDay), field("Dhaka time", restartTime), restartSave);
  restartForm.onsubmit = event => {
    event.preventDefault();
    const [hour, minute] = restartTime.value.split(":").map(Number);
    const plan = restartMode.value === "0" ? [0, 0, 0, 0] :
      [Number(restartMode.value), restartMode.value === "2" ? Number(restartDay.value) : 0, hour, minute];
    askRestart(12, plan.map(n => n.toString(16).padStart(2, "0")).join(""), "The plan is saved.");
  };
  restartBlock.append(node("h2", "Restart"),
    node("p", "Internet and billing stop for a few minutes. Saved records and settings stay."), restartForm, restartStatus, restartNow);
  system.append(restartBlock);
}

function showRestart() {
  restartDay.parentElement.hidden = restartMode.value !== "2";
  restartTime.parentElement.hidden = restartTime.disabled = restartMode.value === "0";
}

async function askRestart(action, plan = "", done = "") {
  if (restartBusy || !csrf) return;
  const session = generation;
  restartBusy = restartSave.disabled = restartNow.disabled = true;
  restartStatus.textContent = action === 11 ? "Checking…" : "Sending…";
  try {
    const {frame} = await post("restart", {frame:action.toString(16).padStart(2, "0") + (plan + restartSeen).padEnd(16, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{12}$/.test(frame)) throw new Error("Invalid restart reply");
    const [result, mode, day, hour, minute, clock] = frame.match(/../g).map(v => parseInt(v, 16));
    if (result > 6 || mode > 2 || day > 6 || hour > 23 || minute > 59) throw new Error("Invalid restart reply");
    restartSeen = frame.slice(2, 10);
    restartMode.value = mode;
    restartDay.value = day;
    restartTime.value = mode ? [hour, minute].map(n => String(n).padStart(2, "0")).join(":") : "04:30";
    showRestart();
    restartBlock.dispatchEvent(new CustomEvent("settled", {detail:action === 11}));
    restartBlock.hidden = result === 6;
    restartStatus.textContent = (action === 13 && result === 3 ? "A network change waits for an answer. Finish it first." :
      switchResults[result] || done) + (mode && !clock ? " The router clock is not set yet, so the plan waits." : "");
  } catch {
    if (session !== generation) return;
    restartStatus.textContent = action === 13 ? "The answer was lost. The router may be restarting." :
      "The restart plan could not be read or saved.";
  } finally {
    if (session === generation) restartBusy = restartSave.disabled = restartNow.disabled = false;
  }
}

function reviewRestart() {
  if (restartBusy || !csrf || document.querySelector("dialog")) return;
  const box = document.createElement("dialog");
  box.className = "customer-editor";
  box.id = "restartReview";
  box.setAttribute("aria-label", "Restart the router");
  box.append(node("h2", "Restart the router?"),
    node("p", "Everybody loses internet for a few minutes, also on the personal network. You then have to sign in again."),
    overviewButton("Restart", () => {
      box.close();
      askRestart(13, "00000000", "The router is restarting.");
    }), " ", overviewButton("Cancel", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
}

function closeRestart() {
  restartBusy = restartSave.disabled = restartNow.disabled = false;
  restartBlock.hidden = true;
  restartSeen = restartStatus.textContent = "";
  byId("restartReview")?.close();
}
