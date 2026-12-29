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

// The days left as a ring that empties, and the mark of Kahaf OS.
const daysRing = share => drawing("svg", {class:"ring", viewBox:"0 0 120 120", "aria-hidden":"true"}, drawing("circle", {cx:60, cy:60, r:50}),
  ...(share === null ? [] : [drawing("circle", {cx:60, cy:60, r:50, pathLength:100, "stroke-dasharray":Math.max(.1, share) + " 100", transform:"rotate(-90 60 60)"})]));
const brandMark = () => drawing("svg", {class:"logo", viewBox:"0 0 38 38", "aria-hidden":"true"},
  riverShape("#0b2239", "M10 0h18a10 10 0 0 1 10 10v18a10 10 0 0 1-10 10H10A10 10 0 0 1 0 28V10A10 10 0 0 1 10 0z"), riverShape("#ff9347", "M18 7v17H8z"), riverShape("#fff", "M21 11q8 4 9 13h-9z"),
  drawing("path", {fill:"none", stroke:"#7fe0ea", "stroke-width":3, "stroke-linecap":"round", d:"M7 29q4-3 8 0t8 0 8 0"}));

const iconPaths = {
  home:"M4 11l8-7 8 7v9h-5v-6H9v6H4z",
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
  gift:"M4 11h16v10H4zM3 7h18v4H3zM12 7v14M12 7q-5-1-4-4t4 4q5-1 4-4t-4 4",
  ban:"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M5.5 5.5l13 13",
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
