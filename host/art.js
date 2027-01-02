// Packaged panels only. The local illustration: a river with a bridge, a boat
// and two friends on a bench. Flat colours, no gradients. The portal draws the
// same river in policy/landscape.h, and tests/landscape.py compares the two.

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
// Each group has rows of a paint and a path. tests/landscape.py makes the C
// header from riverPicture. The water stands at 105 in the city, at 102 under
// the bridge, at 131 under the boat, and the bench stands on 200.
const riverArt = {
  city:[
    ["var(--city)", "M0 98q55-39 173-14l26 4 93 10V82h21v9h14V72h10v-4h10v18h14V61h20v21h8V71h12v14h33V69h17v23h16V78h23v9h22V61h7V49h3v12h5v26h10V69h23v17h89V65h19v24h15V60h21v23h11V67h34v43H0Z"],
    ["var(--lit)", "M366 66h9v3h-9Zm0 7h9v3h-9Zm-35 4h7v3h-7Zm0 7h7v3h-7Zm108-10h7v3h-7Zm35 9h10v3h-10Zm71-9h9v3h-9Zm0 7h9v3h-9Zm145-15h8v4h-8Zm0 9h8v4h-8Z"]
  ],
  bridge:[
    ["var(--bridge)", "M310 101H565v4H310ZM409 112l6-50h3l4 50Zm21 0-6-50h3l8 50Zm-84-11 70-39-57 39h3l54-37-65 37Zm151 0-71-39 55 39h-3l-51-37 65 37ZM385 101l31-38-16 38h-2l15-33-26 33Zm71 0-30-38 15 38h2l-14-33 25 33ZM375 105h5v7h-5Zm90 0h5v7h-5Zm67 0h5v7h-5Z"]
  ],
  boat:[
    ["#122742", "M200 126q47 6 100-2l-15 12h-70ZM249 68h2v61h-2Z"],
    ["#ffaf61", "M208 122l37-50v50Z"],
    ["#fff1d9", "M254 84q28 10 34 36l-34 3Z"]
  ],
  friends:[
    ["#061631", "M550 110H703V170H550ZM539 136h174v5H539Zm0 2h7v62h-7Zm168 0h7v62h-7ZM554 166h6v30h-6Zm140 0h6v33h-6Z"],
    ["#bc6646", "M554 113H699v9H554Zm0 12H699v9H554Zm0 12H699v9H554ZM545 155H708v8H545Z"],
    ["#ffb66a", "M554 113H699v2H554ZM545 154H708v2H545Z"],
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
    ["#06264a", "M647 42a24 24 0 1 1-48 0 24 24 0 1 1 48 0"],
    ["#67f7df", "M604 38q19-18 38 0l-4 4q-15-14-30 0Zm7 7q12-12 24 0l-4 4q-8-8-16 0Zm16 9a4 4 0 1 1-8 0 4 4 0 1 1 8 0"]
  ]
};

const riverPart = (name, x, y, size, more = {}) => drawing("g", {transform:"translate(" + +x.toFixed(1) + " " + +y.toFixed(1) + ") scale(" + +size.toFixed(3) + ")", ...more},
  ...riverArt[name].map(([fill, d]) => drawing("path", {fill, d})));
const riverShape = (fill, d) => drawing("path", {fill, d});

// The sky and the far bank for a box of any size. far is where the water begins,
// sun is [x, y, radius], town is where the bridge stands.
function riverSky(width, height, far, {sun, town = width / 2, clouds = [], clear, size = Math.max(1, width / 1400)}) {
  const n = value => +value.toFixed(1), [x, y, r] = sun, stars = [], towns = [];
  for (let i = 0; i < Math.min(60, width / 24); i++) stars.push("M" + n(i * 137.5 % width) + " " + n(8 + i * 61.8 % (far * .68)) + "h0");
  // The same houses again beside the first ones, until the bank is full.
  const start = town - 437 * size, step = 744 * size;
  for (let at = clear ? start : start - Math.ceil(start / step) * step; at < width; at += step) towns.push(at);
  return [riverShape("var(--sky)", "M0 0H" + width + "V" + n(far + 9) + "H0Z"),
    drawing("path", {stroke:"var(--star)", "stroke-width":2.4, "stroke-linecap":"round", d:stars.join("")}),
    riverShape("var(--haze)", "M0 " + n(far * .62) + "Q" + n(width * .25) + " " + n(far * .42) + " " + n(width * .5) + " " + n(far * .58) + "T" + width + " " + n(far * .46) + "V" + n(far + 9) + "H0Z"),
    drawing("circle", {cx:n(x), cy:n(y), r:n(r * 1.5), fill:"var(--halo)"}), drawing("circle", {cx:n(x), cy:n(y), r:n(r), fill:"var(--sun)"}),
    drawing("circle", {cx:n(x + r * .42), cy:n(y - r * .2), r:n(r * .86), fill:"var(--moon)"}),
    ...clouds.map(([left, top, scale]) => drawing("path", {fill:"var(--cloud)", transform:"translate(" + n(left) + " " + n(top) + ") scale(" + scale + ")",
      d:"M0 24a8 8 0 0 1 0-16h22a16 16 0 0 1 30-3 11 11 0 0 1 16 5h20a7 7 0 0 1 0 14z"})),
    riverShape("var(--mist)", "M0 " + n(far * .82) + "Q" + n(width * .3) + " " + n(far * .62) + " " + n(width * .62) + " " + n(far * .8) + "T" + width + " " + n(far * .72) + "V" + n(far + 9) + "H0Z"),
    ...towns.map(at => riverPart("city", at, far - 105 * size, size)),
    riverShape("var(--far)", "M0 " + n(far) + "H" + width + "V" + n(height) + "H0Z"), riverPart("bridge", start, far - 102 * size, size),
    drawing("path", {stroke:"var(--glint)", "stroke-width":3, "stroke-linecap":"round",
      d:[[-46, 16, 92], [-22, 27, 70], [-34, 38, 40]].map(([dx, dy, w]) => "M" + n(x + dx) + " " + n(far + dy) + "h" + w).join("") +
        [[.1, 22, 50], [.24, 34, 34], [.86, 20, 44]].map(([at, dy, w]) => "M" + n(width * at) + " " + n(far + dy) + "h" + w).join("")})];
}

const riverWave = (fill, width, y, high, height) => riverShape(fill, "M0 " + +y.toFixed(1) + "q" + width / 8 + " " + -high + " " + width / 4 + " 0t" + width / 4 + " 0 " + width / 4 + " 0 " + width / 4 + " 0V" + height + "H0Z");
// Two friends on their bench: right is the free space beside it, foot the ground.
const riverFriends = (width, foot, size, right) => riverPart("friends", width - right - 713 * size, foot - 200 * size, size);
const riverBoat = (x, y, size) => drawing("g", {class:"boat"}, riverPart("boat", x - 250 * size, y - 131 * size, size));

// The quiet river behind the headings and the sign-in page.
function riverScene(width, height, {far, friends, ...sky}) {
  const deep = height - far, bank = friends && width - friends[1] - 713 * friends[0], [size] = friends || [];
  return [...riverSky(width, height, far, sky), riverWave("var(--wave)", width, far + deep * .5, 14, height),
    riverWave("var(--deep)", width, far + deep * .82, -10, height),
    ...(friends ? [riverShape("var(--bank)", "M" + (bank + 430 * size) + " " + height + "Q" + (bank + 520 * size) + " " + (height - 34 * size) + " " + (bank + 610 * size) + " " + (height - 36 * size) +
      "L" + width + " " + (height - 44 * size) + "V" + height + "Z"), riverFriends(width, height, ...friends)] : [])];
}

// The customer page has no script, so its picture has one size: phones see the
// middle of it. The bench stands on the paper that follows, 98 above the end.
function riverPicture() {
  return [...riverSky(1600, 350, 158, {sun:[694, 104, 30], town:770, clouds:[[806, 62, .6], [420, 60, 1.1], [1130, 78, 1.2]]}),
    riverWave("var(--wave)", 1600, 226, 12, 350), riverBoat(676, 236, .62), riverWave("var(--deep)", 1600, 326, -10, 350), riverFriends(1600, 252, .74, 646)];
}
function landscape() {
  return drawing("svg", {class:"ridge", viewBox:"0 0 1600 350", preserveAspectRatio:"xMidYMin slice", "aria-hidden":"true"}, ...riverPicture());
}

// A picture that is drawn again when its box gets another size.
const sceneSizes = new ResizeObserver(list => { for (const {target} of list) target.paintScene(); });
function scenery(draw) {
  const svg = drawing("svg", {class:"scenery", "aria-hidden":"true"});
  svg.paintScene = () => {
    const {width, height} = svg.getBoundingClientRect();
    if (width && height) svg.replaceChildren(...draw(Math.round(width), Math.round(height)));
  };
  sceneSizes.observe(svg);
  return svg;
}

// The river as pictures, rendered from a model of the scene (see docs/RIVER.md):
// far water and town, a boat, and the two friends on their bench. Each has one
// file for the morning, the afternoon and the night. lux.css picks and places them.
function riverView(...layers) {
  const view = block("view", ...(layers.length ? layers : ["far", "boat", "near"]).map(name => node("i", "")));
  [...view.children].forEach((el, i) => { el.className = (layers.length ? layers : ["far", "boat", "near"])[i]; });
  view.setAttribute("aria-hidden", "true");
  return view;
}

// The picture of the customer page. The same one as SIGNAL in policy/beam.h.
function signalView(off) {
  const figure = document.createElement("figure"), stage = node("b", ""), parts = [];
  const path = (name, d) => drawing("path", {class:name, d});
  const wave = () => path("wave", "M0-11A17 17 0 0 1 0 11"), ping = () => drawing("circle", {class:"ping", cx:126, cy:164, r:9}), line = "M156 243C186 262 218 266 262 257";
  parts.push(drawing("defs", {}, drawing("linearGradient", {id:"sg"}, drawing("stop", {offset:0, "stop-color":"#8ff6ea", "stop-opacity":.6}), drawing("stop", {offset:1, "stop-color":"#8ff6ea", "stop-opacity":.06}))));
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
  const defs = drawing("svg", {width:0, height:0, class:"defs", "aria-hidden":"true"}, drawing("defs", {}, blend("kl-a", "#155f86", "#071a33"), blend("kl-b", "#ffbe6b", "#ff7a2f"),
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
