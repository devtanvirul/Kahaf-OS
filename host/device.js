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

const enterDevice = enter;
enter = function enterOnDevice(token) {
  const shown = enterDevice(token), wanted = deviceWanted;
  deviceWanted = null;
  if (wanted) post("stay", {frame:"01"}).then(() => markDevice(true)).catch(() => markDevice(false));
  else if (wanted === false && deviceKept()) {
    markDevice(false);
    post("stay", {frame:"00"}).catch(() => {});
  }
  return shown;
};

// The sign-in of this tab comes first.
const resumeTab = resumeStay;
resumeStay = async () => {
  await resumeTab();
  await resumeDevice();
};

// A phone that was locked for a while. Two devices do not take the session from
// each other all the time, because this needs somebody who looks at the page.
document.addEventListener("visibilitychange", async () => {
  if (document.visibilityState !== "visible" || !deviceKept()) return;
  if (csrf && stayUntil && Date.now() >= stayUntil) await endStay();
  resumeDevice();
});

showDevice();
