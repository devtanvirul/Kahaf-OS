"use strict";
// Packaged panels only. Loaded before the page is drawn, so a saved choice
// never flashes the other theme. The choice stays in this browser.
{
  const key = "kahaf.theme", choices = {system:"System", light:"Light", dark:"Dark"};
  const root = document.documentElement;
  const apply = value => {
    const mode = value === "light" || value === "dark" ? value : "system";
    if (mode === "system") delete root.dataset.theme;
    else root.dataset.theme = mode;
    return mode;
  };
  let mode = "system";
  try { mode = apply(localStorage.getItem(key)); } catch { /* Storage can be blocked. */ }
  document.addEventListener("DOMContentLoaded", () => {
    const select = document.createElement("select");
    select.id = "theme";
    select.setAttribute("aria-label", "Theme");
    for (const [value, text] of Object.entries(choices)) select.add(new Option(text, value));
    select.value = mode;
    select.onchange = () => {
      const chosen = apply(select.value);
      try { localStorage.setItem(key, chosen); } catch { /* Keeps until the page closes. */ }
    };
    window.addEventListener("storage", event => {
      if (event.key === key || event.key === null) select.value = apply(event.newValue);
    });
    document.getElementById("exit").before(select);
  });
}
