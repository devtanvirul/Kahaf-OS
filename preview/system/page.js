// The page around the real system: the bar on top, the customer's phone, the
// guide, and the wires between the panel and the compiled programs.
// openPanel() holds the panel's own scripts, unchanged, see build.mjs.
(async () => {
  "use strict";
  const el = (tag, props = {}, ...kids) => {
    const one = Object.assign(document.createElement(tag), props);
    one.append(...kids.filter(kid => kid != null));
    return one;
  };
  const bengali = n => String(n).replace(/\d/g, d => "০১২৩৪৫৬৭৮৯"[d]);
  const native = {setTimeout:window.setTimeout.bind(window), setInterval:window.setInterval.bind(window), Date, fetch:window.fetch?.bind(window)};
  const wait = ms => new Promise(done => native.setTimeout(done, ms));
  // A phone can stop the page while it hides. Clocks of other days need no more.
  const password = "kahaf-demo";

  // ---- the frame ----
  const host = el("div", {id:"demo"}), root = host.attachShadow({mode:"open"});
  root.innerHTML = "<style>" + demoStyle + "</style>" + demoFrame;
  // The panel locks everything beside an open customer. The demo stays usable.
  Object.defineProperty(host, "inert", {get:() => true, set() {}});
  document.body.prepend(host);
  const part = id => root.getElementById(id);
  let toastTimer;
  function toast(text, long) {
    const box = part("toast");
    box.replaceChildren(...[].concat(text).map(line => el("p", {textContent:line})));
    box.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = native.setTimeout(() => { box.hidden = true; }, long ? 9000 : 4500);
  }
  part("toast").onclick = () => { part("toast").hidden = true; };

  // ---- the programs of the router ----
  await wait(30);
  const system = await kahafSystem({print() {}, printErr() {}}), text = p => system.UTF8ToString(p);
  const given = [];
  const arg = s => {
    const size = system.lengthBytesUTF8(s) + 1, p = system._malloc(size);
    system.stringToUTF8(s, p, size);
    given.push(p);
    return p;
  };
  const freed = () => { while (given.length) system._free(given.pop()); };
  const bad = text(system._demo_boot());
  if (bad) throw new Error("ডেমো চালু হয়নি: " + bad);
  native.setInterval(() => system._demo_tick(), 1000);

  // ---- the clock ----
  const shifted = () => system._demo_clock();
  window.Date = class extends native.Date {
    constructor(...given) { if (given.length) super(...given); else super(shifted()); }
    static now() { return shifted(); }
  };
  function paintDay() {
    part("date").textContent = new Intl.DateTimeFormat("bn-BD", {timeZone:"Asia/Dhaka", weekday:"short", day:"numeric", month:"short"}).format(new native.Date(shifted()));
  }
  paintDay();

  // ---- what the browser asks the router for ----
  const jar = {session:"", stay:""};
  let down = 0;
  function ask(route, headers, body) {
    const cookie = route === "/api/resume" ? jar.stay : jar.session;
    const raw = text(system._demo_panel(arg(route), arg(cookie), arg(headers.get("X-Kahaf-CSRF") || ""), arg(body), system.lengthBytesUTF8(body)));
    freed();
    const cut = raw.indexOf("\r\n\r\n"), head = raw.slice(0, cut), status = Number(head.slice(9, 12)) || 503;
    for (const [, name, value] of head.matchAll(/Set-Cookie: __(Host-kahaf|Secure-kahaf-stay)=([0-9a-f]*)/g))
      jar[name === "Host-kahaf" ? "session" : "stay"] = value ? "__" + name + "=" + value : "";
    return new Response(raw.slice(cut + 4), {status, headers:{"Content-Type":"application/json"}});
  }
  const never = new Promise(() => {});
  async function wire(url, options = {}) {
    url = String(url);
    if (system._demo_written()) down = performance.now() + 14000;
    if (down > performance.now()) throw new TypeError("Failed to fetch");
    await wait(25);
    if (url.startsWith("/api/")) {
      const answer = ask(url, new Headers(options.headers), options.body || "");
      window.demoWatch?.(url, options.body, answer.status);
      after(url);
      return answer;
    }
    if (url === "/") return new Response("");
    throw new TypeError("Failed to fetch");
  }
  // Only the firmware file goes this way.
  window.XMLHttpRequest = class {
    upload = {};
    #headers = new Headers();
    #open = true;
    open() {}
    abort() { this.#open = false; this.onabort?.(); }
    setRequestHeader(name, value) { this.#headers.set(name, value); }
    async send(file) {
      const bytes = new Uint8Array(await file.arrayBuffer());
      for (let i = 1; i <= 10 && this.#open; i++) {
        await wait(120);
        this.upload.onprogress?.({lengthComputable:true, loaded:bytes.length * i / 10, total:bytes.length});
      }
      if (!this.#open) return;
      const at = system._malloc(bytes.length);
      system.HEAPU8.set(bytes, at);
      const ok = system._demo_upload(arg(jar.session), arg(this.#headers.get("X-Kahaf-CSRF") || ""), at, bytes.length);
      system._free(at);
      freed();
      this.status = ok ? 200 : 403;
      this.onload?.();
    }
  };
  window.confirm = () => true;
  // A modal window would lock the bar and the phone beside it, so the panel's
  // windows open as plain ones over a shade.
  HTMLDialogElement.prototype.showModal = function showModal() {
    const shade = el("div", {className:"demo-shade"});
    this.before(shade);
    this.addEventListener("close", () => shade.remove(), {once:true});
    this.classList.add("demo-modal");
    this.show();
  };
  EventTarget.prototype.addEventListener.call(document, "keydown", event => {
    const top = [...document.querySelectorAll("dialog.demo-modal[open]")].pop();
    if (event.key === "Escape" && top && !event.defaultPrevented && top.dispatchEvent(new Event("cancel", {cancelable:true}))) top.close();
  });
  const press = HTMLAnchorElement.prototype.click;
  HTMLAnchorElement.prototype.click = function click() {
    if (this.download) toast("ফাইল তৈরি: " + this.download + "। এই পাতা ফাইল নামাতে না-ও দিতে পারে, আসল প্যানেলে নামবে।");
    press.call(this);
  };

  // ---- the panel, opened again wherever a router would load the page again ----
  let life = 0, panel = null, view = "";
  const keep = (box, name, second) => {
    const plain = box[name];
    box[name] = function(...given) {
      const mine = life, run = given[second];
      if (typeof run === "function") given[second] = function(...args) { if (mine === life) return run.apply(this, args); };
      return plain.apply(this === undefined ? window : this, given);
    };
  };
  keep(window, "setTimeout", 0);
  keep(window, "setInterval", 0);
  keep(window, "requestAnimationFrame", 0);
  const listen = EventTarget.prototype.addEventListener;
  const watched = (type, run, options) => {
    if (typeof run !== "function") return run;
    const mine = life;
    return function(event) { if (mine === life) return run.call(this, event); };
  };
  for (const target of [window, document])
    target.addEventListener = function(type, run, options) { return listen.call(target, type, watched(type, run), options); };
  document.documentElement.lang = "bn";

  async function load() {
    const back = panel?.here() || view;
    life++;
    for (const box of document.querySelectorAll("dialog[open]")) box.close();
    for (const one of [...document.body.children]) if (one !== host && one.tagName !== "SCRIPT") one.remove();
    document.body.className = "";
    host.insertAdjacentHTML("afterend", demoPanel);
    // A panel that was closed gets no more answers, so it stops where it is.
    const mine = life, own = (...given) => mine !== life ? never : wire(...given).then(answer => mine === life ? answer : never);
    panel = openPanel(() => { view = panel?.here() || ""; load(); }, own);
    document.dispatchEvent(new Event("panel-ready"));
    await enter();
    if (back) panel.view(back);
  }
  async function enter() {
    const field = document.getElementById("password"), form = document.getElementById("login");
    if (!field) return;
    field.value = password;
    form.requestSubmit();
    for (let i = 0; i < 100 && !panel.signed(); i++) await wait(50);
  }
  // After "Sign out" the password is ready, so one press goes on.
  native.setInterval(() => {
    const field = document.getElementById("password");
    if (field && panel && !panel.signed() && !field.value && document.activeElement !== field) field.value = password;
  }, 800);

  // ---- the phone of a customer ----
  const phone = part("screen"), shell = phone.attachShadow({mode:"open"}), picker = part("who");
  const closed = new Map(); // phones that are done with today's reminder
  let current = 0, address = "/", turn = 0, refresh;
  const gadgets = () => text(system._demo_gadgets()).trimEnd().split("\n").map(line => {
    const [index, name, mac, here, owner, person] = line.split("\t");
    return {index:Number(index), name, mac, here:here === "1", owner, person};
  });
  const nets = ["ইন্টারনেট বন্ধ", "গ্রেস চলছে", "ইন্টারনেট চালু"];
  function paintPicker() {
    picker.replaceChildren(...gadgets().map(g => new Option((g.person || "নতুন ফোন, কারও নামে নেই") + " · " + g.name + " · " + nets[system._demo_internet(g.index)], g.index, false, g.index === current)));
    const state = system._demo_internet(current);
    part("net").className = "net n" + state;
    part("net").textContent = nets[state];
  }
  function request(method, path, body) {
    const lines = [method + " " + path + " HTTP/1.1", "Host: 10.66.0.1:8080", "Accept: text/html,application/xhtml+xml"];
    if (body !== undefined) lines.push("Origin: http://10.66.0.1:8080", "Content-Type: application/x-www-form-urlencoded", "Content-Length: " + body.length);
    const raw = lines.join("\r\n") + "\r\n\r\n" + (body || "");
    const answer = text(system._demo_phone(current, arg(raw), raw.length));
    freed();
    if (system._demo_sign() === 1) closed.set(current, new native.Date(shifted() + 21600000).toISOString().slice(0, 10));
    const cut = answer.indexOf("\r\n\r\n"), head = answer.slice(0, cut);
    return {status:Number(head.slice(9, 12)), to:/^Location: (.*)$/m.exec(head)?.[1].trim(), again:/^Refresh: (\d+); url=(.*)$/m.exec(head), html:answer.slice(cut + 4)};
  }
  function portal(method, path, body) {
    clearTimeout(refresh);
    const mine = ++turn, spot = path.split("#")[1];
    path = path.split("#")[0];
    let answer = request(method, path, body);
    for (let i = 0; i < 5 && (answer.status === 303 || answer.status === 302) && answer.to; i++) {
      path = answer.to.replace(/^http:\/\/[^/]+/, "") || "/";
      answer = request("GET", path);
    }
    address = path;
    part("address").textContent = "10.66.0.1" + path;
    const css = [...answer.html.matchAll(/<style>([^]*?)<\/style>/g)].map(m => m[1]).join("")
      .replace(/:root\b/g, ":host").replace(/\bbody\{/g, ".page{").replace(/100vw/g, "100cqw").replace(/100vh/g, "100cqh");
    shell.innerHTML = "<style>:host{display:block;container-type:inline-size}.page{min-height:100%}" + css + "</style><div class=page>" + answer.html.replace(/^[^]*?(?=<main)/, "") + "</div>";
    phone.scrollTop = 0;
    const target = spot && shell.getElementById(spot);
    if (target) phone.scrollTop = target.getBoundingClientRect().top - phone.getBoundingClientRect().top - 20;
    if (answer.again && !(answer.again[2] === "/" && path === "/"))
      refresh = native.setTimeout(() => { if (mine === turn && !part("side").hidden) portal("GET", answer.again[2]); }, answer.again[1] * 1000);
    paintPicker();
  }
  // Any website: the rules let the phone through, lead it to the notice, or neither.
  function browse() {
    const state = system._demo_internet(current), day = new native.Date(shifted() + 21600000).toISOString().slice(0, 10);
    if (state === 2 || (state === 1 && (closed.get(current) === day || !system._demo_notices()))) {
      clearTimeout(refresh);
      turn++;
      address = "";
      part("address").textContent = "example.com";
      shell.innerHTML = "<style>:host{display:block}.site{padding:40px 24px;text-align:center;font:16px/1.6 system-ui,'Noto Sans Bengali',sans-serif;color:#0b2239}.site b{display:block;font-size:44px}.site h1{font-size:23px;margin:8px 0}</style>" +
        "<div class=site><b>🌐</b><h1>ওয়েবসাইট খুলেছে</h1><p>এই ফোনে ইন্টারনেট চলছে।" + (state === 1 ? " আজকের বিলের কথা একবার জানানো হয়ে গেছে, তাই আর আটকাচ্ছে না।" : "") + "</p></div>";
    } else if (system._demo_notices()) portal("GET", "/");
    else {
      clearTimeout(refresh);
      part("address").textContent = "example.com";
      shell.innerHTML = "<div style=\"padding:60px 24px;text-align:center;font:16px/1.6 system-ui,sans-serif;color:#555\">ইন্টারনেট নেই</div>";
    }
    paintPicker();
  }
  shell.addEventListener("click", event => {
    const link = event.target.closest("a[href]");
    if (!link) return;
    event.preventDefault();
    const to = link.getAttribute("href");
    if (to.startsWith("/")) portal("GET", to);
    else toast(to.startsWith("tel:") ? "আসল ফোনে এখানে কল চালু হবে: " + to.slice(4) : "আসল ফোনে এখানে অন্য অ্যাপ খুলবে।");
  });
  shell.addEventListener("submit", event => {
    event.preventDefault();
    portal("POST", event.target.getAttribute("action") || "/", new URLSearchParams(new FormData(event.target)).toString());
  });
  picker.onchange = () => { current = Number(picker.value); browse(); };
  part("again").onclick = () => address ? portal("GET", address) : browse();
  part("site").onclick = browse;
  part("bill").onclick = () => portal("GET", "/bill");
  function openPhone(owner, bill) {
    if (owner !== undefined) current = gadgets().find(g => g.owner === String(owner))?.index ?? current;
    side("phone");
    if (bill) portal("GET", "/bill"); else browse();
  }
  // What the owner saves reaches the phone at once.
  let later;
  function after(url) {
    if (!/confirm|save|batch|postpone|service-set|refuse|journal|guest-code|mode/.test(url) || part("side").hidden) return;
    clearTimeout(later);
    later = native.setTimeout(() => {
      paintPicker();
      if (phone.offsetParent && address === "") browse();
      else if (phone.offsetParent && !shell.activeElement) portal("GET", address);
    }, 400);
  }

  // ---- the side: phone or guide ----
  function side(which) {
    const box = part("side");
    box.hidden = !which;
    host.classList.toggle("docked", Boolean(which));
    document.documentElement.classList.toggle("demo-docked", Boolean(which));
    for (const name of ["phone", "guide"]) {
      part(name).hidden = which !== name;
      part("to-" + name).setAttribute("aria-pressed", String(which === name));
    }
    part("to-panel").setAttribute("aria-pressed", String(!which));
    if (which !== "phone") clearTimeout(refresh);
  }
  part("to-panel").onclick = part("close").onclick = () => side("");
  part("to-phone").onclick = () => part("phone").hidden || part("side").hidden ? openPhone() : side("");
  part("to-guide").onclick = () => side(part("guide").hidden || part("side").hidden ? "guide" : "");
  const narrow = () => matchMedia("(max-width:1099px)").matches;

  // ---- another day ----
  const states = {1:"বন্ধ", 2:"মেয়াদ শেষ", 3:"ফ্রি", 4:"চালু", 5:"গ্রেস"};
  const people = () => new Map(text(system._demo_people()).trimEnd().split("\n").map(line => { const [id, state, name] = line.split("\t"); return [id, {state, name}]; }));
  part("next").onclick = async () => {
    const before = people(), button = part("next");
    button.disabled = true;
    await wait(20);
    system._demo_days(1);
    paintDay();
    const lines = [];
    for (const [id, one] of people()) {
      const old = before.get(id);
      if (old && old.state !== one.state) lines.push(one.name + ": " + states[old.state] + " থেকে " + states[one.state]);
    }
    toast(["এক দিন এগোল। " + (lines.length ? "আজ যা বদলাল:" : "আজ কারও অবস্থা বদলায়নি।"), ...lines], true);
    await load();
    if (!part("side").hidden && !part("phone").hidden) browse();
    button.disabled = false;
  };

  // ---- the guide ----
  const seen = node => node && node.offsetParent !== null;
  async function find(want, inside = document) {
    for (let i = 0; i < 80; i++) {
      const hit = typeof want === "function" ? want() : [...inside.querySelectorAll("button,summary,a.button")].filter(seen).find(b => {
        const words = b.textContent.trim();
        return want instanceof RegExp ? want.test(words) : words === want;
      });
      if (hit) return hit;
      await wait(75);
    }
    return null;
  }
  function show(node) {
    if (!node) return;
    node.scrollIntoView({block:"center", behavior:"instant"});
    node.classList.add("demo-here");
    native.setTimeout(() => node.classList.remove("demo-here"), 3500);
  }
  const heading = words => () => [...document.querySelectorAll("h2,h3")].filter(seen).find(h => h.textContent.trim().startsWith(words));
  const tab = async (id, name) => {
    panel.view("Customers");
    panel.customer(String(id));
    const button = await find(() => [...document.querySelectorAll(".sheet .tabs button")].filter(seen).find(b => b.textContent.trim() === name));
    button?.click();
  };
  const clear = () => {
    for (const box of document.querySelectorAll("dialog[open]")) box.close();
    for (const button of document.querySelectorAll(".sheet .sheet-close")) if (seen(button)) button.click();
  };
  const steps = {
    settings:async () => { panel.view("Billing"); (await find("Billing settings"))?.click(); show(await find(() => [...document.querySelectorAll("dialog[open] select")].find(seen))); },
    pay:async () => { panel.view("Billing"); (await find("Collect bill"))?.click(); },
    claim:async () => { panel.view("Overview"); show(await find(heading("Payment")) || await find(/claim|sent the money/i)); },
    summary:async () => { panel.view("Billing"); show(await find(heading("Billing summary"))); },
    dues:async () => { panel.view("Billing"); const b = await find("Collection list"); if (b) { b.click(); show(b); } },
    tabs:() => tab(3, "Billing"),
    receipt:() => tab(2, "Payments"),
    notes:() => tab(8, "Notes"),
    batch:async () => { panel.view("Customers"); [...document.querySelectorAll("button")].find(b => b.textContent.trim() === "Clear filters" && seen(b))?.click(); const b = await find("Select customers"); b?.click(); show(b); },
    devices:() => panel.devices("new"),
    named:async () => { panel.devices(""); show(await find(() => [...document.querySelectorAll("#nearby article,#nearby .card")].find(seen))); },
    conflicts:async () => { panel.view("Devices"); (await find("Conflicts"))?.click(); },
    tasks:async () => { panel.view("Overview"); show(await find(heading("Today"))); },
    report:async () => { panel.view("Billing"); const b = await find(/Business report/); b?.click(); },
    backups:() => panel.backups(),
    sessions:async () => { panel.view("Billing"); show(await find(/Sign out everywhere/)); },
    texts:() => panel.view("Portal texts"),
    network:() => panel.view("Network"),
    test:() => panel.view("Router test"),
    firmware:async () => {
      panel.view("Firmware update");
      const input = await find(() => document.querySelector("#update input[type=file]")), box = new DataTransfer();
      const tail = '{"metadata_version":"1.1","supported_devices":["cudy,wr3000s-v1"],"note":"demo"}';
      box.items.add(new File([new Uint8Array(5 * 1048576), tail], "kahaf-os-0.66.0-r1-cudy_wr3000s-v1-sysupgrade-demo.bin"));
      input.files = box.files;
      input.dispatchEvent(new Event("change"));
      const field = await find(() => { const f = document.querySelector("#update input[type=password]"); return seen(f) ? f : null; });
      if (field) { field.value = password; show(field); }
    },
    grace:() => openPhone(1), expired:() => openPhone(13), waiting:() => openPhone(4), active:() => openPhone(2), promised:() => openPhone(9), blocked:() => openPhone(8),
    guest:() => { current = gadgets().find(g => g.owner === "0")?.index ?? 0; side("phone"); browse(); },
    tomorrow:() => part("next").click(),
  };
  part("guide").addEventListener("click", async event => {
    const button = event.target.closest("[data-go]");
    if (!button) return;
    const name = button.dataset.go, phonePage = ["grace", "expired", "waiting", "active", "promised", "blocked", "guest"].includes(name);
    if (!phonePage && narrow()) side("");
    clear();
    button.disabled = true;
    try { await steps[name](); } catch (error) { console.error(error); toast("এই পাতা এখন খোলা গেল না। আবার চাপুন।"); }
    button.disabled = false;
  });

  await load();
  part("loading").remove();
  paintPicker();
  if (location.hash !== "#panel") side("guide");
  window.demoReady = {steps, load, side, openPhone, system};
})().catch(error => {
  const box = document.getElementById("demo")?.shadowRoot?.getElementById("loading") || document.body;
  box.textContent = "ডেমোটা খুলতে পারেনি। Chrome, Edge, Firefox বা Safari-র নতুন ভার্সনে খুলুন। (" + error.message + ")";
  console.error(error);
});
