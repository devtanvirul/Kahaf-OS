// Packaged panels only. The picture of the panel: a satellite, a dish and a
// house that gets internet. The customer page shows the same one from
// policy/beam.h, and tests/scene.py compares the two.

// Every picture in the panel is decoration. Its text stands beside it.
function drawing(tag, attributes, ...children) {
  const el = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) el.setAttribute(name, value);
  el.append(...children);
  return el;
}

// The phone and the console share one drawing. Dhaka has a fixed UTC+6 clock.
// Keep these boundaries in sync with sky_name in policy/beam.h.
function riverTime(now = Date.now()) {
  const h = new Date(now + 21600000).getUTCHours();
  return h < 6 || h >= 19 ? "night" : h < 16 ? "morning" : "afternoon";
}

function setRiverTime() {
  document.documentElement.dataset.sky = riverTime();
}
setRiverTime();
document.addEventListener("visibilitychange", setRiverTime);
setInterval(() => { if (!document.hidden) setRiverTime(); }, 60000);

const riverShape = (fill, d) => drawing("path", {fill, d});

// live.js draws its graph again when its box gets another size.
const sceneSizes = new ResizeObserver(list => { for (const {target} of list) target.paintScene(); });

// A satellite sends the internet to a dish, a line carries it to the house. The
// picture of the customer page (SIGNAL in policy/beam.h) and of every page here.
// tests/scene.py compares the two. With off the waves are lost on the way.
function signalView(off) {
  const figure = document.createElement("figure"), stage = node("b", ""), parts = [];
  const path = (name, d) => drawing("path", {class:name, d});
  const wave = () => path("wave", "M0-11A17 17 0 0 1 0 11"), ping = () => drawing("circle", {class:"ping", cx:126, cy:164, r:9}), line = "M156 243C186 262 218 266 262 257";
  parts.push(drawing("g", {transform:"translate(262 108) rotate(157)"}, path("cone", "M6-3L140-36V36L6 3z"), path("rain", "M8-2Q70-20 138-20M10 0H138M8 2Q70 20 138 20"), wave(), wave(), wave(), wave()));
  parts.push(ping(), ping(), path("line", line), path("line go", line));
  parts.push(drawing("g", {class:"wifi"}, drawing("circle", {cx:345, cy:141, r:3.5}), drawing("path", {d:"M336 133A12.700 12.700 0 0 1 354 133"}), drawing("path", {d:"M329 126A22.600 22.600 0 0 1 361 126"}), drawing("path", {d:"M322 119A32.500 32.500 0 0 1 368 119"})));
  stage.append(node("i", ""), node("i", ""), drawing("svg", {viewBox:"0 0 430 380"}, ...parts));
  figure.className = "sky" + (off ? " off" : "");
  figure.setAttribute("aria-hidden", "true");
  figure.append(node("i", ""), stage);
  return figure;
}

// The days left as a ring that empties, and the mark of Kahaf OS.
const daysRing = share => drawing("svg", {class:"ring", viewBox:"0 0 120 120", "aria-hidden":"true"}, drawing("circle", {cx:60, cy:60, r:50}),
  ...(share === null ? [] : [drawing("circle", {cx:60, cy:60, r:50, pathLength:100, "stroke-dasharray":Math.max(.1, share) + " 100", transform:"rotate(-90 60 60)"})]));
const brandMark = () => drawing("svg", {class:"logo", viewBox:"0 0 38 38", "aria-hidden":"true"},
  riverShape("url(#kl-a)", "M11 0h16a11 11 0 0 1 11 11v16a11 11 0 0 1-11 11H11A11 11 0 0 1 0 27V11A11 11 0 0 1 11 0z"), riverShape("url(#kl-b)", "M18 7v17H8z"), riverShape("#fff", "M21 11q8 4 9 13h-9z"),
  drawing("path", {fill:"none", stroke:"#7ff0ea", "stroke-width":2.6, "stroke-linecap":"round", d:"M7 29q4-3 8 0t8 0 8 0"}));
{
  const blend = (id, ...colors) => drawing("linearGradient", {id, x1:0, y1:0, x2:1, y2:1}, ...colors.map((color, i) => drawing("stop", {offset:i, "stop-color":color})));
  const defs = drawing("svg", {width:0, height:0, class:"defs", "aria-hidden":"true"}, drawing("defs", {}, drawing("linearGradient", {id:"sg"}, drawing("stop", {offset:0, "stop-color":"#8ff6ea", "stop-opacity":.6}), drawing("stop", {offset:1, "stop-color":"#8ff6ea", "stop-opacity":.06})), blend("kl-a", "#155f86", "#071a33"), blend("kl-b", "#ffbe6b", "#ff7a2f"),
    blend("kl-c", "#f4f8fb", "#b9cad8"), blend("kl-d", "#ffb469", "#f0702a"), drawing("linearGradient", {id:"kl-bar", x1:0, y1:0, x2:0, y2:1}, drawing("stop", {offset:0, "stop-color":"#3fd0ee"}), drawing("stop", {offset:1, "stop-color":"#0d79a8"})), blend("kl-e", "#3c536b", "#22354a"),
    drawing("linearGradient", {id:"kl-w", x1:0, y1:0, x2:0, y2:1}, drawing("stop", {offset:0, "stop-color":"#5fe3ff", "stop-opacity":.55}), drawing("stop", {offset:1, "stop-color":"#2aa6e0", "stop-opacity":.04})),
    drawing("linearGradient", {id:"kl-l", x1:0, y1:0, x2:1, y2:0}, drawing("stop", {offset:0, "stop-color":"#58b8ff"}), drawing("stop", {offset:.6, "stop-color":"#6ff0f5"}), drawing("stop", {offset:1, "stop-color":"#eaffff"}))));
  defs.style.position = "absolute";
  document.querySelector("html>svg.defs")?.remove();
  document.documentElement.append(defs);
}

// Lucide icons (ISC license, https://lucide.dev), each as one path.
const iconPaths = {
  home:"M15 21v-8a1 1 0 0 0-1-1h-4a1 1 0 0 0-1 1v8M3 10a2 2 0 0 1 .709-1.528l7-6a2 2 0 0 1 2.582 0l7 6A2 2 0 0 1 21 10v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
  users:"M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2M13 7a4 4 0 1 1-8 0a4 4 0 1 1 8 0M22 21v-2a4 4 0 0 0-3-3.870M16 3.130a4 4 0 0 1 0 7.750",
  devices:"M10 14v4M18 5a2 2 0 0 0-2-2H4a2 2 0 0 0-2 2v7a2 2 0 0 0 2 2h7M7 18h4M17 9h3a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-3a2 2 0 0 1 -2 -2v-8a2 2 0 0 1 2 -2z",
  wallet:"M19 7V4a1 1 0 0 0-1-1H5a2 2 0 0 0 0 4h15a1 1 0 0 1 1 1v4h-3a2 2 0 0 0 0 4h3a1 1 0 0 0 1-1v-2a1 1 0 0 0-1-1M3 5v14a2 2 0 0 0 2 2h15a1 1 0 0 0 1-1v-4",
  chart:"M3 3v16a2 2 0 0 0 2 2h16M18 17V9M13 17V5M8 17v-3",
  router:"M4 14h16a2 2 0 0 1 2 2v4a2 2 0 0 1 -2 2h-16a2 2 0 0 1 -2 -2v-4a2 2 0 0 1 2 -2zM6.01 18H6M10.01 18H10M15 10v4M17.84 7.17a4 4 0 0 0-5.66 0M20.66 4.34a8 8 0 0 0-11.31 0",
  gear:"M10 5H3M12 19H3M14 3v4M16 17v4M21 12h-9M21 19h-5M21 5h-7M8 10v4M8 12H3",
  menu:"M4 5h16M4 12h16M4 19h16",
  close:"M18 6 6 18M6 6l12 12",
  exit:"M16 17l5-5-5-5M21 12H9M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4",
  refresh:"M3 12a9 9 0 0 1 9-9 9.75 9.75 0 0 1 6.74 2.74L21 8M21 3v5h-5M21 12a9 9 0 0 1-9 9 9.75 9.75 0 0 1-6.74-2.74L3 16M8 16H3v5",
  right:"M9 18l6-6-6-6",
  left:"M15 18l-6-6 6-6",
  check:"M20 6 9 17l-5-5",
  clock:"M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M12 6v6l4 2",
  qr:"M4 3h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1zM17 3h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1zM4 16h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1zM21 16h-3a2 2 0 0 0-2 2v3M21 21v.01M12 7v3a2 2 0 0 1-2 2H7M3 12h.01M12 3h.01M12 16v.01M16 12h1M21 12v.01M12 21v-1",
  gift:"M12 7v14M20 11v8a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2v-8M7.5 7a1 1 0 0 1 0-5A4.8 8 0 0 1 12 7a4.8 8 0 0 1 4.5-5 1 1 0 0 1 0 5M4 7h16a1 1 0 0 1 1 1v2a1 1 0 0 1 -1 1h-16a1 1 0 0 1 -1 -1v-2a1 1 0 0 1 1 -1z",
  ban:"M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M4.929 4.929 19.07 19.071",
  lock:"M5 11h14a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-7a2 2 0 0 1 2 -2zM7 11V7a5 5 0 0 1 10 0v4",
  bell:"M10.268 21a2 2 0 0 0 3.464 0M3.262 15.326A1 1 0 0 0 4 17h16a1 1 0 0 0 .74-1.673C19.41 13.956 18 12.499 18 8A6 6 0 0 0 6 8c0 4.499-1.411 5.956-2.738 7.326",
  ram:"M12 12v-2M12 18v-2M16 12v-2M16 18v-2M2 11h1.5M20 18v-2M20.5 11H22M4 18v-2M8 12v-2M8 18v-2M4 6h16a2 2 0 0 1 2 2v6a2 2 0 0 1 -2 2h-16a2 2 0 0 1 -2 -2v-6a2 2 0 0 1 2 -2z",
  drive:"M10 16h.01M2.212 11.577a2 2 0 0 0-.212.896V18a2 2 0 0 0 2 2h16a2 2 0 0 0 2-2v-5.527a2 2 0 0 0-.212-.896L18.55 5.11A2 2 0 0 0 16.76 4H7.24a2 2 0 0 0-1.79 1.11zM21.946 12.013H2.054M6 16h.01",
  globe:"M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M12 2a14.5 14.5 0 0 0 0 20 14.5 14.5 0 0 0 0-20M2 12h20",
  port:"M10 8v1M14 8v1M18 8v1M19 17a2 2 0 0 0-1.765 1.059l-.47.882A2 2 0 0 1 15 20H9a2 2 0 0 1-1.765-1.059l-.47-.882A2 2 0 0 0 5 17H4a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2zM6 8v1",
  phone:"M8 2h8a2 2 0 0 1 2 2v16a2 2 0 0 1 -2 2h-8a2 2 0 0 1 -2 -2v-16a2 2 0 0 1 2 -2zM12 18h.01",
  db:"M3 5a9 3 0 1 0 18 0a9 3 0 1 0 -18 0M3 5v14a9 3 0 0 0 18 0V5M3 12a9 3 0 0 0 18 0",
  search:"M21 21l-4.34-4.34M3 11a8 8 0 1 0 16 0a8 8 0 1 0 -16 0",
  down:"M12 5v14M19 12l-7 7-7-7",
  up:"M5 12l7-7 7 7M12 19V5",
  update:"M12 15V3M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4M7 10l5 5 5-5",
  pause:"M15 3h3a1 1 0 0 1 1 1v16a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-16a1 1 0 0 1 1 -1zM6 3h3a1 1 0 0 1 1 1v16a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-16a1 1 0 0 1 1 -1z",
  play:"M5 5a2 2 0 0 1 3.008-1.728l11.997 6.998a2 2 0 0 1 .003 3.458l-12 7A2 2 0 0 1 5 19z",
  plus:"M5 12h14M12 5v14",
  edit:"M21.174 6.812a1 1 0 0 0-3.986-3.987L3.842 16.174a2 2 0 0 0-.5.83l-1.321 4.352a.5.5 0 0 0 .623.622l4.353-1.32a2 2 0 0 0 .83-.497zM15 5l4 4",
  trash:"M10 11v6M14 11v6M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6M3 6h18M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2",
  pulse:"M22 12h-2.48a2 2 0 0 0-1.93 1.46l-2.35 8.36a.25.25 0 0 1-.48 0L9.24 2.18a.25.25 0 0 0-.48 0l-2.35 8.36A2 2 0 0 1 4.49 12H2",
  wifi:"M12 20h.01M2 8.82a15 15 0 0 1 20 0M5 12.859a10 10 0 0 1 14 0M8.5 16.429a5 5 0 0 1 7 0",
  sun:"M8 12a4 4 0 1 0 8 0a4 4 0 1 0 -8 0M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41",
  moon:"M20.985 12.486a9 9 0 1 1-9.473-9.472c.405-.022.617.46.402.803a6 6 0 0 0 8.268 8.268c.344-.215.825-.004.803.401",
  system:"M4 3h16a2 2 0 0 1 2 2v10a2 2 0 0 1 -2 2h-16a2 2 0 0 1 -2 -2v-10a2 2 0 0 1 2 -2zM8 21L16 21M12 17L12 21",
  alert:"M21.73 18l-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3M12 9v4M12 17h.01"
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
