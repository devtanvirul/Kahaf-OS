"use strict";
const el = id => document.getElementById(id);
const form = el("setup"), next = el("next");
let mode, step = 0;

function show(n, title, hint, action) {
  step = n;
  el("progress").textContent = n ? "Step " + n + " of 3" : "Secure connection";
  el("heading").textContent = title;
  el("hint").textContent = hint;
  el("error").textContent = "";
  el("claim").hidden = n !== 1;
  el("choose").hidden = n !== 2;
  next.disabled = !action;
  next.hidden = !action;
  next.textContent = action || "";
  el("heading").focus();
}

function begin() {
  form.reset();
  show(1, mode === "setup" ? "Set up the owner account" : "Reset the owner password",
    "Enter the 32 characters from the Kahaf OS page in LuCI. You choose the new password in the next step. The code works for five minutes.",
    "Continue");
}

function stop() {
  form.reset();
  show(0, "Please check", "The result of this request is not known. Do not use the same code again. Try to sign in, or get a new code.", "Open the sign-in page");
}

form.onsubmit = async event => {
  event.preventDefault();
  if (next.disabled) return;
  if (!step || step === 3) {
    next.disabled = true;
    try {
      const res = await fetch("/", {cache:"no-store", credentials:"omit", redirect:"error"});
      if (res.ok && (await res.text()).includes('id="login"')) return location.replace("/");
    } catch { /* The private listener may still be handing off to the admin service. */ }
    next.disabled = false;
    el("error").textContent = "The sign-in page is not running yet. If the panel is switched on, try again in a moment.";
    return;
  }
  if (step === 1) {
    if (!/^[a-f0-9]{32}$/.test(el("code").value)) {
      el("error").textContent = "Enter 32 characters. Only 0–9 and a–f are used.";
      return;
    }
    show(2, "Choose a new password",
      "Use 6 to 256 characters, digits are fine. " + (mode === "setup" ?
      "The code is checked and the owner account is created." :
      "The code is checked and the old password is replaced. Customers and payments stay as they are."),
      mode === "setup" ? "Create account" : "Change password");
    el("password").focus();
    return;
  }
  const body = new TextEncoder().encode(el("password").value);
  if (body.length < 6 || body.length > 256 || body.includes(0)) {
    el("error").textContent = "The password must have 6 to 256 characters. Some characters count more than once.";
    return;
  }
  if (el("password").value !== el("confirm").value) {
    el("error").textContent = "The two passwords are not the same.";
    return;
  }
  next.disabled = true;
  try {
    const headers = {"Content-Type":"application/octet-stream", "X-Kahaf-Code":el("code").value};
    form.reset();
    const res = await fetch("/api/" + mode, {method:"POST", body, headers,
      credentials:"omit", cache:"no-store", redirect:"error"});
    if (res.status === 403) {
      begin();
      el("error").textContent = "This code is not correct. After five wrong tries the window closes.";
    } else if (res.status === 201) {
      show(3, mode === "setup" ? "The account is ready" : "The password is changed",
        "Sign in with it as soon as the panel is running.",
        "Open the sign-in page");
    } else if (res.status === 410) {
      show(0, "This code no longer works", "The time or the number of tries is used up. Get a new code and start again.", "Open the sign-in page");
    } else stop();
  } catch { stop(); }
  finally { body.fill(0); }
};
window.addEventListener("pagehide", () => form.reset());
fetch("/mode", {cache:"no-store", credentials:"omit", redirect:"error"})
  .then(r => r.text()).then(value => {
    if (value !== "setup" && value !== "recover") return stop();
    mode = value;
    begin();
  }).catch(stop);
