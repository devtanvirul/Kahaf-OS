// Packaged panels only. The pictures of the approved Ridge look: the landscape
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

function landscape() {
  const p = (fill, d, more) => drawing("path", {fill, d, ...more});
  const pine = (x, y, h, fill) => p(fill, "M0-50L-7-31H-4L-11-19H-7L-15-4H-2V3H2V-4H15L7-19H11L4-31H7Z",
    {transform:"translate(" + x + " " + +y.toFixed(2) + ") scale(" + h / 50 + ")"});
  const trees = (n, x, y, fill) => Array.from({length:n}, (_, i) => pine(x + i * 9, y + Math.sin(i * .24) * 7, 12 + (i * 17) % 25, fill));
  return drawing("svg", {class:"ridge", viewBox:"0 0 760 200", preserveAspectRatio:"xMaxYMid slice", "aria-hidden":"true"},
    p("#28675e", "M0 0h760v200H0z"),
    drawing("circle", {fill:"#ffdb85", cx:550, cy:89, r:60}),
    p("none", "M345 48h51m-22-7h61m200 12h63m-73 6h31M258 80h37m4 0h9", {stroke:"#95c6a6", "stroke-width":2, "stroke-linecap":"round"}),
    p("#6bad90", "M150 152L317 88l39 9 64-35 63 30 43-8 55 31L700 44l60 25v131H150Z"),
    p("#a4d0a7", "M375 87l45-25 47 23-36-10 4 8-21-11-8 9-4-3ZM665 65l35-21 41 17-34-8-14 10 3-8Z"),
    p("#408573", "M100 183L250 112l74 14 38-15 94 26 61-33 71 21 53-36 52 18 67-39v132H100Z"),
    p("#80bd9d", "M363 147h337v53H280Z"),
    p("#c8d990", "M516 151h68l-38 3h-30Zm10 9h49l-17 3h-32Zm-18 9h72l-6 2h-66Z"),
    p("#194f47", "M0 94l206 53 111-19 75 21 122 7-184 44H0ZM576 152l69-36 115-11v95H550l87-39Z"),
    ...trees(16, 260, 145, "#194f47"), ...trees(14, 650, 120, "#194f47"),
    drawing("g", {transform:"translate(449 53)", "stroke-linecap":"round"},
      p("none", "M-16 106L0 0l16 106M-12 91l22-22H-10l16-24H-6l9-17M-11 77l23 21", {stroke:"#0b342e", "stroke-width":4}),
      drawing("circle", {fill:"#def787", r:5}),
      p("none", "M-11-10a15 15 0 0 0 0 20m22 0a15 15 0 0 0 0-20M-18-18a25 25 0 0 0 0 36m36 0a25 25 0 0 0 0-36",
        {stroke:"#def787", "stroke-width":2.4})),
    p("#103e37", "M0 0h45l94 63 94 20 85 63 153 14 92 40H0ZM580 200l180-78v78Z"),
    ...trees(19, 177, 128, "#103e37"), ...trees(15, 339, 164, "#103e37"),
    pine(725, 180, 112, "#0b322b"), pine(679, 193, 72, "#0b322b"), pine(751, 194, 84, "#0b322b"),
    p("#0b322b", "M612 200l148-50v50Z"),
    p("none", "M525 60q6-1 10 5 4-6 11-5m16-13q4 0 7 4 4-5 8-4m1 29q5-1 8 4 3-5 9-4",
      {stroke:"#143d37", "stroke-linecap":"round", "stroke-width":2}));
}

let routerArts = 0;
function routerArt() {
  const id = "ribs" + ++routerArts;
  const g = (attributes, ...children) => drawing("g", attributes, ...children);
  const p = (d, attributes) => drawing("path", {d, ...attributes});
  const floor = [], rods = [], waves = [], slots = [];
  for (let i = 0; i < 16; i++) floor.push(p("M" + (i * 44 - 80) + " 290l160-130M" + (i * 44 - 80) + " 140l160 130"));
  for (let i = 0; i < 23; i++) slots.push(p("M" + i * 4 + " 0v19", {stroke:"#24272d", "stroke-width":2.4}));
  for (let i = 0; i < 6; i++) waves.push(drawing("ellipse", {cx:252, cy:194, rx:159 + i * 34, ry:53 + i * 15,
    stroke:"#31e6c2", opacity:+(.82 / (i + 1)).toFixed(3)}));
  for (const [x, y, turn] of [[152,167,-16], [354,159,14], [219,130,-5], [295,129,6]])
    rods.push(g({transform:"translate(" + x + " " + y + ") rotate(" + turn + ")"},
      drawing("rect", {x:-8, y:-106, width:16, height:109, rx:5, fill:"#243658"}),
      p("M-5 -101v75", {stroke:"#e8efff", opacity:.36}),
      drawing("rect", {x:-9, y:-16, width:18, height:23, rx:5, fill:"#17191d"}),
      p("M-8 -13H8", {stroke:"#31e6c2", "stroke-width":2})));
  return drawing("svg", {class:"art", viewBox:"0 0 506 280", "aria-hidden":"true"},
    drawing("defs", {},
      drawing("pattern", {id, width:5, height:4, patternUnits:"userSpaceOnUse", patternTransform:"skewX(-58)"},
        p("M1 0v4", {stroke:"#111318", "stroke-width":2}), p("M3 0v4", {stroke:"#cbd1de", "stroke-opacity":.23}))),
    g({stroke:"#31e6c2", "stroke-width":.5, opacity:.15}, ...floor), ...waves,
    drawing("ellipse", {cx:247, cy:194, rx:141, ry:34, fill:"#000", opacity:.65}), ...rods,
    p("M103 155l205 20 95-31v30q0 7-10 11l-94 41q-9 4-22 2l-162-36q-12-3-12-11Z", {fill:"#11213a"}),
    p("M106 160l173 37q12 3 23-2l98-43", {stroke:"#31e6c2", "stroke-width":2}),
    p("M110 148l107-37q7-2 18-1l158 25q23 5 3 15l-94 42q-8 4-23 2l-166-35q-20-4-3-11Z", {fill:"#415375", stroke:"#a6a9b3"}),
    p("M117 151l108-37 163 26-96 45Z", {fill:"url(#" + id + ")", opacity:.78}),
    g({transform:"matrix(1 .2 -1 .5 246 144)"}, drawing("rect", {x:-27, y:-17, rx:6, width:54, height:34, fill:"#272a32"}),
      p("M-11 -10V10M10 -10L-10 1 11 10", {stroke:"#f7f7fa", "stroke-width":4})),
    g({transform:"translate(128 177) skewY(12)", stroke:"#6effba", "stroke-width":3, "stroke-linecap":"round"},
      p("M0 0h1m8 0h1m8 0h1m8 0h1"), p("M112 0h28", {stroke:"#31e6c2"})),
    g({transform:"translate(305 199) skewY(-24)"}, ...slots));
}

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
