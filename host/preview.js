// Packaged billing only. Shows what one customer sees on the portal today. The
// router renders the page. Only known elements and text are copied from it.
const previewKinds = ["No notice today. The portal tells this customer that the connection is active.", "",
  "This customer has no registered device, so the portal does not recognize them.",
  "This customer is blocked. The portal shows no bill, only that access is not available.",
  "The router clock is behind the saved records, so the portal shows no bill."];
const previewTags = {HEADER:"p", H1:"h3", P:"p", SECTION:"section", STRONG:"strong", DETAILS:"details", SUMMARY:"summary",
  BR:"br", A:"p", DL:"dl", DT:"dt", DD:"dd", SPAN:"span", FOOTER:"p"};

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
      if (kind >= previewKinds.length || (kind === 1) !== total > 0) throw new Error("Invalid preview");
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
      const el = document.createElement(from.nodeName === "FOOTER" ? "b" : previewTags[child.nodeName]);
      if (child.nodeName === "HEADER") el.className = "preview-brand";
      if (child.nodeName === "A" && from.nodeName !== "FOOTER") el.className = "preview-link";
      if (child.nodeName === "FOOTER") el.className = "preview-author";
      previewCopy(child, el);
      to.append(el);
    }
  }
}

async function openPreview(customer) {
  if (!csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), page = document.createElement("div");
  const info = node("p", "Reading…");
  box.className = "customer-editor";
  box.id = "portalPreview";
  box.setAttribute("aria-label", "Portal preview");
  info.setAttribute("role", "status");
  page.className = "portal-page";
  page.lang = "bn";
  page.hidden = true;
  box.append(node("h2", "Portal preview"), node("p", customer.name + " · today, with the saved portal text"), info, page,
    overviewButton("Close", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
  try {
    const {kind, html} = await readPreview(customer.id);
    if (session !== generation || !box.isConnected) return;
    info.textContent = previewKinds[kind];
    if (kind !== 1) return;
    const shown = new DOMParser().parseFromString(html, "text/html");
    previewCopy(shown.querySelector("main"), page);
    previewCopy({childNodes:shown.querySelectorAll("footer")}, page);
    page.hidden = false;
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
