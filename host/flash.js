// Packaged billing only. Writes a new firmware from the panel, without LuCI.
// The router asks for the password again, tests the file with its own tools and
// makes a backup of the records before it writes. See control/firmware.c.
const flashPassword = document.createElement("input"), flashStatus = node("p", ""), flashBar = document.createElement("progress");
const flashSend = overviewButton("Send to the router and test", () => sendFirmware());
let flashBusy = false, flashSerial = 0, flashLoad = null;

{
  const label = node("label", "Panel password");
  Object.assign(flashPassword, {type:"password", autocomplete:"current-password", maxLength:256});
  label.append(flashPassword);
  flashStatus.setAttribute("role", "status");
  Object.assign(flashBar, {max:1, value:0, hidden:true});
  flashBar.setAttribute("aria-label", "Sent to the router");
  flashSend.className = "primary";
  flashBox.append(label, flashSend, flashBar, flashStatus);
  flashBox.hidden = true;
}

function showFlash() {
  flashBox.hidden = !updateGood;
  if (!flashBusy) flashStatus.textContent = "";
}

function closeFlash() {
  flashSerial++;
  flashLoad?.abort();
  flashLoad = null;
  flashBusy = flashSend.disabled = updateFile.disabled = false;
  flashPassword.value = flashStatus.textContent = "";
  flashBar.hidden = flashBox.hidden = true;
  byId("flashReview")?.close();
}

// A wrong password must not end the session, so this does not use post().
async function firmwareCall(bytes) {
  const res = await fetch("/api/firmware", {method:"POST", redirect:"error", cache:"no-store", body:hexBytes(bytes),
    headers:{"Content-Type":"application/octet-stream", "X-Kahaf-CSRF":csrf}});
  if (!res.ok) throw Object.assign(new Error(res.status === 403 ? "Password not accepted, or the session ended." :
    res.status === 429 ? "Too many wrong passwords. Wait a minute and try again. The wait grows up to 16 minutes." :
    res.status === 507 ? "Nothing was written. There is no room for the backup of the records. Delete old data on the Database page first." :
    "The router did not accept this. Start again."), {told:true});
  const {frame} = await res.json();
  if (typeof frame !== "string" || !/^[0-9a-f]{76}$/.test(frame)) throw new Error("Invalid firmware reply");
  return {result:parseInt(frame.slice(0, 2), 16), phase:parseInt(frame.slice(2, 4), 16), size:parseInt(frame.slice(4, 12), 16), sum:frame.slice(12)};
}

// Only XMLHttpRequest tells how much has been sent.
function sendFile(file) {
  return new Promise((resolve, reject) => {
    const load = flashLoad = new XMLHttpRequest();
    load.open("POST", "/api/firmware-file");
    load.setRequestHeader("Content-Type", "application/octet-stream");
    load.setRequestHeader("X-Kahaf-CSRF", csrf);
    load.upload.onprogress = event => {
      if (!event.lengthComputable) return;
      flashBar.value = event.loaded / event.total;
      flashStatus.textContent = "Sending the file: " + Math.floor(flashBar.value * 100) + " %";
    };
    load.onload = () => load.status === 200 ? resolve() : reject(new Error());
    load.onerror = load.onabort = () => reject(new Error());
    load.send(file);
  });
}

const flashAbsent = "The settings helper of the router does not answer. It belongs to the switch \"System page\" in LuCI, Services, Kahaf OS.";

async function sendFirmware() {
  const good = updateGood;
  if (flashBusy || !good || !csrf) return;
  if (!flashPassword.value) { flashStatus.textContent = "Type the panel password first."; flashPassword.focus(); return; }
  const serial = ++flashSerial, alive = () => serial === flashSerial;
  flashBusy = flashSend.disabled = updateFile.disabled = true;
  flashStatus.textContent = "Checking the password…";
  let step = "The router did not answer. Nothing was written.";
  try {
    let state = await firmwareCall([1, ...new TextEncoder().encode(flashPassword.value)]);
    flashPassword.value = "";
    if (!alive()) return;
    if (state.result === 6) throw Object.assign(new Error(flashAbsent), {told:true});
    if (state.phase === 2) throw Object.assign(new Error("The router is writing a firmware already."), {told:true});
    flashBar.value = 0;
    flashBar.hidden = false;
    step = "The file did not arrive completely. Nothing was written. Come closer to the router and try again.";
    keepStay();
    await sendFile(good.file);
    if (!alive()) return;
    keepStay();
    flashStatus.textContent = "The router tests the file…";
    step = "The router did not answer. Nothing was written.";
    state = await firmwareCall([3]);
    if (!alive()) return;
    if (state.result === 1) throw Object.assign(new Error("The router says that this file is not for it. Nothing was written."), {told:true});
    if (state.result || state.phase !== 1 || state.size !== good.file.size || state.sum !== good.sum)
      throw Object.assign(new Error("The file is not the same on the router. Nothing was written. Try again."), {told:true});
    flashStatus.textContent = "The router tested the file. It is in order.";
    reviewFlash(good, alive);
  } catch (error) {
    if (alive()) flashStatus.textContent = error.told ? error.message : step;
  } finally {
    if (alive()) {
      flashBar.hidden = true;
      flashBusy = flashSend.disabled = updateFile.disabled = false;
    }
  }
}

const olderThan = (a, b) => {
  const x = a.split(".").map(Number), y = b.split(/[.-]/).map(Number), i = x.findIndex((n, k) => n !== y[k]);
  return i >= 0 && x[i] < y[i];
};

function reviewFlash(good, alive) {
  const box = document.createElement("dialog"), info = node("p", ""), older = olderThan(good.version, kahafVersion);
  box.className = "customer-editor";
  box.id = "flashReview";
  box.setAttribute("aria-label", "Write the firmware");
  info.setAttribute("role", "status");
  const yes = overviewButton("Write now", async () => {
    yes.disabled = no.disabled = true;
    info.textContent = "Saving a backup of the records…";
    try {
      const state = await firmwareCall([4, ...good.sum.match(/../g).map(h => parseInt(h, 16))]);
      if (state.result === 3) throw Object.assign(new Error("A network change waits for an answer. Keep it or undo it first."), {told:true});
      if (state.result || state.phase !== 2) throw Object.assign(new Error("The router did not begin. Nothing was written."), {told:true});
      info.textContent = "The router writes the firmware now. Leave the power on for five minutes. This page tells you when it answers again.";
      no.hidden = yes.hidden = true;
      waitFlash(info, box);
    } catch (error) {
      if (!alive()) return;
      info.textContent = error.told ? error.message : "The answer was lost. Leave the power on for five minutes, then look at the version here.";
      no.disabled = false;
    }
  });
  const no = overviewButton("Cancel", () => { firmwareCall([5]).catch(() => {}); box.close(); });
  yes.className = "primary";
  box.oncancel = event => { if (yes.hidden || no.disabled) event.preventDefault(); };
  box.append(node("h2", "Write Kahaf OS " + good.version + "?"),
    node("p", "Installed now: " + kahafVersion + ". Customers, payments and settings stay, and the router saves a backup of the records first."),
    ...(older ? [node("p", "This is an older version than the installed one. It may not know newer records.")] : []),
    node("p", "Everybody is without internet for about five minutes. A power cut in this time can make the router unusable. Download a backup before you go on."),
    info, block("actions", yes, no));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
}

// The page of the new version says nothing without a sign-in, so load it again.
function waitFlash(info, box) {
  const from = Date.now();
  let gone = false;
  const look = async () => {
    if (!box.open) return;
    let up = false;
    try { up = (await fetch("/", {cache:"no-store", signal:AbortSignal.timeout(4000)})).ok; } catch { gone = true; }
    if (up && gone) {
      info.textContent = "The router answers again. Loading the panel…";
      setTimeout(() => location.reload(), 3000);
      return;
    }
    if (up && Date.now() - from > 90000) {
      info.textContent = "The router still runs the old version and wrote nothing. Try again, or restart the router first.";
      const close = overviewButton("Close", () => box.close());
      info.after(close);
      return;
    }
    if (Date.now() - from > 600000) info.textContent = "The router has not answered for ten minutes. Leave the power on, then open the panel again. If it stays silent, see \"Way back\" in docs/IMAGE.md.";
    setTimeout(look, 5000);
  };
  setTimeout(look, 5000);
}
