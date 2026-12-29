// Packaged panels only. The local illustrations: the landscape
// and the router. Flat colours, no gradients. Both are decoration, and the
// router is a drawing, not a photo. The portal draws the same landscape in
// policy/landscape.h, and tests/landscape.py compares the two.

// Every picture in the panel is decoration. Its text stands beside it.
function drawing(tag, attributes, ...children) {
  const el = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) el.setAttribute(name, value);
  el.append(...children);
  return el;
}

// The phone and the console share one drawing. Dhaka has a fixed UTC+6 clock.
// Keep these boundaries in sync with river_palette in policy/landscape.h.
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

// Only paths and solid fills, also used by the script-free customer page.
// Each row has a paint and a path. tests/landscape.py derives the C header.
const waterfront = [
  // Sky, sun or moon, stars and birds
  ["var(--sky)", "M0 0H760V200H0Z"],
  ["var(--haze)", "M0 117L379 61 545 68 760 41V200H0Z"],
  ["var(--sun)", "M523 50a22 22 0 1 1-44 0 22 22 0 1 1 44 0"],
  ["var(--phase)", "M501 28a22 22 0 0 1 21 28q-32 2-21-28Z"],
  ["var(--light)", "M172 53h31l9-5h21l3 5h17v3h-81ZM234 27h28v2h-28ZM356 37h25l5-4h15l6 4h16v2h-67ZM502 61h41l7-3h20v6h-68ZM318 61h29v2h-29ZM585 19l1 3 3 1-3 1-1 3-1-3-3-1 3-1ZM540 22h3v3h-3ZM451 15h2v2h-2ZM337 23h3v3h-3Z"],
  ["var(--city)", "M420 52q7-2 10 3 4-7 12-6-9 3-12 10-3-5-10-7m25-16q4-1 7 2 4-5 10-3-6 1-10 6-3-4-7-5"],
  // The far bank
  ["var(--city)", "M0 98q55-39 173-14l26 4 93 10V82h21v9h14V72h10v-4h10v18h14V61h20v21h8V71h12v14h33V69h17v23h16V78h23v9h22V61h7V49h3v12h5v26h10V69h23v17h89V65h19v24h15V60h21v23h11V67h34v43H0Z"],
  ["var(--lit)", "M366 66h9v3h-9Zm0 7h9v3h-9Zm-35 4h7v3h-7Zm0 7h7v3h-7Zm108-10h7v3h-7Zm35 9h10v3h-10Zm71-9h9v3h-9Zm0 7h9v3h-9Zm145-15h8v4h-8Zm0 9h8v4h-8Z"],
  ["var(--water)", "M0 105H760V200H0Z"],
  ["var(--light)", "M130 120h60v3h-60Zm56 17h36v2h-36Zm81 20h25v2h-25ZM347 117h27v2h-27Zm48 10h33v2h-33Zm25 5h35v2h-35Zm45-17h66v3h-66Zm14 6h25v3h-25Zm11 7h21v2h-21Zm-23 8h33v2h-33Zm7 6h37v2h-37Zm-3 8h10v2h-10Zm57-30h22v3h-22Z"],
  // A small sailing boat
  ["#122742", "M200 126q47 6 100-2l-15 12h-70ZM249 68h2v61h-2Z"],
  ["#ffaf61", "M208 122l37-50v50Z"],
  ["#fff1d9", "M254 84q28 10 34 36l-34 3Z"],
  ["var(--lit)", "M218 140h58v2h-58Zm17 6h24v2h-24Z"],
  // Cable bridge and promenade
  ["var(--bridge)", "M310 101H565v4H310ZM409 112l6-50h3l4 50Zm21 0-6-50h3l8 50Zm-84-11 70-39-57 39h3l54-37-65 37Zm151 0-71-39 55 39h-3l-51-37 65 37ZM385 101l31-38-16 38h-2l15-33-26 33Zm71 0-30-38 15 38h2l-14-33 25 33ZM375 105h5v7h-5Zm90 0h5v7h-5Zm67 0h5v7h-5Z"],
  ["#0c203e", "M0 149l192 43 568-33v41H0ZM270 165l490-39v4l-490 39Zm0 14 490-36v3l-490 36ZM270 165h5v23h-5ZM359 156h5v35h-5Zm97-7h5v31h-5Zm55-6h5v32h-5Z"],
  ["#071a37", "M0 0H207q-9 18-29 12-7 17-24 12l-12 14q-21 72-2 151H0ZM760 0v173h-19l-2-75q-7-62-50-75l-7 2 4-5q-15 3-17-11l-14 2 7-11Zm-65 18 39 31-15-27-15 2 3-6Z"],
  ["#14335a", "M457 200l303-46v46Z"],
  ["#0a1733", "M724 170V61l-7-29-6-1 14-9v-6h4v6l14 9-7 1-6 29v109Z"],
  ["var(--sun)", "M720 34h13l-4 20h-5Z"],
  // Bench
  ["#061631", "M550 110H703V170H550ZM539 136h174v5H539Zm0 2h7v62h-7Zm168 0h7v62h-7ZM554 166h6v30h-6Zm140 0h6v33h-6Z"],
  ["#bc6646", "M554 113H699v9H554Zm0 12H699v9H554Zm0 12H699v9H554ZM545 155H708v8H545Z"],
  ["#ffb66a", "M554 113H699v2H554ZM545 154H708v2H545Z"],
  // Two friends on their phones
  ["#06162e", "M571 139l17-31 27 3q21 54-3 51h-33l4-17Zm54 20 2-42 47-3q17 19 5 46Z"],
  ["#ffac70", "M586 81l9 2 10 9-10 12-11-10ZM650 87h12l5 9-16 10-9-8Z"],
  ["#03b9af", "M569 139l-9-9 4-25q1-6 19-12l13 7 8-6q14 2 18 16l2 22-10 9-11-11Z"],
  ["#047b88", "M563 133l18-18 3-12-1 21 24-8 5-12 3 19 7 8-6 13-16-15Z"],
  ["#ff8036", "M625 137l2-31q3-8 16-12 9 14 23-1 17 5 19 16l3 20-10 12-16-9-21 9Z"],
  ["#d05030", "M630 119l7-6 3 8 17 4 12-16v10l16 11-6 8-22-5-25 6Z"],
  ["#081832", "M578 78q-4-20 14-20 20-1 17 18l-9 1-14 9ZM638 77q-8-15 9-15 9-9 21 3 7 7 0 19Z"],
  ["#ffb177", "M585 73q5 1 9-5l12 5q1 23-13 17-8-3-8-17ZM640 74l16-6 7 7q1 11-11 15-10 3-12-16Z"],
  ["#10203c", "M587 79q9 12 16 5-6 14-16-1ZM643 84q8 5 17-5-2 10-9 12-5 0-8-7ZM590 76q2 2 5 0-2 4-5 0Zm10 1q2 2 5 0-2 4-5 0Zm42 0q2 2 5 0-2 4-5 0Zm10-1q2 2 5 0-2 4-5 0ZM594 82q3 2 7 0-3 5-7 0Zm51 0q4 2 7-1-2 5-7 1Z"],
  ["#64769c", "M580 81q-4-23 14-22-15 3-12 22ZM576 72h8v12h-8Z"],
  ["#09152b", "M592 105l13 1-2 17h-14ZM642 105h12l3 17h-13Z"],
  ["#ffb177", "M578 121l11-9 7 1-4 7-10 6Zm36 0-10-9-6 3 4 6 9 5Zm17-1 10-9 7 2-5 8-10 5Zm36 2-13-11-5 4 5 6 9 6Z"],
  ["#0b203d", "M633 140l26 44 12-6-23-43Z"],
  ["#fff1de", "M657 184l13-8 13 11q-6 9-22 5Z"],
  ["#182e50", "M555 171l39-46q12-7 20 9l-19 65h-17l10-46-24 27ZM625 142q3-18 14-14l15 17 12-14q13-11 13 10l-35 53-15-7 13-26Z"],
  ["#0a1933", "M589 151l11-12-7 17-11 40h-6Zm48 31 28-47-14 11-16-15 10 28Z"],
  ["#ffac70", "M557 169l10 8-10 11-13-8Zm75 11 14 8-7 11-17-6Z"],
  ["#fff1de", "M544 177l16 9-3 8q-8 2-25-12Zm36 13h15v10h-30q-3-5 15-10Zm42-3 18 9-2 4h-27q-4-5 11-13Z"],
  // Hotspot
  ["#06264a", "M647 42a24 24 0 1 1-48 0 24 24 0 1 1 48 0"],
  ["#67f7df", "M604 38q19-18 38 0l-4 4q-15-14-30 0Zm7 7q12-12 24 0l-4 4q-8-8-16 0Zm16 9a4 4 0 1 1-8 0 4 4 0 1 1 8 0"]
];
function landscape() {
  return drawing("svg", {class:"ridge", viewBox:"0 0 760 200", preserveAspectRatio:"xMaxYMid slice", "aria-hidden":"true"},
    ...waterfront.map(([fill,d]) => drawing("path", {fill,d})));
}

let routerArts = 0;
function routerArt() {
  const id = "ribs" + ++routerArts;
  const g = (attributes, ...children) => drawing("g", attributes, ...children);
  const p = (d, attributes) => drawing("path", {d, ...attributes});
  const rods = [], waves = [], slots = [];
  for (let i = 0; i < 23; i++) slots.push(p("M" + i * 4 + " 0v19", {stroke:"#24272d", "stroke-width":2.4}));
  for (let i = 0; i < 6; i++) waves.push(drawing("ellipse", {cx:252, cy:194, rx:159 + i * 34, ry:53 + i * 15,
    stroke:"#8bf6ed", opacity:+(.55 / (i + 1)).toFixed(3)}));
  for (const [x, y, turn] of [[152,167,-16], [354,159,14], [219,130,-5], [295,129,6]])
    rods.push(g({transform:"translate(" + x + " " + y + ") rotate(" + turn + ")"},
      drawing("rect", {x:-8, y:-106, width:16, height:109, rx:5, fill:"#243658"}),
      p("M-5 -101v75", {stroke:"#e8efff", opacity:.36}),
      drawing("rect", {x:-9, y:-16, width:18, height:23, rx:5, fill:"#17191d"}),
      p("M-8 -13H8", {stroke:"#50fbe3", "stroke-width":2})));
  return drawing("svg", {class:"art", viewBox:"0 0 506 280", "aria-hidden":"true"},
    drawing("defs", {},
      drawing("pattern", {id, width:5, height:4, patternUnits:"userSpaceOnUse", patternTransform:"skewX(-58)"},
        p("M1 0v4", {stroke:"#111318", "stroke-width":2}), p("M3 0v4", {stroke:"#cbd1de", "stroke-opacity":.23}))),
    ...waves,
    drawing("ellipse", {cx:247, cy:194, rx:141, ry:34, fill:"#000", opacity:.65}), ...rods,
    p("M103 155l205 20 95-31v30q0 7-10 11l-94 41q-9 4-22 2l-162-36q-12-3-12-11Z", {fill:"#11213a"}),
    p("M106 160l173 37q12 3 23-2l98-43", {stroke:"#50fbe3", "stroke-width":2}),
    p("M110 148l107-37q7-2 18-1l158 25q23 5 3 15l-94 42q-8 4-23 2l-166-35q-20-4-3-11Z", {fill:"#415375", stroke:"#a6a9b3"}),
    p("M117 151l108-37 163 26-96 45Z", {fill:"url(#" + id + ")", opacity:.78}),
    g({transform:"matrix(1 .2 -1 .5 246 144)"}, drawing("rect", {x:-27, y:-17, rx:6, width:54, height:34, fill:"#272a32"}),
      p("M-11 -10V10M10 -10L-10 1 11 10", {stroke:"#f7f7fa", "stroke-width":4})),
    g({transform:"translate(128 177) skewY(12)", stroke:"#6effba", "stroke-width":3, "stroke-linecap":"round"},
      p("M0 0h1m8 0h1m8 0h1m8 0h1"), p("M112 0h28", {stroke:"#50fbe3"})),
    g({transform:"translate(305 199) skewY(-24)"}, ...slots));
}

const iconPaths = {
  logo:"M5 4v16M19 4 5 15m6-4 8 9",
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
  qr:"M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h3v3M21 14v7h-7v-1M17 21v-1",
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
