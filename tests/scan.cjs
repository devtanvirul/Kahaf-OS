// The QR reader of the panel against codes made by another program (Python
// qrcode 8), upright and as photos show them. No packages needed.
const assert = require("assert"), fs = require("fs"), path = require("path"), vm = require("vm");
vm.runInThisContext(fs.readFileSync(path.join(__dirname, "../host/scan.js"), "utf8") + ";globalThis.scan = {qrFind, banglaQr};");
const {qrFind, banglaQr} = globalThis.scan;
const codes = JSON.parse(fs.readFileSync(path.join(__dirname, "scan.json"), "utf8")).map(([text, side, data]) => {
  const bits = Buffer.from(data, "base64");
  return {text, modules:Array.from({length:side}, (_, y) => Array.from({length:side}, (_, x) => bits[(y * side + x) >> 3] >> 7 - (y * side + x) % 8 & 1))};
});

// Draws modules through a map from the picture to modules. Four samples a pixel.
function draw(modules, width, height, map, light = () => [20, 240]) {
  const gray = new Uint8Array(width * height);
  for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
    let dark = 0;
    for (const [dx, dy] of [[.25, .25], [.75, .25], [.25, .75], [.75, .75]]) {
      const [u, v] = map(x + dx, y + dy);
      dark += modules[Math.floor(v)]?.[Math.floor(u)] || 0;
    }
    const [black, white] = light(x / width, y / height);
    gray[y * width + x] = white + (black - white) * dark / 4;
  }
  return [gray, width, height];
}
const same = (found, code, name) => {
  assert(found && found !== "large", name + ": not found");
  assert.equal(found.text, code.text, name);
  assert.deepEqual(found.modules, code.modules, name + ": modules");
};
for (const code of codes) {
  const side = code.modules.length, size = (side + 8) * 4;
  same(qrFind(...draw(code.modules, size, size, (x, y) => [x / 4 - 4, y / 4 - 4])), code, "version " + (side - 17) / 4);
}
const pay = codes.at(-1), side = pay.modules.length, size = 420, middle = side / 2;
const turned = (degrees, scale = 7, tilt = 0) => (x, y) => {
  const a = degrees * Math.PI / 180, w = 1 + tilt * (y - size / 2) / size, u = (x - size / 2) / scale * w, v = (y - size / 2) / scale * w;
  return [middle + u * Math.cos(a) + v * Math.sin(a), middle - u * Math.sin(a) + v * Math.cos(a)];
};
for (const degrees of [3, -11, 20, 90, 180, 270]) same(qrFind(...draw(pay.modules, size, size, turned(degrees))), pay, degrees + " degrees");
for (const tilt of [.1, -.15]) same(qrFind(...draw(pay.modules, size, size, turned(2, 6.5, tilt))), pay, "tilt " + tilt);
same(qrFind(...draw(pay.modules, size, size, turned(0), (x, y) => [10 + 150 * x, 60 + 190 * x])), pay, "a shadow");
// Damage: a tenth of the code cannot be read. The clean code comes back.
const torn = pay.modules.map((row, y) => row.map((dark, x) => Math.hypot(x - middle, y - middle) < side * .13 ? 0 : dark));
same(qrFind(...draw(torn, size, size, turned(0))), pay, "a logo in the middle");
assert.equal(qrFind(...draw([[0]], size, size, () => [9, 9])), null);
assert.equal(qrFind(...draw(torn.map((row, y) => y > 12 && y < side - 9 ? row.map(() => 0) : row), size, size, turned(0))), null, "too much damage");
let seed = 7;
assert.equal(qrFind(Uint8Array.from({length:size * size}, () => (seed = seed * 16807 % 2147483647) & 255), size, size), null);

assert.deepEqual(banglaQr(pay.text), {name:"TANVIR ISLAM", country:"BD", amount:""});
for (const text of ["", "https://example.com", pay.text.slice(0, -1) + (pay.text.endsWith("0") ? "1" : "0"), pay.text.replace("TANVIR", "TANVIP"), "0002016304ABCD"]) assert.equal(banglaQr(text), null, text);
console.log("PASS QR reader: " + codes.length + " codes of versions 1 to 20, turned, tilted, shaded and damaged, and the fields of a payment QR");
