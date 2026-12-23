// Packaged panels only. Icons, side menu, bottom bar, page headings and the
// sign-in page. The look follows the approved v7.3 reference. Nothing here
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
  plus:"M12 4v16M4 12h16",
  edit:"M3 21l5-1L21 7l-4-4L4 16zM14 6l4 4",
  trash:"M3 6h18M9 6V3h6v3M5 6l1 15h12l1-15M10 10v7m4-7v7",
  pulse:"M2 12h5l3-9 4 18 3-9h5",
  wifi:"M2 8q10-10 20 0M5 12q7-7 14 0M8 16q4-4 8 0M12 20h.1",
  sun:"M16 12a4 4 0 1 1-8 0 4 4 0 0 1 8 0ZM12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.4 1.4m11.2 11.2L19 19M5 19l1.4-1.4M17.6 6.4 19 5",
  moon:"M20.8 13.2A9 9 0 1 1 10.8 3a7.3 7.3 0 0 0 10 10.2Z",
  system:"M4 4h16q2 0 2 2v9q0 2-2 2H4q-2 0-2-2V6q0-2 2-2ZM12 17v4M8 21h8"
};

// Every picture in the panel is decoration. Its text stands beside it.
function drawing(tag, attributes, ...children) {
  const el = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) el.setAttribute(name, value);
  el.append(...children);
  return el;
}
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

// The router picture of the reference. It is a drawing, not a photo.
let routerArts = 0;
function routerArt() {
  const id = "art" + ++routerArts, use = name => "url(#" + id + name + ")";
  const g = (attributes, ...children) => drawing("g", attributes, ...children);
  const p = (d, attributes) => drawing("path", {d, ...attributes});
  const fade = (tag, name, stops, attributes) => drawing(tag, {id:id + name, ...attributes},
    ...stops.map(([offset, color, opacity = 1]) => drawing("stop", {offset, "stop-color":color, "stop-opacity":opacity})));
  const floor = [], rods = [], waves = [], slots = [];
  for (let i = 0; i < 16; i++) floor.push(p("M" + (i * 44 - 80) + " 290l160-130M" + (i * 44 - 80) + " 140l160 130"));
  for (let i = 0; i < 23; i++) slots.push(p("M" + i * 4 + " 0v19", {stroke:"#24272d", "stroke-width":2.4}));
  for (let i = 0; i < 6; i++) waves.push(drawing("ellipse", {cx:252, cy:194, rx:159 + i * 34, ry:53 + i * 15,
    stroke:"#ff6b37", opacity:.82 / (i + 1)}));
  for (const [x, y, turn] of [[152,167,-16], [354,159,14], [219,130,-5], [295,129,6]])
    rods.push(g({transform:"translate(" + x + " " + y + ") rotate(" + turn + ")"},
      drawing("rect", {x:-8, y:-106, width:16, height:109, rx:5, fill:use("rod")}),
      p("M-5 -101v75", {stroke:"#e8efff", opacity:.36}),
      drawing("rect", {x:-9, y:-16, width:18, height:23, rx:5, fill:"#17191d"}),
      p("M-8 -13H8", {stroke:"#ff6a37", "stroke-width":2})));
  return drawing("svg", {class:"art", viewBox:"0 0 506 280", "aria-hidden":"true"},
    drawing("defs", {},
      fade("linearGradient", "shell", [[0,"#777c86"], [.18,"#424852"], [1,"#181b21"]], {x2:.25, y2:1}),
      fade("linearGradient", "edge", [[0,"#35383e"], [.7,"#101116"], [.71,"#373a40"], [1,"#16171d"]]),
      fade("linearGradient", "rod", [[0,"#545960"], [.45,"#292c33"], [1,"#090b0e"]]),
      fade("radialGradient", "heat", [[0,"#ff4819",.85], [.55,"#ff5314",.36], [1,"#ff2900",0]]),
      drawing("pattern", {id:id + "ribs", width:5, height:4, patternUnits:"userSpaceOnUse", patternTransform:"skewX(-58)"},
        p("M1 0v4", {stroke:"#111318", "stroke-width":2}), p("M3 0v4", {stroke:"#cbd1de", "stroke-opacity":.23}))),
    g({stroke:"#ff784d", "stroke-width":.5, opacity:.15}, ...floor),
    drawing("ellipse", {fill:use("heat"), cx:252, cy:197, rx:251, ry:81}), ...waves,
    drawing("ellipse", {cx:247, cy:194, rx:141, ry:34, fill:"#000", opacity:.65}), ...rods,
    p("M103 155l205 20 95-31v30q0 7-10 11l-94 41q-9 4-22 2l-162-36q-12-3-12-11Z", {fill:use("edge")}),
    p("M106 160l173 37q12 3 23-2l98-43", {stroke:"#ff5324", "stroke-width":2}),
    p("M110 148l107-37q7-2 18-1l158 25q23 5 3 15l-94 42q-8 4-23 2l-166-35q-20-4-3-11Z", {fill:use("shell"), stroke:"#a6a9b3"}),
    p("M117 151l108-37 163 26-96 45Z", {fill:use("ribs"), opacity:.78}),
    g({transform:"matrix(1 .2 -1 .5 246 144)"}, drawing("rect", {x:-27, y:-17, rx:6, width:54, height:34, fill:"#272a32"}),
      p("M-11 -10V10M10 -10L-10 1 11 10", {stroke:"#f7f7fa", "stroke-width":4})),
    g({transform:"translate(128 177) skewY(12)", stroke:"#6effba", "stroke-width":3, "stroke-linecap":"round"},
      p("M0 0h1m8 0h1m8 0h1m8 0h1"), p("M112 0h28", {stroke:"#ff6532"})),
    g({transform:"translate(305 199) skewY(-24)"}, ...slots));
}

// Side menu on wide screens and behind "More" on phones. The bottom bar holds
// the pages used every day.
const viewNav = document.createElement("nav"), dock = document.createElement("nav"), shade = block("shade");
const moreTab = iconButton("menu", "More", () => openMenu(true));
const menuClose = iconButton("close", "Close menu", () => openMenu(false));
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
  exit.replaceChildren(icon("exit"), node("span", "Sign out"));

  const studio = block("studio", node("span", "KAHAF OS / LOCAL ADMINISTRATION"), node("p", "Your network.\nOne console."),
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
