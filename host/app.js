"use strict";
const byId = id => document.getElementById(id);
const login = byId("login"), cards = byId("cards"), more = byId("more");
const exit = byId("exit"), message = byId("message");
let csrf = "", timer, cursor = "0", generation = 0;

function clearSession(text = "") {
  generation++;
  clearTimeout(timer);
  csrf = "";
  cursor = "0";
  cards.replaceChildren();
  login.reset();
  login.hidden = false;
  exit.hidden = byId("directory").hidden = true;
  message.textContent = text;
}

async function post(route, data) {
  const native = typeof panelBody === "function";
  const headers = {"Content-Type":native ? "application/octet-stream" : "application/json"};
  if (csrf) headers["X-Kahaf-CSRF"] = csrf;
  const current = generation;
  const res = await fetch("/api/" + route, {
    method:"POST", headers, body:native ? panelBody(route, data) : JSON.stringify(data), redirect:"error", cache:"no-store"
  });
  const result = await res.json();
  if (current !== generation) throw new Error("Session changed");
  if (res.status === 503) {
    clearSession();
    throw new Error("Admin service unavailable. Please sign in when it returns.");
  }
  if (res.status === 403 && csrf) clearSession();
  if (!res.ok) throw new Error(res.status === 429 ? "Try again in one minute." :
    res.status === 403 ? "Please sign in again." : "Could not load data.");
  return result;
}

function node(tag, text) {
  const el = document.createElement(tag);
  el.textContent = text;
  return el;
}

function card(row) {
  const el = document.createElement("article");
  const date = row.end.replace(/(....)(..)(..)/, "$3/$2/$1");
  el.append(node("small", "#" + row.id + " · " + row.state),
    node("h2", row.name || "Unnamed customer"));
  if (row.phone) el.append(node("p", row.phone));
  el.append(node("p", row.fee === "0" ? "Free" : "৳" + row.fee + " / month · Paid through " + date));
  const button = node("button", "Devices · " + row.devices + " / " + row.cap);
  const list = document.createElement("div");
  button.disabled = !Number(row.devices);
  let after = "0";
  button.onclick = async () => {
    button.disabled = true;
    try {
      for (let n = 0; n < 10; n++) {
        const d = await post("devices", {owner:row.id, after});
        if (!d) { button.hidden = true; break; }
        list.append(node("code", d.mac.match(/../g).join(":")));
        after = d.id;
        button.textContent = "More devices";
      }
    } catch (e) { message.textContent = e.message; }
    finally { button.disabled = false; }
  };
  el.append(list, button);
  return el;
}

more.onclick = async () => {
  more.disabled = true;
  try {
    for (let n = 0; n < 9; n++) {
      const row = await post("customers", {after:cursor});
      if (!row) {
        more.hidden = true;
        if (!cards.childElementCount) message.textContent = "No customers yet.";
        break;
      }
      cards.append(card(row));
      cursor = row.id;
    }
  } catch (e) { message.textContent = e.message; }
  finally { more.disabled = false; }
};

login.onsubmit = async e => {
  e.preventDefault();
  const submit = login.querySelector("button");
  submit.disabled = true;
  try {
    const result = await post("login", {password:byId("password").value});
    message.textContent = "";
    csrf = result.csrf;
    timer = setTimeout(() => clearSession("Session expired."), 900000);
    login.hidden = true;
    exit.hidden = more.hidden = byId("directory").hidden = false;
    await more.onclick();
  } catch (e) { message.textContent = e.message; }
  finally { login.reset(); submit.disabled = false; }
};

exit.onclick = async () => {
  try { await post("logout", {}); clearSession(); }
  catch { clearSession("Could not confirm server logout. Close this browser session."); }
};
window.addEventListener("pagehide", () => clearSession());
