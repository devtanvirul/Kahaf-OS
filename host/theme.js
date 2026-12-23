"use strict";
// Packaged panels only. Loaded before the page is drawn, so a saved choice
// never flashes the other theme. The choice stays in this browser.
{
  const key = "kahaf.theme", choices = {light:["Light","sun"], dark:["Dark","moon"], system:["System","system"]};
  const root = document.documentElement;
  const apply = value => {
    const mode = value === "light" || value === "dark" ? value : "system";
    if (mode === "system") delete root.dataset.theme;
    else root.dataset.theme = mode;
    return mode;
  };
  let mode = "system";
  try { mode = apply(localStorage.getItem(key)); } catch { /* Storage can be blocked. */ }
  // Without the main script the page would stay silent. Say so.
  window.addEventListener("error", event => {
    if (event.target instanceof HTMLScriptElement) document.addEventListener("DOMContentLoaded", () => {
      document.getElementById("message").textContent = "The page did not load completely. The connection may be slow. Reload the page.";
    });
  }, true);
  document.addEventListener("DOMContentLoaded", () => {
    const group = document.createElement("div"), buttons = new Map();
    const show = () => { for (const [value, button] of buttons) button.setAttribute("aria-pressed", String(value === mode)); };
    group.id = "theme";
    group.setAttribute("role", "group");
    group.setAttribute("aria-label", "Theme");
    for (const [value, [text, look]] of Object.entries(choices)) {
      const button = document.createElement("button"), label = document.createElement("span");
      button.type = "button";
      button.title = text + " theme";
      button.setAttribute("aria-label", button.title);
      label.textContent = text;
      // The pictures live in the main script. Words alone work without it.
      if (typeof icon === "function") button.append(icon(look));
      button.append(label);
      button.onclick = () => {
        mode = apply(value);
        show();
        try { localStorage.setItem(key, mode); } catch { /* Keeps until the page closes. */ }
      };
      buttons.set(value, button);
      group.append(button);
    }
    show();
    window.addEventListener("storage", event => {
      if (event.key === key || event.key === null) { mode = apply(event.newValue); show(); }
    });
    document.getElementById("exit").before(group);
  });
}
