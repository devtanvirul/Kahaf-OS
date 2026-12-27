// Packaged billing only. Guest codes of free customers. A new device that
// enters the code on the customer page is registered for that customer.
let guestCodes = null, guestCodesBusy = false;
const guestPaints = new WeakMap();
const guestRule = "4 to 6 letters or numbers. A device that enters it on the customer page is added to this customer.";

// Without 0, 1, I, L and O, which are easy to mix up. The owner may type them.
function newGuestCode() {
  const signs = "ABCDEFGHJKMNPQRSTUVWXYZ23456789", bytes = new Uint8Array(1);
  let code = "";
  while (code.length < 6) {
    crypto.getRandomValues(bytes);
    if (bytes[0] < 248) code += signs[bytes[0] % 31];
  }
  return code;
}

// The same rules as policy/guest_code.c.
function readGuestCode(text) {
  const code = plain(text).replace(/[ -]/g, "").toUpperCase();
  return /^[0-9A-Z]{4,6}$/.test(code) ? code : "";
}

// Returns why it was not saved, or nothing. An empty code removes it.
async function saveGuestCode(owner, code) {
  const session = generation, bytes = [...code].map(sign => sign.charCodeAt(0).toString(16)).join("").padEnd(12, "0");
  let frame;
  try {
    ({frame} = await post("guest-code", {frame:BigInt(owner).toString(16).padStart(16, "0") + bytes}));
  } catch (error) {
    return refused(error) ? error.message : session !== generation ? "You were signed out." : "The answer of the router was lost. Open Customers again to see the code.";
  }
  if (session !== generation) return "You were signed out.";
  if (frame === "02") return "Another customer has this code. Choose a different one.";
  if (frame !== "01") return "Only a customer with monthly fee 0 can have a guest code.";
  if (guestCodes) {
    if (code) guestCodes.set(owner, code);
    else guestCodes.delete(owner);
  }
  paintGuestCodes();
  return "";
}

async function readGuestCodes() {
  const codes = new Map();
  for (let after = 0n, more = 1; more;) {
    const {frame} = await post("guest-codes", {frame:after.toString(16).padStart(16, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{2804}$/.test(frame)) throw new Error("Invalid guest codes");
    const count = parseInt(frame.slice(0, 2), 16);
    more = parseInt(frame.slice(2, 4), 16);
    if (count > 100 || more && !count) throw new Error("Invalid guest codes");
    for (let i = 0; i < count; i++) {
      const at = 4 + 28 * i, id = BigInt("0x" + frame.slice(at, at + 16));
      const code = frame.slice(at + 16, at + 28).match(/../g).map(byte => parseInt(byte, 16)).filter(Boolean).map(byte => String.fromCharCode(byte)).join("");
      if (id <= after || !readGuestCode(code)) throw new Error("Invalid guest codes");
      codes.set(String(id), code);
      after = id;
    }
  }
  return codes;
}

async function loadGuestCodes() {
  if (guestCodesBusy || !csrf) return;
  const session = generation;
  guestCodesBusy = true;
  try {
    const codes = await readGuestCodes();
    if (session === generation) guestCodes = codes;
  } catch { if (session === generation) guestCodes = null; }
  finally { guestCodesBusy = false; }
  if (session === generation) paintGuestCodes();
}

function paintGuestCodes() {
  for (const {el} of records) guestPaints.get(el)?.();
}

{
  const made = card, show = showView, close = closeLive;
  card = function guestCard(...given) {
    const article = made(...given), {row} = records.find(item => item.el === article);
    if (row.fee !== "0") return article;
    const text = node("code", ""), copy = overviewButton("Copy", async () => {
      const code = text.textContent;
      // Without the right to the clipboard the code is selected instead.
      try {
        await navigator.clipboard.writeText(code);
        copy.textContent = "Copied";
      } catch {
        getSelection().selectAllChildren(text);
        copy.textContent = "Selected";
      }
      setTimeout(() => { copy.textContent = "Copy"; }, 2000);
    });
    const change = overviewButton("", () => editGuestCode(row));
    const strip = block("guest-code", block("", node("small", "Guest code"), text), copy, change);
    article.querySelector(".plan").after(strip);
    guestPaints.set(article, () => {
      const code = guestCodes?.get(row.id);
      text.textContent = code || (guestCodes ? "None" : "—");
      copy.hidden = !code;
      change.hidden = !guestCodes;
      change.textContent = code ? "Change" : "Create";
    });
    guestPaints.get(article)();
    return article;
  };
  showView = function showGuestCodes(section) {
    show(section);
    if (section === directory) loadGuestCodes();
  };
  closeLive = () => { close(); guestCodes = null; };
}

// The input and the button for a random code, as both dialogs use them.
function guestInput(code) {
  const label = node("label", "Guest code"), input = document.createElement("input");
  Object.assign(input, {type:"text", value:code, maxLength:12, autocomplete:"off", spellcheck:false});
  input.setAttribute("autocapitalize", "characters");
  const random = overviewButton("New code", () => {
    input.value = newGuestCode();
    input.dispatchEvent(new Event("input", {bubbles:true}));
  });
  label.append(input);
  return {input, random, line:block("guest-line", label, random)};
}

// For a new customer, and in the plan of one that exists. Shown while the
// monthly fee is 0. had is the present code. Without one,
// suggested says if a random one is offered at once.
function guestCodeFields(modal, controls, had = "", suggested = true) {
  const {input, random, line} = guestInput(had || newGuestCode()), check = document.createElement("input"), label = node("label", "");
  const box = block("guest-box", label, line, node("p", guestRule));
  check.type = "checkbox";
  check.checked = Boolean(had) || suggested;
  line.hidden = !check.checked;
  label.append(check, "Give this customer a guest code");
  check.onchange = () => { line.hidden = !check.checked; };
  box.hidden = true;
  controls.push(check, input, random);
  modal.append(box);
  const wanted = () => !box.hidden && check.checked;
  const value = () => wanted() ? readGuestCode(input.value) : "";
  return {show:free => { box.hidden = !free; }, value, changed:() => !box.hidden && value() !== had,
    problem:() => wanted() && !readGuestCode(input.value) ? "Guest code: enter 4 to 6 letters or numbers." : ""};
}

function editGuestCode(row) {
  if (confirming || !csrf) return;
  discardPayment();
  const session = generation, had = guestCodes?.get(row.id) || "", modal = document.createElement("dialog");
  const {input, random, line} = guestInput(had || newGuestCode());
  const info = node("p", ""), save = node("button", "Save code"), remove = overviewButton("Remove code", () => send("")), cancel = overviewButton("Close", closeEditor);
  let busy = false;
  editor = modal;
  modal.className = "customer-editor";
  modal.setAttribute("aria-label", "Guest code");
  info.setAttribute("role", "status");
  save.type = "button";
  save.className = "primary";
  remove.hidden = !had;
  const lock = on => { busy = on; for (const el of [input, random, save, remove, cancel]) el.disabled = on; };
  async function send(code) {
    if (busy) return;
    lock(true);
    info.textContent = "Saving…";
    const problem = await saveGuestCode(row.id, code);
    if (session !== generation || editor !== modal) return;
    lock(false);
    if (problem) info.textContent = problem;
    else {
      closeEditor();
      message.textContent = customerId(row.id) + (code ? " · Guest code " + code + " saved" : " · Guest code removed");
    }
  }
  save.onclick = () => {
    const code = readGuestCode(input.value);
    if (code) send(code);
    else info.textContent = "Enter 4 to 6 letters or numbers.";
  };
  input.onkeydown = event => { if (event.key === "Enter") { event.preventDefault(); save.click(); } };
  input.oninput = () => { info.textContent = ""; };
  modal.oncancel = event => { event.preventDefault(); if (!busy) closeEditor(); };
  modal.append(node("h2", "Guest code · " + customerId(row.id)), line, node("p", guestRule + (had ? " After a change the old code stops working. Devices that joined stay." : "")),
    info, save, remove, cancel);
  document.body.append(modal);
  modal.showModal();
  input.select();
}
