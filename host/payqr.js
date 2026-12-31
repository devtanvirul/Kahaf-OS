// Packaged billing only. The payment QR on the customer pages, and the apps
// that stay reachable once a plan has ended. The layout of the settings is the
// one of policy/payqr.c.
const payQrSizes = {name:120, bits:1177, hosts:300, all:1602};
const payQrView = document.createElement("section");
let payQr = null, payQrDraft = null, payQrBusy = false;

function payQrDecode(frame) {
  if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid payment QR");
  const bytes = Uint8Array.from(frame.match(/../g), h => parseInt(h, 16)).subarray(0, payQrSizes.all), side = bytes[4];
  if (side && (side < 21 || side > 97 || side % 4 !== 1)) throw new Error("Invalid payment QR");
  const words = (at, size) => new TextDecoder("utf-8", {fatal:true}).decode(bytes.subarray(at, at + size)).replace(/\0+$/, "");
  const bits = 5 + payQrSizes.name, modules = Array.from({length:side}, (_, y) => Array.from({length:side}, (_, x) => {
    const i = y * side + x;
    return bytes[bits + (i >> 3)] >> 7 - i % 8 & 1;
  }));
  return {shown:bytes[0], open:bytes[1], pace:bytes[2] << 8 | bytes[3], modules, name:words(5, payQrSizes.name), hosts:words(bits + payQrSizes.bits, payQrSizes.hosts)};
}

function payQrEncode(qr) {
  const bytes = new Uint8Array(payQrSizes.all), encoder = new TextEncoder(), bits = 5 + payQrSizes.name;
  bytes.set([qr.shown, qr.open, qr.pace >> 8, qr.pace & 255, qr.modules.length]);
  bytes.set(encoder.encode(qr.name), 5);
  qr.modules.flat().forEach((dark, i) => { bytes[bits + (i >> 3)] |= dark << 7 - i % 8; });
  bytes.set(encoder.encode(qr.hosts), bits + payQrSizes.bits);
  return bytes;
}

async function readPayQr() {
  const session = generation, qr = payQrDecode((await post("payqr", {frame:"01"})).frame);
  if (session === generation) payQr = qr;
  return qr;
}

async function writePayQr(qr) {
  const bytes = payQrEncode(qr), part = 110;
  for (let at = 0; at < bytes.length; at += part) {
    const last = at + part >= bytes.length;
    const {frame} = await post("payqr-save", {frame:at.toString(16).padStart(4, "0") + (last ? "01" : "00") + hexBytes(bytes.subarray(at, at + part))});
    if (frame !== "01") throw new Error("Not saved");
  }
}

// The rows of dark modules as lines, like policy/portal_page.c.
function payQrArt(modules) {
  const size = modules.length + 8;
  let path = "";
  modules.forEach((row, y) => {
    for (let x = 0; x < row.length; x++) {
      const from = x;
      while (row[x]) x++;
      if (x > from) path += "M" + from + " " + y + ".5h" + (x - from);
    }
  });
  return drawing("svg", {class:"qr", viewBox:"-4 -4 " + size + " " + size, role:"img", "aria-label":"Payment QR"}, drawing("path", {d:path}));
}

// The rules of hosts_valid in policy/payqr.c. Returns the names or a reason.
function readHosts(text) {
  const names = [...new Set(plain(text).toLowerCase().split(/[\s,;]+/).filter(Boolean).map(name => name.replace(/^https?:\/\//, "").replace(/[/?#].*$/, "")))];
  const wrong = names.find(name => name.length < 4 || name.length > 253 || !/^([a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z0-9-]*[a-z][a-z0-9-]*$/.test(name) || /-$|\.-|[^.]{64}/.test(name));
  if (wrong !== undefined) return {problem:"Extra addresses: \"" + wrong.slice(0, 60) + "\" is no website name such as bank.example.com."};
  const hosts = names.join("\n");
  return names.length > 16 || hosts.length > payQrSizes.hosts ? {problem:"Extra addresses: at most 16 names with 300 letters together."} : {hosts};
}

{
  const checkbox = (text, className) => {
    const input = document.createElement("input");
    input.type = "checkbox";
    if (className) {
      input.className = className;
      input.setAttribute("role", "switch");
      input.setAttribute("aria-label", text);
    }
    return input;
  };
  const labelled = (text, input) => { const label = node("label", ""); label.append(input, text); return label; };
  const status = () => { const el = node("p", ""); el.setAttribute("role", "status"); return el; };
  const hint = text => { const el = node("p", text); el.className = "hint"; return el; };

  // The code itself.
  const on = checkbox("Bangla QR", "toggle"), picture = block("qr-picture"), file = document.createElement("input"), name = document.createElement("input");
  const choose = overviewButton("Choose image", () => file.click()), remove = overviewButton("Remove", () => take([], ""));
  const grace = checkbox(), ended = checkbox(), codeInfo = status(), codeSave = overviewButton("Save", () => save("code"));
  const nameLabel = node("label", "Name shown under the QR"), codeText = block("", node("b", "QR image"), node("small", "PNG or JPG from your bKash, Nagad or bank app."), choose, remove);
  Object.assign(file, {type:"file", accept:"image/png,image/jpeg,image/webp", hidden:true});
  Object.assign(name, {type:"text", maxLength:40, autocomplete:"off"});
  file.setAttribute("aria-label", "QR image");
  nameLabel.append(name);
  // Beside each Save: what customers have now, and whether this page differs.
  const codeState = chip("", "plain"), openState = chip("", "plain"), shownName = node("strong", "");
  remove.classList.add("remove");
  codeSave.className = "primary";
  const showTo = block("choices", labelled("Customers in the grace period", grace), labelled("Customers whose plan has ended", ended));
  showTo.setAttribute("role", "group");
  showTo.setAttribute("aria-label", "Show it to");
  const preview = overviewButton("Preview", () => {
    portalKind = portalKinds.indexOf(!ended.checked && grace.checked ? "Grace" : "Expired");
    showView(portalView);
    showPortal();
  });
  const codeCard = block("panel payqr", block("panel-head", node("h2", "Bangla QR"), on), node("p", "Customers scan it on the billing portal and send the bill."),
    block("qr-upload", block("qr-ticket", picture, shownName), block("", codeText, nameLabel, node("h3", "Show it to"), showTo)), file, codeInfo, block("actions save-row", codeSave, preview, codeState));

  // What stays open.
  const open = checkbox("Open after expiry", "toggle"), speed = document.createElement("select"), hosts = document.createElement("textarea");
  const openInfo = status(), openSave = overviewButton("Save", () => save("open"));
  const apps = [["bKash", "Website and app", "b", "good", 2], ["Nagad", "Website and app", "N", "warn", 4], ["WhatsApp text", "No photos, voice notes or calls", "W", "good", 8]].map(([title, small, letter, color, bit]) => {
    const input = checkbox(title, "toggle"), badge = node("i", letter), text = node("span", title);
    badge.className = "badge " + color;
    badge.setAttribute("aria-hidden", "true");
    text.append(node("small", small));
    return {bit, input, row:block("app-row", badge, text, input)};
  });
  for (const pace of [64, 128, 256, 512]) speed.add(new Option(pace + " kbps", pace));
  const speedLabel = node("label", "Speed for each device"), hostsLabel = node("label", "Extra addresses (optional)");
  speedLabel.className = "app-speed";
  speedLabel.append(speed);
  Object.assign(hosts, {rows:2, maxLength:1000, autocapitalize:"off", spellcheck:false, placeholder:"bank.example.com"});
  hostsLabel.append(hosts);
  openSave.className = "primary";
  const openCard = block("panel payqr", block("panel-head", node("h2", "Open after expiry"), open),
    node("p", "Only for registered customers whose plan has ended. Everything else stays closed."), ...apps.map(app => app.row), speedLabel, hostsLabel,
    hint("One website name in each line, for example of a bank app. An app that does not load may need more names."),
    hint("In the grace period the whole internet still works, so nothing has to be opened there."), openInfo, block("actions save-row", openSave, openState));

  const pageInfo = status(), columns = block("overview-columns", codeCard, openCard);
  payQrView.id = "payqr";
  payQrView.hidden = true;
  payQrView.append(pageHead(payQrView, "Bangla QR", node("p", "Let customers pay from the billing portal. You confirm each payment.")), pageInfo, columns);
  portalView.before(payQrView);

  const lock = state => {
    payQrBusy = state;
    for (const field of payQrView.querySelectorAll("input,select,textarea,button")) field.disabled = state;
    if (!state) paint();
  };
  // Only what depends on other fields.
  function paint() {
    const has = Boolean(payQrDraft?.modules.length);
    picture.replaceChildren(has ? payQrArt(payQrDraft.modules) : node("span", "No QR yet"));
    choose.textContent = has ? "Replace image" : "Choose image";
    remove.hidden = !has;
    for (const {input} of apps) input.disabled = !open.checked;
    speed.disabled = hosts.disabled = !open.checked;
    paintState();
  }
  // The settings of one card as they would be saved.
  const codeDraft = () => ({shown:(on.checked ? 1 : 0) | (grace.checked ? 2 : 0) | (ended.checked ? 4 : 0), modules:payQrDraft.modules, name:name.value.trim()});
  const openDraft = () => ({open:(open.checked ? 1 : 0) | apps.reduce((sum, {bit, input}) => sum | (input.checked ? bit : 0), 0), pace:Number(speed.value)});
  function paintState() {
    shownName.textContent = name.value.trim();
    if (!payQr || !payQrDraft) return;
    const say = (el, changed, live, text) => { el.className = "chip " + (changed ? "warn" : live ? "good" : "plain"); el.textContent = changed ? "Not saved yet" : text; };
    const code = codeDraft(), after = openDraft(), fresh = !payQr.shown && !payQr.modules.length;
    const people = [payQr.shown & 2 && "grace", payQr.shown & 4 && "ended"].filter(Boolean).join(" and ");
    say(codeState, code.modules !== payQr.modules || code.name !== payQr.name || (code.shown !== payQr.shown && !(fresh && !on.checked)), payQr.shown & 1, payQr.shown & 1 ? "Saved: shown to " + people : "Saved: not on the portal");
    say(openState, (payQr.open || open.checked) && (after.open !== payQr.open || after.pace !== payQr.pace || hosts.value.trim() !== payQr.hosts), payQr.open & 1,
      payQr.open & 1 ? "Saved: open after expiry" : "Saved: nothing stays open");
  }
  function take(modules, owner) {
    if (payQrBusy || !payQrDraft) return;
    payQrDraft.modules = modules;
    on.checked = modules.length > 0;
    if (!modules.length || owner) name.value = owner.slice(0, 40);
    if (!modules.length) codeInfo.textContent = "Press Save to remove the QR from the portal.";
    paint();
  }
  function fill(qr) {
    payQrDraft = {modules:qr.modules};
    on.checked = Boolean(qr.shown & 1);
    grace.checked = Boolean(qr.shown & 2);
    ended.checked = Boolean(qr.shown & 4);
    // A first QR is for both.
    if (!qr.shown && !qr.modules.length) grace.checked = ended.checked = true;
    name.value = qr.name;
    open.checked = Boolean(qr.open & 1);
    for (const {bit, input} of apps) input.checked = Boolean(qr.open & bit) || !qr.open;
    speed.value = String(qr.pace);
    hosts.value = qr.hosts;
    codeInfo.textContent = openInfo.textContent = "";
  }

  file.onchange = async () => {
    const one = file.files[0], session = generation;
    file.value = "";
    if (!one || payQrBusy) return;
    lock(true);
    codeInfo.textContent = "Reading the picture…";
    let text, result = null, about = null;
    try {
      if (one.size > 25e6) throw new Error("This picture is larger than 25 MB.");
      result = await qrPicture(one);
      about = banglaQr(result.text);
      text = !about ? "This is a QR code, but not a Bangla QR for payments. Check the picture before you save." :
        about.amount ? "This QR has a fixed amount of " + about.amount + ". Use one without an amount, because bills differ." :
        "Bangla QR read" + (about.name ? ": " + about.name : "") + ". Press Save.";
    } catch (error) { text = error.message; }
    if (session !== generation) return;
    lock(false);
    if (result) take(result.modules, about?.name || "");
    codeInfo.textContent = text;
  };
  on.onchange = () => {
    if (!on.checked || payQrDraft.modules.length) return;
    on.checked = false;
    codeInfo.textContent = "Choose the QR image first.";
  };
  open.onchange = paint;

  // Each card saves its own part and leaves the other as the router has it.
  async function save(part) {
    if (payQrBusy || !csrf || !payQr) return;
    const info = part === "code" ? codeInfo : openInfo, session = generation, next = {...payQr};
    if (part === "code") {
      Object.assign(next, codeDraft());
      const problem = on.checked && !grace.checked && !ended.checked ? "Choose who sees the QR." : on.checked && !next.name ? "Write the name of the QR account. Customers compare it before they pay." : "";
      if (problem) { info.textContent = problem; return; }
    } else {
      const read = readHosts(hosts.value);
      if (read.problem) { info.textContent = read.problem; return; }
      Object.assign(next, openDraft(), {hosts:read.hosts});
      if (open.checked && next.open === 1 && !next.hosts) { info.textContent = "Choose what stays open, or switch it off."; return; }
    }
    lock(true);
    info.textContent = "Saving…";
    let text;
    try {
      await writePayQr(next);
      payQr = next;
      if (part === "open") hosts.value = next.hosts;
      text = part === "code" ? next.shown & 1 ? "Saved. Customers see it at once." : "Saved. The portal shows no QR." :
        next.open & 1 ? "Saved. It works within a minute, while Access by plan is on." : "Saved. Nothing stays open after expiry.";
    } catch (error) {
      text = refused(error) || error.status === 400 ? "Not saved. " + (refused(error) ? error.message : "The router did not accept it.") : "The answer of the router was lost. Open this page again to see what is saved.";
    }
    if (session !== generation) return;
    lock(false);
    info.textContent = text;
  }

  async function openPayQr() {
    if (payQrBusy || !csrf) return;
    const session = generation;
    columns.hidden = true;
    pageInfo.textContent = "Reading…";
    lock(true);
    let qr = null;
    try { qr = await readPayQr(); } catch { /* shown below */ }
    if (session !== generation) return;
    if (qr) fill(qr);
    lock(false);
    columns.hidden = !qr;
    pageInfo.textContent = qr ? "" : "The settings could not be read. Open this page again.";
  }
  payQrView.addEventListener("input", paintState);
  payQrView.addEventListener("change", paintState);
  addView("Bangla QR", payQrView, openPayQr, "qr", "Workspace");

  const close = closeLive;
  closeLive = () => {
    close();
    payQr = payQrDraft = null;
    payQrBusy = false;
    columns.hidden = true;
    pageInfo.textContent = "";
    fill({shown:0, open:0, pace:128, modules:[], name:"", hosts:""});
    payQrDraft = null;
    picture.replaceChildren();
  };
}
