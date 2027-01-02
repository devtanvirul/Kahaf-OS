// Packaged billing only. Shows what one customer sees on the portal today. The
// router renders the page. Only known elements and text are copied from it.
const previewKinds = ["Everything is in order. The portal opens only when this customer types its address.", "",
  "This customer has no registered device, so the portal does not recognize them.",
  "This customer is blocked. The portal shows no bill, only that access is not available.",
  "The router clock is behind the saved records, so the portal shows no page."];
const previewTags = {H1:"h3", P:"p", SECTION:"section", STRONG:"strong", DETAILS:"details", SUMMARY:"summary", FORM:"div", LABEL:"p", INPUT:"div", SELECT:"div", BUTTON:"p",
  BR:"br", A:"p", DL:"dl", DT:"dt", DD:"dd", SPAN:"span", DIV:"div", ARTICLE:"div", HR:"hr", OL:"ol", LI:"li", B:"b", I:"i", CODE:"strong"};
const previewLooks = {FORM:"preview-form", LABEL:"preview-label", INPUT:"preview-input", SELECT:"preview-input", BUTTON:"preview-info", ARTICLE:"ticket"}, previewParts = ["pay", "amt", "to", "open", "trip"];

async function readPreview(customer) {
  const id = BigInt(customer).toString(16).padStart(16, "0");
  let bytes, mark, kind;
  for (let i = 0; !bytes || i < bytes.length; i += 1600) {
    const {frame} = await post("preview", {frame:id + i.toString(16).padStart(4, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{3214}$/.test(frame)) throw new Error("Invalid preview");
    const total = parseInt(frame.slice(2, 6), 16);
    if (!bytes) {
      kind = parseInt(frame.slice(0, 2), 16);
      mark = frame.slice(6, 14);
      bytes = new Uint8Array(total);
      if (kind >= previewKinds.length || (kind !== 2 && kind !== 4) !== total > 0) throw new Error("Invalid preview");
    } else if (total !== bytes.length || mark !== frame.slice(6, 14)) throw new Error("Page changed while reading");
    const part = frame.slice(14, 14 + 2 * Math.min(total - i, 1600));
    if (total) bytes.set(part.match(/../g).map(h => parseInt(h, 16)), i);
  }
  return {kind, html:new TextDecoder("utf-8", {fatal:true}).decode(bytes)};
}

function previewCopy(from, to) {
  for (const child of from.childNodes) {
    if (child.nodeType === Node.TEXT_NODE) to.append(child.data);
    else if (previewTags[child.nodeName]) {
      const el = document.createElement(previewTags[child.nodeName]), is = name => child.classList.contains(name);
      el.className = previewLooks[child.nodeName] || "";
      if (child.nodeName === "A") el.className = is("info") ? "preview-info" : "preview-link";
      if (child.nodeName === "DIV") el.className = child.querySelector("code") ? is("private") ? "preview-mac private" : "preview-mac" : previewParts.find(is) || "";
      if (is("soon") || is("last")) el.classList.add(is("soon") ? "soon" : "last");
      if (child.nodeName === "OL" && child.querySelector("svg")) el.className = "preview-way";
      if (child.nodeName === "INPUT") el.textContent = child.getAttribute("value") || child.getAttribute("placeholder") || "";
      if (child.nodeName === "SELECT") el.textContent = child.selectedOptions[0]?.textContent || "";
      // A bill in large figures, or the number to call.
      if (child.nodeName === "SECTION" && !child.querySelector("strong")?.textContent.startsWith("৳")) el.className = "preview-number";
      if (child.getAttribute("role") === "alert") el.className = "preview-alert";
      if (child.dataset.lit) el.classList.add("lit");
      previewCopy(child, el);
      to.append(el);
    } else if (child.nodeName === "svg" && child.classList.contains("qr")) {
      const box = child.getAttribute("viewBox"), d = child.firstElementChild?.getAttribute("d") || "";
      if (/^-4 -4 \d+ \d+$/.test(box) && /^[\dMmh. ]+$/.test(d))
        to.append(drawing("svg", {class:"qr", viewBox:box, role:"img", "aria-label":"Payment QR"}, drawing("path", {d})));
    } else if (child.nodeName === "svg" && child.querySelector("circle")) to.append(daysRing(parseFloat(child.lastElementChild.getAttribute("stroke-dasharray")) || 0));
    else if (child.nodeName === "svg") to.append(portalSign(previewLines(child)));
  }
}
const previewLines = svg => [...svg.children].map(path => path.getAttribute("d") || "").filter(d => /^[\da-zA-Z .,-]+$/.test(d));

function portalCopy(main) {
  const header = main.querySelector("header"), timer = header.querySelector("[role=timer]"), page = block("");
  const state = header.querySelector("em"), sign = state && previewLines(state.querySelector("svg"));
  // The words are the owner's. The sign says which state it is: a clock, a tick or anything else.
  const look = !sign || sign[0].startsWith("M22 12") ? "warn" : sign[0].startsWith("M4 12") ? "good" : "bad";
  let small = null;
  if (timer) {
    small = node("small", timer.querySelector("i").firstChild.data + timer.lastChild.previousSibling.data);
    small.className = "preview-timer";
  }
  header.remove();
  previewCopy(main, page);
  const head = portalHead(header.querySelector("span").textContent, state?.textContent || "", sign, small, header.querySelector(".sky")?.classList.contains("off"));
  (small || head.querySelector("em")).classList.toggle("lit", Boolean((timer || state).dataset.lit));
  return portalPaper(look, head, ...page.childNodes);
}
let portalMain = html => new DOMParser().parseFromString(html, "text/html").querySelector("main");

// ---- The pages with a sample customer ----

// Numbers of enum Sample in policy/samples.h, and of four words in policy/words.h.
const portalPages = {Grace:0, Expired:2, Active:11, Blocked:19, "New device":15};
const portalWords = {mobile:35, button:99, whatsapp:113, pages:114}, portalContact = "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।";

async function readParts(route, head) {
  let bytes, mark;
  for (let i = 0; !bytes || i < bytes.length; i += 1604) {
    const {frame} = await post(route, {frame:head + i.toString(16).padStart(4, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid reply");
    const total = parseInt(frame.slice(0, 4), 16);
    if (!bytes && total) {
      bytes = new Uint8Array(total);
      mark = frame.slice(4, 12);
    } else if (total !== bytes?.length || mark !== frame.slice(4, 12)) throw new Error("Changed while reading");
    bytes.set(frame.slice(12, 12 + 2 * Math.min(total - i, 1604)).match(/../g).map(h => parseInt(h, 16)), i);
  }
  return bytes;
}

// Every word of the customer pages by its number, see policy/wording.h.
async function readWords() {
  const bytes = await readParts("words", ""), list = [null], decoder = new TextDecoder("utf-8", {fatal:true});
  let at = 1;
  const text = () => {
    const from = at + 2, size = bytes[at] << 8 | bytes[at + 1];
    at = from + size;
    return decoder.decode(bytes.subarray(from, at));
  };
  for (let i = bytes[0]; i--;) {
    const [group, sample, flags, high, low] = bytes.subarray(at, at += 5);
    const label = text(), standard = text(), own = text();
    list.push({group, sample, hides:Boolean(flags & 1), letters:high << 8 | low, label, standard, own:flags & 2 ? own : null});
  }
  if (at !== bytes.length || list.length <= portalWords.pages) throw new Error("Invalid words");
  return list;
}
// The text that shows, or with own only what the owner wrote.
const wordOf = list => (number, own) => list[number].own ?? (own ? null : list[number].standard);

// actual: the payment part as it is set up, instead of always.
async function readSample(page, actual) {
  return new TextDecoder("utf-8", {fatal:true}).decode(await readParts("words-page", (page | (actual ? 128 : 0)).toString(16).padStart(2, "0")));
}

// The rules of target() in policy/words.c.
const whatsappTarget = text => /^\+?\d{8,15}$/.test(text) || /^https:\/\/[^/?#.][!-~]*$/.test(text) && !/["'<>\\\x60{}|^]/.test(text);

// The page of the router with other texts. It has a sign from U+E000 on in place
// of each one, then the values for it. values are the eleven of portal_settings,
// word gives the others by number. lit is the sign to mark.
function sampleCopy(html, values, word, lit = -1) {
  const main = portalMain(html), pays = Boolean(main.querySelector(".pay")), chat = main.querySelector(".chat");
  const seconds = main.querySelector("[role=timer] i"), phone = values[1], sampled = "01700000000";
  if (seconds) seconds.firstChild.data = bengaliDigits(values[10]);
  // The button stands on the pages the owner chose, or beside the open apps.
  const chosen = word(portalWords.pages, true), here = chat && (chosen === null ? chat.classList.contains("usual") : chosen.includes(chat.classList[1]));
  if (chat && !(here && whatsappTarget(word(portalWords.whatsapp) || phone.replace(/[^\d+]/g, "")))) chat.remove();
  for (const el of main.querySelectorAll('a[href^="tel:"], section')) {
    const number = [...el.querySelectorAll("strong, span")].find(one => one.textContent.includes(sampled));
    if (!phone && (number || el.nodeName === "A")) el.remove();
    else if (number) number.lastChild.data = number.lastChild.data.replace(sampled, phone);
  }
  const walk = document.createTreeWalker(main, NodeFilter.SHOW_TEXT), texts = [], empty = [];
  while (walk.nextNode()) texts.push(walk.currentNode);
  const count = digits => Number(digits.replace(/[০-৯]/g, digit => digit.charCodeAt(0) - 0x9e6));
  for (const text of texts) text.data = text.data.replace(/([\ue000-\ue1ff])([^\uf8ff]*)\uf8ff/g, (all, sign, given) => {
    const number = sign.charCodeAt(0) - 0xe000, parent = text.parentElement;
    let words;
    if (number < 256) {
      words = word(number);
      for (const [, key, value] of given.matchAll(/(\{[a-z]+\})([^\x1f]*)\x1f/g)) words = words.replaceAll(key, value);
      if (number === portalWords.mobile && values[7] !== "1") {
        parent.nextElementSibling.remove();
        words = "";
      }
    } else {
      words = values[number - 256];
      if (number === 258 && !pays) words ||= portalContact;
      if (given) {
        const [name, bill, date, due, days, left] = given.split("\uf8fe");
        words = portalFill(words, {name, bill:bill.slice(1), date, due, days:count(days), left:count(left)});
      }
    }
    if (!words && !parent.closest("header")) empty.push(parent.closest("main>a") || parent);
    if (number === lit) (parent.closest("[role=timer]") || parent).dataset.lit = "1";
    return words;
  });
  for (const el of empty) {
    if (el.previousElementSibling?.nodeName === "BR") el.previousElementSibling.remove();
    el.remove();
  }
  return portalCopy(main);
}

async function openPreview(customer) {
  if (!csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), page = block("portal-stage");
  const info = node("p", "Reading…");
  box.className = "customer-editor";
  box.id = "portalPreview";
  box.setAttribute("aria-label", "Portal preview");
  info.setAttribute("role", "status");
  box.append(node("h2", "Portal preview"), node("p", customer.name + " · today, with the saved portal text"), info, page,
    overviewButton("Close", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
  try {
    const {kind, html} = await readPreview(customer.id);
    if (session !== generation || !box.isConnected) return;
    info.textContent = previewKinds[kind];
    if (html) page.append(portalCopy(portalMain(html)));
  } catch {
    if (session === generation) info.textContent = "The preview could not be read. Close it and try again.";
  }
}

{
  const billingCard = card;
  card = function previewCard(customer) {
    const article = billingCard(customer), button = overviewButton("Portal preview", () => openPreview(customer));
    article.lastElementChild.before(button);
    return article;
  };
}

function closePreview() {
  byId("portalPreview")?.close();
}
