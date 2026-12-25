// Stay signed in after a reload of this tab. The tab keeps only the page's half
// of the sign-in. It opens nothing without the cookie, which no script can
// read. Both end on sign-out, and after half an hour without a key or a touch.
// Below it, the choice to stay signed in on this device for longer.
const stayKey = "kahaf.session", stayFor = 30 * 60000;
let stayUntil = 0;

function forgetStay() {
  stayUntil = 0;
  try { sessionStorage.removeItem(stayKey); } catch { /* Storage can be blocked. */ }
}

function keepStay() {
  stayUntil = Date.now() + stayFor;
  clearTimeout(timer);
  timer = setTimeout(endStay, stayFor);
  try { sessionStorage.setItem(stayKey, JSON.stringify({csrf, until:stayUntil})); } catch { /* A reload asks again. */ }
}

// Refreshes of the page itself do not count as use, so tell the router too.
function endStay() {
  const told = post("logout", {}).catch(() => {});
  clearSession("Session expired.");
  return told;
}

// A device that the owner trusts opens a new session without the password, for
// 30 days after its last use. The key is a cookie that no script can read, so
// the page only remembers that there is one. Signing out deletes it, and a new
// admin password ends it on every device.
const deviceKey = "kahaf.device";
let deviceWanted = null, deviceBusy = false;
const deviceBox = document.createElement("input"), deviceButton = document.createElement("button");
{
  const label = document.createElement("label");
  label.className = "stay";
  deviceBox.type = "checkbox";
  label.append(deviceBox, node("span", "Stay signed in on this device"));
  const hint = node("small", "No password for 30 days after the last use. Only on your own phone or computer.");
  hint.className = "stay-hint";
  login.querySelector("button").before(label, hint);
  deviceButton.type = "button";
  deviceButton.textContent = "Continue without password";
  deviceButton.onclick = () => resumeDevice();
  login.append(deviceButton);
}

function deviceKept() {
  try { return localStorage.getItem(deviceKey) === "1"; } catch { return false; }
}

function markDevice(on) {
  try {
    if (on) localStorage.setItem(deviceKey, "1");
    else localStorage.removeItem(deviceKey);
  } catch { /* Then the password is asked for as before. */ }
  showDevice();
}

function showDevice() {
  deviceBox.checked = deviceBox.defaultChecked = deviceKept();
  deviceButton.hidden = !deviceKept();
}

async function resumeDevice() {
  if (csrf || deviceBusy || !deviceKept()) return;
  deviceBusy = deviceButton.disabled = true;
  const session = generation;
  try {
    const result = await post("resume", {frame:"01"});
    if (session !== generation || csrf) return;
    deviceWanted = null;
    enter(result.csrf).catch(error => { message.textContent = error.message; });
  } catch (error) {
    if (session !== generation) return;
    if (error.status === 403) {
      markDevice(false);
      message.textContent = "Please sign in with the password again.";
    } else message.textContent = error.status === 409 ?
      "The router clock is not set yet. Try again in a minute, or use the password." : error.message;
  } finally { deviceBusy = deviceButton.disabled = false; }
}

login.addEventListener("submit", () => { deviceWanted = deviceBox.checked; }, true);
const exitOnce = exit.onclick;
exit.onclick = async () => {
  if (deviceKept()) {
    markDevice(false);
    await post("stay", {frame:"00"}).catch(() => {});
  }
  return exitOnce();
};
showDevice();

for (const name of ["pointerdown", "keydown"]) addEventListener(name, () => {
  if (!csrf || !stayUntil) return;
  if (Date.now() >= stayUntil) endStay(); // The device slept meanwhile.
  else if (stayUntil - Date.now() < stayFor - 10000) keepStay();
}, true);

const enterOnce = enter;
enter = function enterAndStay(token) {
  const shown = enterOnce(token), wanted = deviceWanted;
  keepStay();
  deviceWanted = null;
  if (wanted) post("stay", {frame:"01"}).then(() => markDevice(true)).catch(() => markDevice(false));
  else if (wanted === false && deviceKept()) {
    markDevice(false);
    post("stay", {frame:"00"}).catch(() => {});
  }
  return shown;
};

const clearOnce = clearSession;
clearSession = function clearAndForget(text) {
  forgetStay();
  clearOnce(text);
};

async function resumeStay() {
  let kept;
  try { kept = JSON.parse(sessionStorage.getItem(stayKey)); } catch { /* As if there was none. */ }
  if (csrf) return;
  if (kept) await resumeTab(kept);
  await resumeDevice();
}

function resumeTab(kept) {
  const left = kept.until - Date.now();
  if (!/^[0-9a-f]{64}$/.test(kept.csrf) || !(left <= stayFor)) forgetStay();
  else if (left <= 0) clearSession("Session expired.");
  else return enter(kept.csrf).catch(error => { message.textContent = error.message; });
}

// A page that is left shows nothing any more, but its tab may come back.
leavePage = () => clearOnce("");
// A phone that was locked for a while. Two devices do not take the session from
// each other all the time, because this needs somebody who looks at the page.
document.addEventListener("visibilitychange", async () => {
  if (document.visibilityState !== "visible" || !deviceKept()) return;
  if (csrf && stayUntil && Date.now() >= stayUntil) await endStay();
  resumeDevice();
});
addEventListener("pageshow", event => { if (event.persisted) resumeStay(); });
document.addEventListener("DOMContentLoaded", resumeStay);
