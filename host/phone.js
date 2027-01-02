// Writable panels only. The parts that every portal page has, drawn like policy/portal_page.c.
function portalHead(brand, chipText, sign, extra, off) {
  // The name of this system says nothing to a customer. An own name is shown.
  const head = block("preview-head", signalView(off), node("b", brand === "Kahaf OS" ? "" : brand));
  if (chipText) {
    const state = node("em", chipText);
    if (sign) state.prepend(portalSign(sign));
    head.append(state);
  }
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
