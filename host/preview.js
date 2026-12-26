// Packaged billing only. Shows what one customer sees on the portal today. The
// router renders the page. Only known elements and text are copied from it.
const previewKinds = ["Everything is in order. The portal opens only when this customer types its address.", "",
  "This customer has no registered device, so the portal does not recognize them.",
  "This customer is blocked. The portal shows no bill, only that access is not available.",
  "The router clock is behind the saved records, so the portal shows no page."];
const previewTags = {H1:"h3", P:"p", SECTION:"section", STRONG:"strong", DETAILS:"details", SUMMARY:"summary",
  BR:"br", A:"p", DL:"dl", DT:"dt", DD:"dd", SPAN:"span"};
const portalStates = {"অতিরিক্ত সময়":"warn", "মেয়াদ শেষ":"bad", "বন্ধ":"bad", "অনিবন্ধিত":"bad"};

// The parts that every portal page has, drawn like policy/portal_page.c.
function portalHead(brand, chipText, extra) {
  const head = block("preview-head", landscape(), node("i", ""), node("b", brand));
  head.children[1].className = "logo";
  head.children[1].append(icon("logo"));
  if (chipText) head.append(node("em", chipText));
  if (extra) head.append(extra);
  return head;
}

function portalSign(paths) {
  return drawing("svg", {class:"preview-sign", viewBox:"0 0 24 24", "aria-hidden":"true"},
    ...paths.map(d => drawing("path", {d})));
}

function portalAuthor() {
  const author = node("p", "Developed by ");
  author.className = "preview-author";
  author.append(node("b", "Tanvirul Islam"), document.createElement("br"), node("strong", "devtanvirul.com"));
  return author;
}

function portalPaper(look, ...parts) {
  const page = block("portal-page " + look, ...parts, portalAuthor());
  page.lang = "bn";
  return page;
}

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
      const el = document.createElement(previewTags[child.nodeName]);
      if (child.nodeName === "A") el.className = child.classList.contains("info") ? "preview-info" : "preview-link";
      previewCopy(child, el);
      to.append(el);
    } else if (child.nodeName === "svg" && child.classList.contains("state"))
      to.append(portalSign([...child.children].map(path => path.getAttribute("d") || "").filter(d => /^[\da-zA-Z .,-]+$/.test(d))));
  }
}

function portalCopy(html) {
  const main = new DOMParser().parseFromString(html, "text/html").querySelector("main"), header = main.querySelector("header");
  const state = header.querySelector("em")?.textContent || "", page = block("");
  header.remove();
  previewCopy(main, page);
  return portalPaper(portalStates[state] || "good", portalHead(header.querySelector("span").textContent, state), ...page.childNodes);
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
