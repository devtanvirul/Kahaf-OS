// Packaged billing only. Shows what one customer sees on the portal today. The
// router renders the page. Only known elements and text are copied from it.
const previewKinds = ["Everything is in order. The portal opens only when this customer types its address.", "",
  "This customer has no registered device, so the portal does not recognize them.",
  "This customer is blocked. The portal shows no bill, only that access is not available.",
  "The router clock is behind the saved records, so the portal shows no page."];
const previewTags = {H1:"h3", P:"p", SECTION:"section", STRONG:"strong", DETAILS:"details", SUMMARY:"summary",
  BR:"br", A:"p", DL:"dl", DT:"dt", DD:"dd", SPAN:"span", DIV:"div", ARTICLE:"div", HR:"hr", OL:"ol", LI:"li", B:"b", I:"i"};
const previewParts = ["pay", "amt", "to", "open"];
const portalStates = {"অতিরিক্ত সময়":"warn", "মেয়াদ শেষ":"bad", "বন্ধ":"bad", "অনিবন্ধিত":"bad"};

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
    else if (child.nodeName === "DIV" && child.classList.contains("trip")) {
      const gone = Math.min(100, parseInt(child.querySelector("i").style.width) || 0);
      to.append(portalTrip(gone, child.querySelector("b").textContent, child.querySelector("span").textContent));
    } else if (previewTags[child.nodeName]) {
      const el = document.createElement(previewTags[child.nodeName]);
      if (child.nodeName === "A") el.className = child.classList.contains("info") ? "preview-info" : "preview-link";
      if (child.nodeName === "DIV") el.className = previewParts.find(name => child.classList.contains(name)) || "";
      if (child.nodeName === "ARTICLE") el.className = "ticket";
      previewCopy(child, el);
      to.append(el);
    } else if (child.nodeName === "svg" && child.classList.contains("qr")) {
      const box = child.getAttribute("viewBox"), d = child.firstElementChild?.getAttribute("d") || "";
      if (/^-4 -4 \d+ \d+$/.test(box) && /^[\dMmh. ]+$/.test(d))
        to.append(drawing("svg", {class:"qr", viewBox:box, role:"img", "aria-label":"Payment QR"}, drawing("path", {d})));
    } else if (child.nodeName === "svg") to.append(portalSign(previewLines(child)));
  }
}
const previewLines = svg => [...svg.children].map(path => path.getAttribute("d") || "").filter(d => /^[\da-zA-Z .,-]+$/.test(d));

function portalCopy(html) {
  const main = new DOMParser().parseFromString(html, "text/html").querySelector("main"), header = main.querySelector("header");
  const state = header.querySelector("em")?.textContent || "", sign = header.querySelector("em svg"), page = block("");
  header.remove();
  previewCopy(main, page);
  return portalPaper(portalStates[state] || "good", portalHead(header.querySelector("span").textContent, state, sign && previewLines(sign)), ...page.childNodes);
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
    if (html) page.append(portalCopy(html));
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
