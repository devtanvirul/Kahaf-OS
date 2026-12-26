// Packaged panels only. Icons, side menu, bottom bar, page headings and the
// sign-in page. The look follows the approved Ridge design. Nothing here
// shows a value: pages fill in what the router reported.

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
