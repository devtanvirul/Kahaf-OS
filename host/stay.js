// Stay signed in after a reload of this tab. The tab keeps only the page's half
// of the sign-in. It opens nothing without the cookie, which no script can
// read. Both end on sign-out, and after half an hour without a key or a touch.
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

for (const name of ["pointerdown", "keydown"]) addEventListener(name, () => {
  if (!csrf || !stayUntil) return;
  if (Date.now() >= stayUntil) endStay(); // The device slept meanwhile.
  else if (stayUntil - Date.now() < stayFor - 10000) keepStay();
}, true);

const enterOnce = enter;
enter = function enterAndStay(token) {
  const shown = enterOnce(token);
  keepStay();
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
  if (csrf || !kept) return;
  const left = kept.until - Date.now();
  if (!/^[0-9a-f]{64}$/.test(kept.csrf) || !(left <= stayFor)) forgetStay();
  else if (left <= 0) clearSession("Session expired.");
  else await enter(kept.csrf).catch(error => { message.textContent = error.message; });
}

// A page that is left shows nothing any more, but its tab may come back.
leavePage = () => clearOnce("");
addEventListener("pageshow", event => { if (event.persisted) resumeStay(); });
document.addEventListener("DOMContentLoaded", () => resumeStay());
