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
