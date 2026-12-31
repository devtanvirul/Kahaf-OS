// Packaged billing only. All entries of the ledger, corrected details of a
// receipt, a receipt to print, and what the owner writes down about a customer:
// group, area, access point, connection and a note. See policy/extra.h.

// A page listing the newest first. what: 0 payments, 1 all entries, 2 profiles and devices.
async function readBook({first, last, owner = "0", what = 0}, most = 40) {
  const rows = [];
  let day = 0, id = 0n, rev = 0n, more = true;
  for (let page = 0; more && page < most; page++) {
    const {frame} = await post("book", {frame:recordHex(first, 8) + recordHex(last, 8) + recordHex(owner, 16) + recordHex(what, 2) + recordHex(day, 8) + recordHex(id, 16) + recordHex(rev, 16)});
    if (typeof frame !== "string" || !/^[0-9a-f]{7708}$/.test(frame)) throw new Error("Invalid book");
    const n = (at, size) => BigInt("0x" + frame.slice(2 * at, 2 * (at + size))), count = Number(n(0, 1));
    more = n(1, 1) === 1n;
    if (more && !count) throw new Error("Invalid book");
    for (let i = 0, at = 2; i < count; i++) {
      id = n(at, 8);
      rev = n(at + 8, 8);
      day = Number(n(at + 16, 4));
      const row = {id:String(id), revision:String(rev), day:String(day)};
      if (what === 2) {
        const mac = from => { const text = hexText(frame, from, 12); return text && text.match(/../g).join(":"); };
        rows.push(Object.assign(row, {action:Number(n(at + 20, 1)), from:mac(at + 21), to:mac(at + 33)}));
        at += 45;
        continue;
      }
      const size = Number(n(at + 68, 1));
      if (size > 128 || at + 69 + size > 3854) throw new Error("Invalid book");
      rows.push(Object.assign(row, {paid:String(n(at + 20, 4)), op:Number(n(at + 24, 1)), reversed:n(at + 25, 1) === 1n, method:Number(n(at + 26, 1)), months:Number(n(at + 27, 1)),
        amount:n(at + 28, 8), credit:n(at + 36, 8), fee:n(at + 44, 8), end:String(n(at + 52, 4)), edit:n(at + 56, 8), promised:String(n(at + 64, 4)), reference:hexText(frame, at + 69, size)}));
      at += 69 + size;
    }
  }
  return {rows, more};
}
function hexText(frame, at, size) {
  return new TextDecoder("utf-8", {fatal:true}).decode(Uint8Array.from(frame.slice(2 * at, 2 * (at + size)).match(/../g) || [], h => parseInt(h, 16))).replace(/\0+$/, "");
}

// A longer text goes in parts. The router saves it with the last one.
async function sendText(bytes) {
  for (let at = 0; at < bytes.length; at += 110) {
    const last = at + 110 >= bytes.length;
    const {frame} = await post("text-save", {frame:recordHex(at, 4) + (last ? "01" : "00") + hexBytes(bytes.slice(at, at + 110))});
    if (frame === "02") throw Object.assign(new Error("Changed meanwhile. Close this and open it again."), {shown:true});
    if (frame !== "01") throw new Error("Invalid reply");
  }
}
const hexArray = hex => Uint8Array.from(hex.match(/../g) || [], h => parseInt(h, 16));

// ---- What the owner writes down about a customer ----

const cardLinks = ["Not set", "Access point Wi-Fi", "Direct Wi-Fi", "LAN1", "LAN2"];
const emptyCard = id => ({id, seq:0n, day:"0", link:0, group:"", area:"", point:"", note:""});
let folios = null, foliosAt = 0;
async function readFolios(now) {
  if (!now && folios && performance.now() - foliosAt < 60000) return folios;
  const session = generation, all = new Map();
  let after = 0n;
  for (let more = true, page = 0; more && page < 400; page++) {
    const {frame} = await post("cards", {frame:recordHex(after, 16)});
    if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid cards");
    const n = (at, size) => BigInt("0x" + frame.slice(2 * at, 2 * (at + size))), count = Number(n(0, 1));
    more = n(1, 1) === 1n;
    if (more && !count) throw new Error("Invalid cards");
    for (let i = 0, at = 2; i < count; i++) {
      const id = n(at, 8), sizes = [n(at + 21, 1), n(at + 22, 1), n(at + 23, 1), n(at + 24, 2)].map(Number), row = emptyCard(String(id));
      if (id <= after || at + 26 + sizes.reduce((a, b) => a + b, 0) > 1610) throw new Error("Invalid cards");
      Object.assign(row, {seq:n(at + 8, 8), day:String(n(at + 16, 4)), link:Number(n(at + 20, 1))});
      after = id;
      at += 26;
      ["group", "area", "point", "note"].forEach((key, k) => { row[key] = hexText(frame, at, sizes[k]); at += sizes[k]; });
      all.set(row.id, row);
    }
  }
  if (session === generation) { folios = all; foliosAt = performance.now(); }
  return all;
}

async function saveFolio(row) {
  const parts = ["group", "area", "point", "note"].map(key => new TextEncoder().encode(row[key].trim().replaceAll("\r", ""))), most = [48, 96, 48, 480];
  parts.forEach((part, i) => {
    if (part.length > most[i]) throw Object.assign(new Error(["Group", "Area", "Access point", "Note"][i] + ": this is too long."), {shown:true});
  });
  await sendText(Uint8Array.from([1, ...hexArray(recordHex(row.id, 16) + recordHex(row.seq, 16) + recordHex(row.link, 2) +
    parts.map((part, i) => recordHex(part.length, i < 3 ? 2 : 4)).join("")), ...parts.flatMap(part => [...part])]));
  folios = null;
}

// The form on the Notes tab of a customer.
function folioForm(row, groups, saved) {
  const form = block("folio-form"), info = node("p", ""), list = document.createElement("datalist");
  const field = (label, el, value) => {
    const wrap = node("label", label);
    el.setAttribute("aria-label", label);
    el.value = value;
    wrap.append(el);
    form.append(wrap);
    return el;
  };
  const text = most => Object.assign(document.createElement("input"), {maxLength:most, autocomplete:"off"});
  info.setAttribute("role", "status");
  list.id = "groups" + row.id;
  list.append(...groups.map(name => new Option(name, name)));
  const group = field("Group", text(48), row.group), link = field("Connection", document.createElement("select"), "");
  group.setAttribute("list", list.id);
  cardLinks.forEach((name, i) => link.add(new Option(name, String(i))));
  link.value = String(row.link);
  const point = field("Access point", text(48), row.point), area = field("Area or address", text(96), row.area);
  const note = field("Internal note", Object.assign(document.createElement("textarea"), {rows:4, maxLength:480}), row.note);
  const save = overviewButton("Save notes", async () => {
    save.disabled = true;
    info.textContent = "Saving…";
    try {
      await saveFolio({...row, group:group.value, link:Number(link.value), point:point.value, area:area.value, note:note.value});
      await saved();
    } catch (error) {
      if (csrf) info.textContent = error.shown || refused(error) ? error.message : "Not saved. Check the text and try again.";
    } finally { save.disabled = false; }
  });
  save.className = "primary";
  form.append(list, node("p", "Only you see this. It never appears on the customer page."), save, info);
  return form;
}

// ---- One payment ----

// A transaction that was already used for a payment of the last year.
async function referenceUsed(reference) {
  const today = new Date(Date.now() + 21600000).toISOString().slice(0, 10), wanted = reference.trim().toUpperCase();
  const words = wanted.split(/\s+/).filter(word => /\d/.test(word) && word.length > 5);
  if (!words.length) return "";
  const {rows} = await readBook({first:laterPlain(shiftDate(today, -365)), last:laterPlain(today)});
  const same = rows.find(row => !row.reversed && words.some(word => row.reference.toUpperCase().split(/\s+/).includes(word)));
  return same ? "This reference was used before: " + customerId(same.id) + " · " + recordDate(same.paid) + " · " + taka(same.amount) + "." : "";
}

const bookEntries = ["Opening plan", "Payment", "Correction", "Reversal", "Plan or balance change", "Receipt deleted"];
const bookChanges = ["", "Customer added", "Profile changed", "Device added", "Device replaced", "Device removed", "Customer closed", "Receipts deleted"];

function bookLine(row) {
  if ("action" in row) return bookChanges[row.action] + (row.from || row.to ? " · " + [row.from, row.to].filter(Boolean).join(" → ") : "");
  if (row.op === 1 || row.op === 2) return bookEntries[row.op] + " " + taka(row.amount) + (row.method ? " · " + bookWays[row.method] : "") + (row.reversed ? " · Reversed" : "");
  return row.promised !== "0" ? "Pay next month, internet until " + recordDate(row.promised) : (bookEntries[row.op] || "Entry") + " · Paid through " + recordDate(row.end);
}

function editReceipt(row, name, done) {
  const modal = journalDialog("Edit details of receipt #" + row.revision), info = node("p", "");
  const field = (label, el) => { const wrap = node("label", label); el.setAttribute("aria-label", label); wrap.append(el); modal.append(wrap); return el; };
  modal.append(node("p", name + " · " + taka(row.amount) + ". The amount, the balance and the expiry stay. To change those, use Correction or Reverse payment under Pay."));
  const method = field("Payment method", document.createElement("select"));
  bookWays.slice(1).forEach((way, i) => method.add(new Option(way, String(i + 1))));
  method.value = String(row.method || 1);
  const day = field("Date received", Object.assign(document.createElement("input"), {type:"date", min:"2000-01-01", max:new Date(Date.now() + 21600000).toISOString().slice(0, 10), value:laterDashed(row.paid)}));
  const reference = field("Reference", Object.assign(document.createElement("input"), {maxLength:64, autocomplete:"off", value:row.reference}));
  const reason = field("Reason for the change", Object.assign(document.createElement("input"), {maxLength:90, autocomplete:"off"}));
  info.setAttribute("role", "status");
  const save = overviewButton("Save details", async () => {
    const texts = [reference.value.trim(), reason.value.trim()].map(text => new TextEncoder().encode(text));
    if (!day.value || day.value > day.max || day.value < day.min) { info.textContent = "Choose a date up to today."; return; }
    if (!texts[1].length || texts[1].length > 96) { info.textContent = "Enter a short reason."; return; }
    save.disabled = true;
    info.textContent = "Saving…";
    try {
      await sendText(Uint8Array.from([2, ...hexArray(recordHex(row.id, 16) + recordHex(row.revision, 16) + recordHex(row.edit, 16) + recordHex(laterPlain(day.value), 8) +
        recordHex(method.value, 2) + recordHex(texts[0].length, 2) + recordHex(texts[1].length, 2)), ...texts[0], ...texts[1]]));
      staleOverview();
      modal.close();
      done();
    } catch (error) { if (csrf) info.textContent = error.shown || refused(error) ? error.message : "Not saved. Check the details and try again."; }
    finally { save.disabled = false; }
  });
  save.className = "primary";
  modal.append(node("p", "The change and its reason stay on record."), info, block("actions", save, overviewButton("Close", () => modal.close())));
  modal.showModal();
}

// Only the dialog goes on paper.
function printNow(modal) {
  modal.classList.add("paper");
  print();
  modal.classList.remove("paper");
}

// The receipt is for the customer, so it is in Bengali like the customer page.
function showReceipt(row, name) {
  const modal = journalDialog("পেমেন্ট রসিদ"), list = document.createElement("dl"), bengali = value => bengaliDigits(String(value));
  const ways = ["", "নগদ", "বিকাশ", "নগদ (Nagad)", "ব্যাংক", "অন্যান্য"];
  modal.lang = "bn";
  list.className = "sums";
  const line = (label, value) => list.append(...laterLine(label, value));
  line("গ্রাহক", name);
  line("গ্রাহক নম্বর", customerId(row.id));
  line("রসিদ নম্বর", bengali(row.revision));
  line("তারিখ", bengali(recordDate(row.paid)));
  line("পরিশোধ", "৳" + bengali(row.amount.toLocaleString("en-GB")));
  if (row.method) line("মাধ্যম", ways[row.method]);
  if (row.reference) line("রেফারেন্স", row.reference);
  line("মাসিক বিল", "৳" + bengali(row.fee.toLocaleString("en-GB")));
  if (row.months) line("মাস", bengali(row.months));
  if (row.credit) line("জমা আছে", "৳" + bengali(row.credit.toLocaleString("en-GB")));
  line("মেয়াদ", bengali(recordDate(row.end)));
  modal.append(list, ...(row.reversed ? [node("p", "এই পেমেন্ট বাতিল করা হয়েছে।")] : []),
    block("actions", overviewButton("Print", () => printNow(modal)), overviewButton("Close", () => modal.close())));
  modal.showModal();
}

// After a part payment: the money waits as credit. The owner can also let the
// customer go on for the days that this money is worth.
function partialOffer(article, row, amount, fee) {
  const days = Number(amount * 30n / fee);
  if (!days) return;
  const offer = block("partial-offer", node("p", taka(amount) + " is kept as credit and the remaining bill stays due. This amount is worth " + days + (days === 1 ? " day" : " days") + " of internet."),
    overviewButton("Keep the internet on for " + days + (days === 1 ? " day" : " days"), () => openLater(row.id, row.name || customerId(row.id), false, days)));
  article.querySelector(".billing").before(offer);
}
