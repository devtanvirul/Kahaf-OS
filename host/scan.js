// Packaged billing only. Reads a QR code out of a picture, so that the router
// keeps the code itself and never the picture. ISO/IEC 18004, model 2, up to
// version 20 (97 modules), as far as payment codes need it.
const qrCorrection = { // correction bytes in a block, and blocks, for versions 1 to 20
  L:[[7,10,15,20,26,18,20,24,30,18,20,24,26,30,22,24,28,30,28,28], [1,1,1,1,1,2,2,2,2,4,4,4,4,4,6,6,6,6,7,8]],
  M:[[10,16,26,18,24,16,18,22,22,26,30,22,22,24,24,28,28,26,26,26], [1,1,1,2,2,4,4,4,5,5,5,8,9,9,10,10,11,13,14,16]],
  Q:[[13,22,18,26,18,24,18,22,20,24,28,26,24,20,30,24,28,28,26,30], [1,1,2,2,4,4,6,6,8,8,8,10,12,16,12,17,16,18,21,20]],
  H:[[17,28,22,16,22,28,26,26,24,28,24,28,22,24,24,30,28,28,26,28], [1,1,2,4,4,4,5,6,8,8,11,11,16,16,18,16,19,21,25,25]]};
const qrPower = new Uint8Array(512), qrLog = new Uint8Array(256);
for (let i = 0, x = 1; i < 255; i++) {
  qrPower[i] = qrPower[i + 255] = x;
  qrLog[x] = i;
  x = x << 1 ^ (x > 127 ? 0x11d : 0);
}
const qrTimes = (a, b) => a && b ? qrPower[qrLog[a] + qrLog[b]] : 0;

function qrAlignment(version) {
  if (version < 2) return [];
  const count = Math.floor(version / 7) + 2, step = Math.ceil((version * 4 + 4) / (count * 2 - 2)) * 2, places = [6];
  for (let at = version * 4 + 10; places.length < count; at -= step) places.splice(1, 0, at);
  return places;
}

// The modules that never hold data: 1 dark, 0 light, and null for all others.
function qrFrame(version) {
  const side = version * 4 + 17, frame = Array.from({length:side}, () => Array(side).fill(null)), places = qrAlignment(version), last = places.length - 1;
  const square = (cx, cy, reach, dark) => {
    for (let y = -reach; y <= reach; y++) for (let x = -reach; x <= reach; x++)
      if (frame[cy + y]?.[cx + x] !== undefined) frame[cy + y][cx + x] = dark(Math.max(Math.abs(x), Math.abs(y)));
  };
  for (let i = 0; i < side; i++) frame[6][i] = frame[i][6] = 1 - i % 2;
  for (const [x, y] of [[3, 3], [side - 4, 3], [3, side - 4]]) square(x, y, 4, far => far !== 2 && far !== 4 ? 1 : 0);
  places.forEach((y, i) => places.forEach((x, j) => {
    if (!(i === 0 && j === 0 || i === 0 && j === last || i === last && j === 0)) square(x, y, 2, far => far === 1 ? 0 : 1);
  }));
  for (let i = 0; i < 9; i++) for (const [x, y] of [[8, i], [i, 8], [side - 1 - i, 8], [8, side - 1 - i]]) if (frame[y][x] === null && (i < 8 || x === y)) frame[y][x] = 0;
  frame[side - 8][8] = 1;
  if (version > 6) {
    let rest = version;
    for (let i = 0; i < 12; i++) rest = rest << 1 ^ (rest >> 11) * 0x1f25;
    for (let i = 0, bits = version << 12 | rest; i < 18; i++) {
      const a = side - 11 + i % 3, b = Math.floor(i / 3);
      frame[a][b] = frame[b][a] = bits >> i & 1;
    }
  }
  return frame;
}

function qrFormat(level, mask) {
  const data = {L:1, M:0, Q:3, H:2}[level] << 3 | mask;
  let rest = data;
  for (let i = 0; i < 10; i++) rest = rest << 1 ^ (rest >> 9) * 0x537;
  return (data << 10 | rest) ^ 0x5412;
}

// Where the 15 bits of the format are, twice.
function qrFormatPlaces(side) {
  const one = [], two = [];
  for (let i = 0; i < 15; i++) {
    one.push(i < 6 ? [8, i] : i < 8 ? [8, i + 1] : i === 8 ? [7, 8] : [14 - i, 8]);
    two.push(i < 8 ? [side - 1 - i, 8] : [8, side - 15 + i]);
  }
  return [one, two];
}

// The order of the data modules: pairs of columns from the right, up and down.
function qrPath(frame) {
  const side = frame.length, path = [];
  for (let right = side - 1; right > 0; right -= 2) {
    if (right === 6) right = 5;
    const up = !((right + 1) & 2);
    for (let i = 0; i < side; i++) for (const x of [right, right - 1]) {
      const y = up ? side - 1 - i : i;
      if (frame[y][x] === null) path.push([x, y]);
    }
  }
  return path;
}
const qrMasks = [(x, y) => (x + y) % 2, (x, y) => y % 2, x => x % 3, (x, y) => (x + y) % 3, (x, y) => (Math.floor(x / 3) + Math.floor(y / 2)) % 2,
  (x, y) => x * y % 2 + x * y % 3, (x, y) => (x * y % 2 + x * y % 3) % 2, (x, y) => ((x + y) % 2 + x * y % 3) % 2];

// Corrects one block in place. False if it has too many errors.
function qrRepair(block, extra) {
  const wrong = () => Array.from({length:extra}, (_, i) => block.reduce((sum, byte) => qrTimes(sum, qrPower[i]) ^ byte, 0));
  const signs = wrong();
  if (!signs.some(Boolean)) return true;
  // Berlekamp and Massey: the polynomial whose roots are the places.
  let places = [1], before = [1], size = 0, gap = 1, scale = 1;
  for (let i = 0; i < extra; i++) {
    let off = signs[i];
    for (let j = 1; j <= size; j++) off ^= qrTimes(places[j] || 0, signs[i - j]);
    if (!off) { gap++; continue; }
    const factor = qrPower[(qrLog[off] - qrLog[scale] + 255) % 255], next = [...places];
    before.forEach((value, j) => { next[j + gap] = (next[j + gap] || 0) ^ qrTimes(value, factor); });
    for (let j = 0; j < next.length; j++) next[j] ||= 0;
    if (2 * size <= i) { before = places; size = i + 1 - size; scale = off; gap = 1; } else gap++;
    places = next;
  }
  if (2 * size > extra) return false;
  const at = (poly, x) => poly.reduceRight((sum, value) => qrTimes(sum, x) ^ value, 0), found = [];
  for (let i = 0; i < block.length; i++) if (!at(places, qrPower[(255 - i) % 255])) found.push(i);
  if (found.length !== size) return false;
  const sums = Array.from({length:extra}, (_, i) => places.reduce((sum, value, j) => j <= i ? sum ^ qrTimes(value, signs[i - j]) : sum, 0));
  for (const i of found) {
    const back = qrPower[(255 - i) % 255], slope = places.reduce((sum, value, j) => j % 2 ? sum ^ qrTimes(value, qrPower[(255 - i) * (j - 1) % 255]) : sum, 0);
    if (!slope) return false;
    block[block.length - 1 - i] ^= qrTimes(qrPower[i % 255], qrTimes(at(sums, back), qrPower[255 - qrLog[slope]]));
  }
  return !wrong().some(Boolean);
}

function qrText(bytes, version) {
  let at = 0, text = "";
  const read = count => {
    let value = 0;
    if (at + count > bytes.length * 8) throw new Error("Cut QR data");
    for (; count; count--, at++) value = value * 2 + (bytes[at >> 3] >> 7 - at % 8 & 1);
    return value;
  };
  const signs = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
  while (bytes.length * 8 - at >= 4) {
    const kind = read(4), wide = version > 9;
    if (!kind) break;
    if (kind === 7) { const first = read(8); if (first > 127) read(first > 191 ? 16 : 8); }
    else if (kind === 1) {
      let left = read(wide ? 12 : 10);
      for (; left; left -= Math.min(3, left)) text += String(read([0, 4, 7, 10][Math.min(3, left)])).padStart(Math.min(3, left), "0");
    } else if (kind === 2) {
      let left = read(wide ? 11 : 9);
      for (; left > 1; left -= 2) { const pair = read(11); text += signs[Math.floor(pair / 45)] + signs[pair % 45]; }
      if (left) text += signs[read(6)];
    } else if (kind === 4) {
      const part = Uint8Array.from({length:read(wide ? 16 : 8)}, () => read(8));
      text += new TextDecoder().decode(part);
    } else throw new Error("Unknown QR data");
  }
  return text;
}

// From modules as they were seen to the modules as they should be, and the text.
function qrDecode(seen) {
  const side = seen.length, version = (side - 17) / 4, frame = qrFrame(version), places = qrFormatPlaces(side);
  let best = {off:16};
  for (const level of "LMQH") for (let mask = 0; mask < 8; mask++) for (const list of places) {
    const bits = qrFormat(level, mask), off = list.reduce((sum, [x, y], i) => sum + (seen[y][x] !== (bits >> i & 1)), 0);
    if (off < best.off) best = {off, level, mask, bits};
  }
  if (best.off > 3) return null;
  const path = qrPath(frame), masked = qrMasks[best.mask], stream = new Uint8Array(path.length >> 3);
  for (let i = 0; i < stream.length * 8; i++) {
    const [x, y] = path[i];
    stream[i >> 3] |= (seen[y][x] ^ (masked(x, y) === 0)) << 7 - i % 8;
  }
  const extra = qrCorrection[best.level][0][version - 1], count = qrCorrection[best.level][1][version - 1];
  const small = Math.floor(stream.length / count) - extra, long = stream.length % count, order = Array.from({length:count}, () => []);
  // Shorter blocks come first and miss one data byte.
  let at = 0;
  for (let i = 0; i <= small; i++) for (let b = 0; b < count; b++) if (i < small || b >= count - long) order[b].push(at++);
  for (let i = 0; i < extra; i++) for (let b = 0; b < count; b++) order[b].push(at++);
  const data = [];
  for (const list of order) {
    const block = list.map(i => stream[i]);
    if (!qrRepair(block, extra)) return null;
    list.forEach((i, j) => { stream[i] = block[j]; });
    data.push(...block.slice(0, -extra));
  }
  let text;
  try { text = qrText(data, version); } catch { return null; }
  path.forEach(([x, y], i) => { frame[y][x] = (i < stream.length * 8 ? stream[i >> 3] >> 7 - i % 8 & 1 : 0) ^ (masked(x, y) === 0); });
  for (const list of places) list.forEach(([x, y], i) => { frame[y][x] = best.bits >> i & 1; });
  return {text, modules:frame};
}

// Dark and light, with one limit for the picture or one for each neighbourhood.
function qrDarkness(gray, width, height, near) {
  const dark = new Uint8Array(width * height);
  if (!near) {
    const count = new Array(256).fill(0);
    for (const value of gray) count[value]++;
    let all = 0, low = 0, below = 0, most = -1, limit = 128;
    count.forEach((n, i) => { all += n * i; });
    for (let i = 0; i < 255; i++) {
      low += count[i];
      below += i * count[i];
      const high = gray.length - low;
      if (!low || !high) continue;
      const between = low * high * (below / low - (all - below) / high) ** 2;
      if (between > most) { most = between; limit = i; }
    }
    for (let i = 0; i < dark.length; i++) dark[i] = gray[i] <= limit ? 1 : 0;
    return dark;
  }
  const sums = new Float64Array((width + 1) * (height + 1)), row = width + 1;
  for (let y = 0; y < height; y++) for (let x = 0, sum = 0; x < width; x++) {
    sum += gray[y * width + x];
    sums[(y + 1) * row + x + 1] = sums[y * row + x + 1] + sum;
  }
  for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
    const l = Math.max(0, x - near), r = Math.min(width, x + near + 1), t = Math.max(0, y - near), b = Math.min(height, y + near + 1);
    const mean = (sums[b * row + r] - sums[t * row + r] - sums[b * row + l] + sums[t * row + l]) / ((r - l) * (b - t));
    dark[y * width + x] = gray[y * width + x] < mean - 6 ? 1 : 0;
  }
  return dark;
}

// The three large corner marks: dark and light in the ratio 1:1:3:1:1 both ways.
function qrCorners(dark, width, height) {
  const found = [];
  const fits = runs => {
    const unit = runs.reduce((a, b) => a + b) / 7;
    return unit >= 1 && runs.every((run, i) => Math.abs(run - unit * (i === 2 ? 3 : 1)) < (i === 2 ? 1.5 : .75) * unit + .5) && unit;
  };
  // The five runs through a point along one direction, and the middle of them.
  const through = (x, y, dx, dy) => {
    const at = i => { const px = x + dx * i, py = y + dy * i; return px >= 0 && py >= 0 && px < width && py < height ? dark[py * width + px] : -1; };
    if (at(0) !== 1) return null;
    const run = (from, step, color) => { let i = from; while (at(i) === color) i += step; return i; };
    const a = run(0, -1, 1), b = run(a, -1, 0), c = run(b, -1, 1), d = run(0, 1, 1), e = run(d, 1, 0), f = run(e, 1, 1);
    const unit = fits([b - c, a - b, d - a - 1, e - d, f - e]);
    return unit && {unit, middle:(a + d) / 2};
  };
  for (let y = 0; y < height; y++) {
    const edges = [0];
    for (let x = 1; x < width; x++) if (dark[y * width + x] !== dark[y * width + x - 1]) edges.push(x);
    edges.push(width);
    for (let i = dark[y * width] ? 0 : 1; i + 5 < edges.length; i += 2) {
      if (!fits([1, 2, 3, 4, 5].map(k => edges[i + k] - edges[i + k - 1]))) continue;
      const x = Math.floor((edges[i + 2] + edges[i + 3]) / 2), down = through(x, y, 0, 1);
      if (!down) continue;
      const cy = Math.round(y + down.middle), side = through(x, cy, 1, 0);
      if (!side) continue;
      const spot = {x:x + side.middle + .5, y:y + down.middle + .5, unit:(side.unit + down.unit) / 2, count:1};
      const same = found.find(old => Math.hypot(old.x - spot.x, old.y - spot.y) < 2 * old.unit);
      if (same) {
        for (const key of ["x", "y", "unit"]) same[key] = (same[key] * same.count + spot[key]) / (same.count + 1);
        same.count++;
      } else found.push(spot);
    }
  }
  return found.sort((a, b) => b.count - a.count).slice(0, 12);
}

// A map from modules to the picture through four points.
function qrMap(from, to) {
  const rows = [];
  from.forEach(([x, y], i) => {
    const [u, v] = to[i];
    rows.push([x, y, 1, 0, 0, 0, -u * x, -u * y, u], [0, 0, 0, x, y, 1, -v * x, -v * y, v]);
  });
  for (let i = 0; i < 8; i++) {
    let top = i;
    for (let j = i + 1; j < 8; j++) if (Math.abs(rows[j][i]) > Math.abs(rows[top][i])) top = j;
    [rows[i], rows[top]] = [rows[top], rows[i]];
    if (Math.abs(rows[i][i]) < 1e-9) return null;
    for (let j = 0; j < 8; j++) if (j !== i) {
      const factor = rows[j][i] / rows[i][i];
      for (let k = i; k < 9; k++) rows[j][k] -= factor * rows[i][k];
    }
  }
  const m = rows.map((row, i) => row[8] / row[i]);
  return (x, y) => { const w = m[6] * x + m[7] * y + 1; return [(m[0] * x + m[1] * y + m[2]) / w, (m[3] * x + m[4] * y + m[5]) / w]; };
}

function qrSample(dark, width, height, map, side) {
  const dot = (x, y) => { const [u, v] = map(x, y), px = Math.floor(u), py = Math.floor(v); return px >= 0 && py >= 0 && px < width && py < height ? dark[py * width + px] : 0; };
  return Array.from({length:side}, (_, y) => Array.from({length:side}, (_, x) =>
    dot(x + .5, y + .5) * 2 + dot(x + .3, y + .5) + dot(x + .7, y + .5) + dot(x + .5, y + .3) + dot(x + .5, y + .7) > 3 ? 1 : 0));
}

function qrFind(gray, width, height) {
  let small = false;
  for (const near of [0, Math.round(Math.min(width, height) / 8), Math.round(Math.min(width, height) / 20)]) {
    const dark = qrDarkness(gray, width, height, near), spots = qrCorners(dark, width, height), triples = [];
    for (let i = 0; i < spots.length; i++) for (let j = i + 1; j < spots.length; j++) for (let k = j + 1; k < spots.length; k++) {
      const three = [spots[i], spots[j], spots[k]], units = three.map(s => s.unit);
      if (Math.max(...units) > 1.6 * Math.min(...units)) continue;
      const far = (a, b) => Math.hypot(a.x - b.x, a.y - b.y);
      // The corner lies across from the longest side.
      const corner = three.reduce((best, s) => { const rest = three.filter(o => o !== s); return !best || far(...rest) > best.long ? {s, rest, long:far(...rest)} : best; }, null);
      let [right, below] = corner.rest;
      const a = far(corner.s, right), b = far(corner.s, below), skew = Math.abs(a - b) / Math.max(a, b) + Math.abs(corner.long / Math.hypot(a, b) - 1);
      if (skew > .4) continue;
      if ((right.x - corner.s.x) * (below.y - corner.s.y) - (right.y - corner.s.y) * (below.x - corner.s.x) < 0) [right, below] = [below, right];
      triples.push({corner:corner.s, right, below, skew, modules:(a + b) / 2 / ((units[0] + units[1] + units[2]) / 3) + 7});
    }
    for (const {corner, right, below, skew, modules} of triples.sort((a, b) => a.skew - b.skew).slice(0, 12)) {
      const near = Math.round((modules - 17) / 4);
      if (near > 21 && near < 42 && skew < .05 && Math.min(corner.count, right.count, below.count) > 4) small = true;
      for (const version of [near, near - 1, near + 1, near - 2, near + 2]) {
        if (version < 1 || version > 20) continue;
        const side = version * 4 + 17, end = side - 3.5, last = [right.x + below.x - corner.x, right.y + below.y - corner.y];
        const from = [[3.5, 3.5], [end, 3.5], [3.5, end]], to = [corner, right, below].map(s => [s.x, s.y]);
        const flat = qrMap([...from, [end, end]], [...to, last]), maps = [flat];
        // A photo from the side: the small mark near the fourth corner says how much.
        if (flat && version > 1) {
          const middle = side - 6.5;
          let best = {hits:19};
          for (let dy = -4; dy <= 4; dy += .5) for (let dx = -4; dx <= 4; dx += .5) {
            let hits = 0;
            for (let y = -2; y <= 2; y++) for (let x = -2; x <= 2; x++) {
              const [u, v] = flat(middle + dx + x, middle + dy + y).map(Math.floor);
              hits += u >= 0 && v >= 0 && u < width && v < height && dark[v * width + u] === (Math.max(Math.abs(x), Math.abs(y)) === 1 ? 0 : 1) ? 1 : 0;
            }
            if (hits > best.hits || hits === best.hits && Math.hypot(dx, dy) < Math.hypot(best.dx, best.dy)) best = {hits, dx, dy};
          }
          if (best.hits > 19) maps.unshift(qrMap([...from, [middle, middle]], [...to, flat(middle + best.dx, middle + best.dy)]));
        }
        for (const map of maps) {
          const result = map && qrDecode(qrSample(dark, width, height, map, side));
          if (result) return result;
        }
      }
    }
  }
  return small ? "large" : null;
}

// What a Bangla QR says: fields of two digits, two digits of length and a value,
// with a checksum at the end. Null for any other text.
function banglaQr(text) {
  const fields = {}, bytes = new TextEncoder().encode(text);
  if (!/^000201/.test(text) || !/6304[0-9A-Fa-f]{4}$/.test(text)) return null;
  let sum = 0xffff;
  for (const byte of bytes.slice(0, -4)) {
    sum ^= byte << 8;
    for (let i = 0; i < 8; i++) sum = (sum << 1 ^ (sum & 0x8000 ? 0x1021 : 0)) & 0xffff;
  }
  if (sum !== parseInt(text.slice(-4), 16)) return null;
  // The lengths count letters, or bytes in some codes.
  for (const units of [[...text], null]) {
    const size = units ? units.length : bytes.length, cut = (a, b) => units ? units.slice(a, b).join("") : new TextDecoder().decode(bytes.slice(a, b));
    let at = 0;
    while (at < size) {
      const head = cut(at, at + 4), length = Number(head.slice(2));
      if (!/^\d{4}$/.test(head) || at + 4 + length > size) break;
      fields[head.slice(0, 2)] = cut(at + 4, at + 4 + length);
      at += 4 + length;
    }
    if (at === size) return {name:(fields["59"] || "").trim(), country:fields["58"] || "", amount:fields["54"] || ""};
  }
  return null;
}

// The picture of the owner. It stays in this browser.
async function qrPicture(file) {
  let picture;
  try { picture = await createImageBitmap(file); } catch { throw new Error("This is no PNG or JPG picture."); }
  try {
    for (const most of [900, 1600, 500]) {
      const scale = Math.min(1, most / Math.max(picture.width, picture.height));
      if (scale === 1 && most === 1600 && Math.max(picture.width, picture.height) <= 900) continue;
      const canvas = document.createElement("canvas");
      canvas.width = Math.max(1, Math.round(picture.width * scale));
      canvas.height = Math.max(1, Math.round(picture.height * scale));
      const paint = canvas.getContext("2d", {willReadFrequently:true});
      paint.fillStyle = "#fff"; // behind a picture without background
      paint.fillRect(0, 0, canvas.width, canvas.height);
      paint.imageSmoothingQuality = "high";
      paint.drawImage(picture, 0, 0, canvas.width, canvas.height);
      const {data} = paint.getImageData(0, 0, canvas.width, canvas.height), gray = new Uint8Array(data.length / 4);
      for (let i = 0; i < gray.length; i++) gray[i] = (data[4 * i] * 77 + data[4 * i + 1] * 150 + data[4 * i + 2] * 29) >> 8;
      const result = qrFind(gray, canvas.width, canvas.height);
      if (result === "large") throw new Error("This QR code is too fine for a phone screen. Use the QR of your payment app.");
      if (result) return result;
    }
  } finally { picture.close(); }
  throw new Error("No QR code was found. Use a sharp picture that shows the whole code.");
}
