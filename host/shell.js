// Packaged panels only. Icons, side menu, bottom bar, page headings and the
// sign-in page. The look follows the approved Ridge design. Nothing here
// shows a value: pages fill in what the router reported.
const iconPaths = {
  logo:"M5 4v16M19 4 6 14m4-3 9 9",
  home:"M3 3h7v8H3zM14 3h7v5h-7zM3 15h7v6H3zM14 12h7v9h-7z",
  users:"M15 21v-2a5 5 0 0 0-5-5H7a5 5 0 0 0-5 5v2M12 7a4 4 0 1 1-8 0 4 4 0 1 1 8 0M16 4q6 3 0 7M17 14q5 1 5 7",
  devices:"M10 17H3V4h17v3M6 21h4M14 10h8v12h-8zM17 19h2",
  wallet:"M20 8V5H5a3 3 0 0 0-3 3v10a2 2 0 0 0 2 2h16V9H5M22 12h-7v5h7z",
  chart:"M4 20V10m5 10V4m6 16v-6m5 6V7",
  router:"M2 13h20v7H2zM6 16h1m3 0h1M5 13V6m14 7V6M9 6q3-3 6 0M11 9q1-1 2 0",
  gear:"M4 6h9m4 0h3M4 12h3m4 0h9M4 18h9m4 0h3M17 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0M11 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0" +
    "M17 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0",
  menu:"M3 5h18M3 12h18M3 19h18",
  close:"M5 5l14 14M5 19L19 5",
  exit:"M10 4H4v16h6M9 12h12m-4-4 4 4-4 4",
  refresh:"M21 10A9 9 0 0 0 5 6L3 9m0-6v6h6m-6 5a9 9 0 0 0 16 4l2-3m0 6v-6h-6",
  right:"M9 5l7 7-7 7",
  left:"M15 5l-7 7 7 7",
  check:"M4 12l5 5L20 6",
  clock:"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2",
  lock:"M4 11h16v10H4zM7 11V8a5 5 0 0 1 10 0v3",
  bell:"M6 17V10a6 6 0 0 1 12 0v7l2 1H4zM10 21h4",
  ram:"M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3",
  drive:"M3 14h18v6H3zM3 14l3-10h12l3 10M7 17h1m3 0h1",
  globe:"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M2 12h20M12 2q-9 10 0 20 9-10 0-20",
  port:"M3 4h18v13h-5v3H8v-3H3zM8 8v3m4-3v3m4-3v3",
  phone:"M6 2h12v20H6zM11 19h2",
  db:"M3 6a9 3.5 0 1 0 18 0a9 3.5 0 1 0-18 0M3 6v12a9 3.5 0 0 0 18 0V6M3 12a9 3.5 0 0 0 18 0",
  search:"M18 11a7 7 0 1 1-14 0 7 7 0 1 1 14 0M16 16l5 5",
  down:"M12 4v15M6 13l6 6 6-6",
  up:"M12 20V5M6 11l6-6 6 6",
  update:"M12 3v12M7 10l5 5 5-5M4 16v5h16v-5",
  pause:"M8 5v14M16 5v14",
  play:"M7 4l12 8-12 8z",
  plus:"M12 4v16M4 12h16",
  edit:"M3 21l5-1L21 7l-4-4L4 16zM14 6l4 4",
  trash:"M3 6h18M9 6V3h6v3M5 6l1 15h12l1-15M10 10v7m4-7v7",
  pulse:"M2 12h5l3-9 4 18 3-9h5",
  wifi:"M2 8q10-10 20 0M5 12q7-7 14 0M8 16q4-4 8 0M12 20h.1",
  sun:"M16 12a4 4 0 1 1-8 0 4 4 0 0 1 8 0ZM12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.4 1.4m11.2 11.2L19 19M5 19l1.4-1.4M17.6 6.4 19 5",
  moon:"M20.8 13.2A9 9 0 1 1 10.8 3a7.3 7.3 0 0 0 10 10.2Z",
  system:"M4 4h16q2 0 2 2v9q0 2-2 2H4q-2 0-2-2V6q0-2 2-2ZM12 17v4M8 21h8"
};

function icon(name) {
  return drawing("svg", {viewBox:"0 0 24 24", "aria-hidden":"true", class:"icon"}, drawing("path", {d:iconPaths[name]}));
}
function block(name, ...children) {
  const el = document.createElement("div");
  el.className = name;
  el.append(...children);
  return el;
}
function iconButton(name, text, action) {
  const el = document.createElement("button");
  el.type = "button";
  el.append(icon(name), node("span", text));
  el.onclick = action;
  return el;
}

// Side menu on wide screens and behind "More" on phones. The bottom bar holds
// the pages used every day.
const viewNav = document.createElement("nav"), dock = document.createElement("nav"), shade = block("shade");
const moreTab = iconButton("menu", "More", () => openMenu(true));
const menuClose = iconButton("close", "Close menu", () => openMenu(false));
const menuFoot = block("menu-foot", "Developed by ", node("b", "Tanvirul Islam"), document.createElement("br"));
{
  const site = node("a", "devtanvirul.com");
  Object.assign(site, {href:"https://devtanvirul.com/", target:"_blank", rel:"noopener noreferrer"});
  menuFoot.append(site);
}
const crumb = node("b", ""), views = [], navGroups = new Map();
viewNav.id = "views";
viewNav.setAttribute("aria-label", "Pages");
dock.id = "dock";
dock.setAttribute("aria-label", "Main pages");
viewNav.hidden = dock.hidden = moreTab.hidden = shade.hidden = true;
moreTab.setAttribute("aria-expanded", "false");
moreTab.setAttribute("aria-controls", "views");
menuClose.className = "menu-close";
shade.onclick = () => openMenu(false);
dock.append(moreTab);
{
  const mark = () => { const el = node("span", ""); el.className = "logo"; el.append(icon("logo")); return el; };
  const brand = block("brand", mark(), node("b", "Kahaf OS"), menuClose), path = block("crumb", "Kahaf OS / ", crumb);
  viewNav.append(brand);
  for (const name of ["Workspace", "Insights", "Router"]) {
    const group = block("nav-group", node("span", name));
    group.hidden = true;
    navGroups.set(name, group);
    viewNav.append(group);
  }
  const header = document.querySelector("header"), title = header.querySelector("strong");
  title.querySelector(".logo").replaceWith(mark());
  title.after(path);
  viewNav.append(menuFoot);
  exit.replaceChildren(icon("exit"), node("span", "Sign out"));

  const studio = block("studio", landscape(), node("span", "KAHAF OS / LOCAL ADMINISTRATION"), node("p", "Your network.\nOne console."),
    routerArt(), block("studio-line", node("b", location.hostname), node("span", "Private connection")));
  login.querySelector("small").textContent = "WELCOME BACK";
  const entry = block("entry", studio);
  login.before(entry);
  entry.append(login);
  entry.after(viewNav, dock, shade);
}

function openMenu(open) {
  const back = !open && menuClose.offsetParent !== null && viewNav.contains(document.activeElement);
  viewNav.classList.toggle("open", open);
  moreTab.setAttribute("aria-expanded", String(open));
  shade.hidden = !open;
  // Neither Tab nor a screen reader leaves the open menu for the page behind it.
  for (const el of [...document.querySelectorAll("header,footer"), ...viewNav.parentElement.children])
    if (el !== viewNav && el !== shade) el.inert = open;
  if (open) menuClose.focus();
  else if (back) moreTab.focus();
}
// A wide window shows the menu beside the page.
addEventListener("resize", () => {
  if (viewNav.classList.contains("open") && menuClose.offsetParent === null) openMenu(false);
});
document.addEventListener("keydown", event => {
  if (event.key === "Escape" && viewNav.classList.contains("open")) openMenu(false);
});

function addView(name, section, opened, look, group, daily) {
  const go = () => { showView(section); if (opened) opened(); };
  const tabs = [iconButton(look, name, go)];
  navGroups.get(group).append(tabs[0]);
  navGroups.get(group).hidden = false;
  if (daily) {
    tabs.push(iconButton(look, name, go));
    moreTab.before(tabs[1]);
  } else moreTab.hidden = false;
  views.push({name, section, tabs});
}

function showView(section) {
  openMenu(false);
  // A message belongs to the page where it was made.
  if (views.some(view => !view.section.hidden && view.section !== section)) message.textContent = "";
  moreTab.classList.toggle("here", views.some(view => view.section === section && view.tabs.length === 1));
  for (const view of views) {
    view.section.hidden = view.section !== section;
    if (!view.section.hidden) crumb.textContent = view.name;
    for (const tab of view.tabs) {
      if (view.section === section) tab.setAttribute("aria-current", "page");
      else tab.removeAttribute("aria-current");
    }
  }
  scrollTo(0, 0);
  scheduleOverview();
}

message.onclick = () => { if (csrf) message.textContent = ""; };

function showShell(open) {
  openMenu(false);
  viewNav.hidden = dock.hidden = !open;
  document.body.classList.toggle("signed-in", open);
}

// One heading for every page: title, what it shows, and its own buttons.
function pageHead(section, title, note, ...actions) {
  const heading = node("h1", title), text = block("", heading, note);
  heading.id = section.id + "Title";
  section.setAttribute("aria-labelledby", heading.id);
  return block("page-head", text, block("actions", ...actions));
}

function chip(text, look) {
  const el = node("span", text);
  el.className = "chip " + look;
  return el;
}

// First line of a card: picture or initial, title with a small line, state.
function cardTop(look, color, title, state, small) {
  const badge = node("i", ""), text = block("", title);
  badge.className = "badge " + color;
  badge.setAttribute("aria-hidden", "true");
  badge.append(look in iconPaths ? icon(look) : look);
  if (small) text.append(small);
  return block("card-top", badge, text, ...(state ? [state] : []));
}
