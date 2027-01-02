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

const sessionsPanel=block("panel");

// Only the page proof travels between same-origin tabs. The HttpOnly session
// cookie is still needed, and never leaves the browser.
{
  let sharing=false, bus;
  try { bus=new BroadcastChannel("kahaf.tabs"); } catch { /* Single tab. */ }
  const status=node("small","");
  const enable=overviewButton("Allow simultaneous sessions",async()=>{
    try {
      const {frame}=await post("sessions",{frame:"01"});
      if (frame!=="01") throw new Error();
      sharing=true;
      status.textContent="Up to four sessions until restart or global sign-out. New tabs can share this sign-in.";
    } catch { status.textContent="Could not enable simultaneous sessions."; }
  });
  const revoke=overviewButton("Sign out everywhere",async()=>{
    if (!confirm("Sign out all admin browsers and forget all trusted devices?")) return;
    try {
      await post("sessions",{frame:"02"});
      markDevice(false);
      bus?.postMessage("end");
      clearSession("Signed out on all devices.");
    } catch { message.textContent="Global sign-out could not be verified."; }
  });
  const count=overviewButton("Count active sessions",async()=>{
    try {
      const {frame}=await post("sessions",{frame:"03"}), n=parseInt(frame,16);
      if (!/^0[1-4]$/.test(frame)) throw new Error();
      status.textContent=n===1 ? "Only this browser is signed in." : n+" browsers are signed in now.";
    } catch { status.textContent="Could not read the sessions."; }
  });
  sessionsPanel.append(cardTop("lock","plain",node("h3","Browser sessions")),node("p","Who is signed in to this panel. “Sign out everywhere” ends every browser, this one too, and forgets all trusted devices."),block("actions",count,enable,revoke),status);
  byId("billing").append(sessionsPanel);
  const clear=clearSession;
  clearSession=function clearSharing(text) {
    sharing=false;
    status.textContent="";
    clear(text);
  };
  if (bus) {
    let waiting=null;
    bus.onmessage=({data})=>{
      if (data==="end") { markDevice(false); clearSession(); }
      else if (data==="join" && sharing && csrf && stayUntil>Date.now()) bus.postMessage({proof:csrf});
      else if (waiting && !csrf && /^[a-f0-9]{64}$/.test(data?.proof)) waiting(data.proof);
    };
    const resume=resumeStay;
    resumeStay=async()=>{
      if (!csrf) {
        const proof=await new Promise(resolve=>{
          waiting=resolve;
          bus.postMessage("join");
          setTimeout(resolve,120);
        });
        waiting=null;
        if (proof && !csrf) {
          sharing=true;
          await enter(proof).catch(error=>{message.textContent=error.message;});
          return;
        }
      }
      return resume();
    };
  }
}
