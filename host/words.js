// Packaged billing only. Every text and button of the customer pages, with the
// page of the router beside it. The rules for a text are the ones of
// policy/words.c, the first texts are those of the billing portal settings.
const wordsView = document.createElement("section");
let openWords; // Opens the texts of one page of the portal by its name.
let wordsList = null, wordsBusy = false;

// The words the owner changed, as policy/words.h stores them.
function wordsEncode(own) {
  const encoder = new TextEncoder(), bytes = [];
  for (const [number, text] of [...own].sort(([a], [b]) => a - b)) {
    const part = encoder.encode(text);
    bytes.push(number, part.length >> 8, part.length & 255, ...part);
  }
  return Uint8Array.from(bytes);
}

async function writeWords(own) {
  const bytes = wordsEncode(own), part = 110;
  for (let at = 0; !at || at < bytes.length; at += part) {
    const last = at + part >= bytes.length;
    const {frame} = await post("words-save", {frame:at.toString(16).padStart(4, "0") + (last ? "01" : "00") + hexBytes(bytes.subarray(at, at + part))});
    if (frame !== "01") throw new Error("Not saved");
  }
}

{
  // A place in the settings of the portal is a number from 256 on, like its sign in a sample.
  const setting = (at, label, letters, look = {}) => ({number:256 + at, label, letters, sample:portalPages.Expired, hides:false, ...look});
  const due = [["Name", "{name}"], ["Bill", "{bill}"], ["Due date", "{due}"], ["Days passed", "{days}"]];
  const settings = {
    name:[setting(0, "Network name", 30), setting(1, "Support phone", 24, {hint:"The buttons that call you, and WhatsApp when it has no number of its own. Empty hides them."}),
      setting(2, "Payment instructions", 180, {hint:"Opens under the button to the payment instructions.", sample:portalPages.Grace}), setting(7, "Show the customer's phone number", 0, {sample:portalPages.Active})],
    due:[setting(3, "Title", 90, {sample:portalPages.Grace}), setting(4, "Message", 650, {sample:portalPages.Grace, tokens:[...due, ["Days left", "{left}"], ["Last day", "{date}"]]}),
      setting(10, "Close after (5 to 60 seconds)", 2, {sample:portalPages.Grace})],
    ended:[setting(5, "Title", 90), setting(6, "Message", 650, {tokens:due})],
    fresh:[setting(8, "Title", 90, {sample:portalPages["New device"]}), setting(9, "Message", 650, {sample:portalPages["New device"]})]
  };
  // enum WordGroup in policy/samples.h, with the settings that belong to each.
  const groups = [["Bill due", 0, settings.due], ["Expired", 1, settings.ended], ["Internet on", 2], ["Money sent", 3], ["New device", 4, settings.fresh],
    ["Blocked", 5], ["Pay next month", 6], ["All buttons", 7], ["WhatsApp", 9], ["Messages", 8], ["Name & phone", -1, settings.name]];
  const whatsappPages = [["g", "Bill due"], ["d", "Expired"], ["s", "Money sent"], ["o", "Internet on"], ["n", "New device"], ["b", "Blocked"]], order = "gdosnb";
  const pills = block("pills"), fields = block("fields"), stage = block("portal-stage"), info = node("p", ""), pageInfo = node("p", "");
  const save = overviewButton("Save", () => store()), standard = overviewButton("Standard texts", () => reset()), show = overviewButton("See the page", () => stageBox.scrollIntoView({block:"start"}));
  const versions = [], history = document.createElement("select");
  history.setAttribute("aria-label","Earlier versions this session");
  const restore = overviewButton("Preview earlier texts", () => {
    const version = versions[history.selectedIndex];
    if (!version || wordsBusy || !values) return;
    if (saved !== state()) { info.textContent = "Save or discard edits before opening an earlier version."; return; }
    const [entries,settings] = JSON.parse(version.content);
    own.clear();
    for (const [id,text] of entries) own.set(id,text);
    values = settings;
    paint();
    info.textContent = "Earlier version loaded for review. Save to apply it.";
  });
  const revisions = block("actions",history,restore);
  revisions.hidden = true;
  const own = new Map(), samples = new Map(), undo = overviewButton("Discard changes", () => discard()), kept = chip("", "plain"), caption = node("p", ""), stageBox = block("stage-box", caption, stage);
  const columns = block("portal-columns", block("panel words", node("h2", "Page"), pills, fields, info, block("actions", save, undo, standard, show, kept), revisions), stageBox);
  let values = null, revision = "", saved = "", group = 0, page = -1, lit = -1, timer, serial = 0;
  save.className = "primary";
  show.className = "to-phone";
  info.setAttribute("role", "status");
  pageInfo.setAttribute("role", "status");
  pills.setAttribute("role", "group");
  pills.setAttribute("aria-label", "Page");
  groups.forEach(([name], i) => pills.append(overviewButton(name, () => { group = i; lit = -1; paint(); })));
  wordsView.id = "words";
  wordsView.hidden = true;
  wordsView.append(pageHead(wordsView, "Portal texts", node("p", "Change every text and button that customers see. The phone shows it while you type.")), pageInfo, columns);
  columns.hidden = true;
  portalView.before(wordsView);

  const now = number => number > 255 ? values[number - 256] : own.get(number) ?? wordsList[number].standard;
  const state = () => JSON.stringify([[...own].sort(([a], [b]) => a - b), values]);
  const wordNow = (number, mine) => mine ? own.get(number) ?? null : now(number);
  function put(number, text) {
    info.textContent = "";
    if (number > 255) values[number - 256] = text;
    else if (text === wordsList[number].standard) own.delete(number);
    else own.set(number, text);
    draw();
    paintKept();
  }
  // Which pages have words that are not saved, in the bar and on their buttons.
  const belongs = (at, i) => at > 255 ? (groups[i][2] || []).some(item => item.number === at) :
    at === portalWords.whatsapp || at === portalWords.pages ? groups[i][1] === 9 : wordsList[at]?.group === groups[i][1];
  function changes() {
    if (!saved || !values) return [];
    const [before, settings] = JSON.parse(saved), old = new Map(before);
    return [...new Set([...old.keys(), ...own.keys()])].filter(at => old.get(at) !== own.get(at)).concat(values.flatMap((text, i) => text === settings[i] ? [] : [256 + i]));
  }
  function paintKept() {
    const list = changes();
    kept.className = "chip " + (list.length ? "warn" : "good");
    kept.textContent = list.length ? list.length + (list.length === 1 ? " text" : " texts") + " not saved" : "All saved";
    undo.hidden = !list.length;
    [...pills.children].forEach((pill, i) => { pill.classList.toggle("changed", list.some(at => belongs(at, i))); pill.title = pill.classList.contains("changed") ? "Has unsaved changes" : ""; });
  }
  function discard() {
    const [before, settings] = JSON.parse(saved);
    own.clear();
    for (const [at, text] of before) own.set(at, text);
    values = settings;
    paint();
    info.textContent = "The saved texts are back.";
  }

  // The page of the field in use, drawn again when typing stops for a moment.
  function draw() {
    clearTimeout(timer);
    timer = setTimeout(async () => {
      const attempt = ++serial, session = generation;
      try {
        if (!samples.has(page)) samples.set(page, await readSample(page));
        if (attempt !== serial || session !== generation || !values) return;
        const draft = [...values], seconds = Number(draft[10]);
        draft[10] = String(seconds >= 5 && seconds <= 60 ? seconds : 10);
        stage.replaceChildren(sampleCopy(samples.get(page), draft, wordNow, lit));
        const mark = stage.querySelector(".lit");
        if (mark) stage.scrollTop += mark.getBoundingClientRect().top - stage.getBoundingClientRect().top - stage.clientHeight / 3;
      } catch {
        if (attempt === serial && session === generation) stage.replaceChildren(node("p", "This page could not be read. Choose it again."));
      }
    }, 120);
  }
  function look(item) {
    page = item.sample;
    lit = item.number;
    draw();
  }

  function field(item) {
    const {number, label, letters, hides} = item, id = "word" + number, box = block("word"), name = node("label", label), head = block("word-head", name);
    name.htmlFor = id;
    box.append(head);
    if (number === 263) {
      const toggle = document.createElement("input");
      Object.assign(toggle, {type:"checkbox", id, className:"toggle", checked:values[7] === "1"});
      toggle.setAttribute("role", "switch");
      toggle.onchange = () => { put(number, toggle.checked ? "1" : "0"); look(item); };
      head.append(toggle);
      return box;
    }
    const input = document.createElement(letters > 100 && number !== portalWords.whatsapp ? "textarea" : "input");
    Object.assign(input, {id, maxLength:letters, value:now(number), autocomplete:"off"});
    if (input.tagName === "TEXTAREA") input.rows = letters > 300 ? 4 : 2;
    if (number === 257) input.type = "tel";
    if (number === 266) Object.assign(input, {type:"number", min:5, max:60, step:1, inputMode:"numeric"});
    input.oninput = () => put(number, input.value.replace(/[\r\n]+/g, number > 255 ? "\n" : " "));
    input.onfocus = () => look(item);
    if (hides && number < portalWords.whatsapp) {
      const shown = document.createElement("input"), side = node("label", "Show");
      Object.assign(shown, {type:"checkbox", className:"toggle", checked:now(number) !== ""});
      shown.setAttribute("role", "switch");
      shown.setAttribute("aria-label", "Show: " + label);
      side.className = "show";
      side.append(shown);
      head.append(side);
      input.disabled = !shown.checked;
      let before = now(number) || wordsList[number].standard;
      shown.onchange = () => {
        if (!shown.checked && input.value.trim()) before = input.value;
        input.value = shown.checked ? before : "";
        input.disabled = !shown.checked;
        put(number, input.value);
        look(item);
      };
    }
    box.append(input);
    if (label.startsWith("Beside the ring") || label==="Under the number of days")
      box.append(node("small","Shared by Bill due and Internet on. Changing this text affects both pages."));
    if (number!==266) {
      const count=node("small","");
      const update=()=>{count.textContent=[...input.value].length+" / "+letters;};
      input.addEventListener("input",update);
      box.append(count);
      update();
    }
    const given = number < 256 ? wordsList[number].standard.match(/\{[a-z]+\}/g) || [] : [], tokens = item.tokens || given.map(token => [token, token]);
    if (tokens.length) {
      const row = block("inserts");
      row.setAttribute("role", "group");
      row.setAttribute("aria-label", "Insert into " + label);
      for (const [text, token] of tokens) row.append(overviewButton(text, () => {
        if (input.value.length + token.length > letters) { info.textContent = "This text is full. Shorten it first."; return; }
        input.setRangeText(token, input.selectionStart, input.selectionEnd, "end");
        input.focus();
        input.dispatchEvent(new Event("input"));
      }));
      box.append(row);
    }
    if (item.hint) box.append(node("small", item.hint));
    return box;
  }

  // The number or link, and the pages with the button.
  function whatsapp() {
    const to = field({...wordsList[portalWords.whatsapp], number:portalWords.whatsapp, label:"WhatsApp number or link",
      hint:"For example 01700000000, https://wa.me/8801700000000 or the link of a group. Empty uses the support phone."}), input = to.querySelector("input");
    const usual = payQr.open & 1 && payQr.open & 8 ? "s" + ((payQr.shown & 5) === 5 ? "d" : "") + ((payQr.shown & 3) === 3 ? "g" : "") : "";
    const boxes = whatsappPages.map(([letter, text]) => {
      const box = document.createElement("input"), label = node("label", "");
      box.type = "checkbox";
      box.checked = (own.get(portalWords.pages) ?? usual).includes(letter);
      box.onchange = () => {
        own.set(portalWords.pages, [...order].filter(one => boxes[whatsappPages.findIndex(([name]) => name === one)].checked).join(""));
        look({number:portalWords.button, sample:{g:0, d:2, s:7, o:11, n:15, b:19}[letter]});
      };
      label.append(box, text);
      choices.append(label);
      return box;
    }, info), typed = input.oninput;
    input.placeholder = values[1];
    // The first number brings the button to every page. Before that it stood beside the open apps only.
    input.oninput = () => {
      typed();
      if (!input.value.trim() || own.has(portalWords.pages) || usual.length) return;
      for (const box of boxes) box.checked = true;
      own.set(portalWords.pages, order);
    };
    input.onfocus = () => look({number:portalWords.button, sample:portalPages.Expired});
    return [to, block("word", node("h3", "Show the button on"), choices, node("small",
      "A customer without internet can send the message over mobile data. After expiry it also works over the Wi-Fi when WhatsApp text is switched on under Bangla QR."))];
  }
  const choices = block("choices");
  choices.setAttribute("role", "group");
  choices.setAttribute("aria-label", "Show the button on");

  function paint() {
    [...pills.children].forEach((pill, i) => pill.setAttribute("aria-pressed", String(i === group)));
    const [, number, first = []] = groups[group], words = wordsList.map((word, i) => ({...word, number:i})).slice(1);
    const all = [...first, ...words.filter(word => number === 7 ? /button/i.test(word.label) : number === 9 ? word.number === portalWords.button : word.group === number)];
    const rank = ({label}) => /^Title/.test(label) ? 0 : /^Message/.test(label) ? 1 : 2;
    all.sort((a, b) => rank(a) - rank(b));
    choices.replaceChildren();
    fields.replaceChildren(...all.map(field), ...(number === 9 ? whatsapp() : []));
    standard.hidden = number < 0;
    caption.textContent = "Preview: " + groups[group][0] + ", with the texts from this page. The details are invented.";
    paintKept();
    page = all[0].sample;
    draw();
  }

  function reset() {
    const [name, number] = groups[group];
    for (const [i, word] of wordsList.entries()) if (word && (number === 7 ? /button/i.test(word.label) : number === 9 ? i === portalWords.button : word.group === number)) own.delete(i);
    for (const {number:at} of groups[group][2] || []) values[at - 256] = portalStandard[at - 256] ?? values[at - 256];
    paint();
    info.textContent = "Standard texts for " + name + ". Press Save to keep them.";
  }

  // The first thing that is wrong, with the page and the field that hold it.
  function problem() {
    for (const [number, text] of own) {
      const word = wordsList[number];
      const allowed=word.standard.match(/\{[a-z]+\}/g)||[];
      for (const token of text.match(/\{[^{}]*\}/g)||[])
        if (!allowed.includes(token)) return ["Unknown placeholder "+token+" in "+word.label+".",number];
      if (number === portalWords.whatsapp) {
        let to = text.trim();
        if (/^(wa\.me|chat\.whatsapp\.com|www\.|api\.whatsapp\.com)/i.test(to)) to = "https://" + to;
        if (!/^https:/.test(to)) to = to.replace(/[\s()-]/g, "");
        if (to && !whatsappTarget(to)) return ["WhatsApp: write a number such as 01700000000 or a link that starts with https://.", number];
        if (to) own.set(number, to);
        else own.delete(number);
      } else if (number !== portalWords.pages && !text.trim() && !(word.hides && !text)) return ["Write a text for \"" + word.label + "\"" + (word.hides ? " or switch it off." : "."), number];
    }
    if ([...own.values()].some(text => /[\0-\x1f\x7f]/.test(text))) return ["A text contains invalid characters.", -1];
    if (wordsEncode(own).length > 16384) return ["All texts together are too long. Shorten some of them.", -1];
    const text = portalProblem(values);
    return text ? [text, 256] : null;
  }

  async function store() {
    if (wordsBusy || !csrf || !wordsList) return;
    values[10] = String(Number(values[10]));
    const wrong = problem(), before = JSON.parse(saved), session = generation, current = editing;
    if (wrong) {
      const word = wordsList[wrong[1]], at = groups.findIndex(([, number]) => number === word?.group);
      if (at >= 0 && !byId("word" + wrong[1])) { group = at; paint(); }
      byId("word" + wrong[1])?.focus();
      info.textContent = wrong[0];
      return;
    }
    if (state() === saved) { info.textContent = "Nothing was changed."; return; }
    lock(true);
    info.textContent = "Saving…";
    let text, words = false;
    try {
      if (JSON.stringify(before[0]) !== JSON.stringify([...own].sort(([a], [b]) => a - b))) await writeWords(own);
      words = true;
      if (JSON.stringify(before[1]) !== JSON.stringify(values)) {
        const approval = await reviewPortal(current, revision, portalPayload(values));
        await portalFrame("confirm", approval, 8, current);
        ({revision} = await readPortal(current));
      }
      if (session!==generation) return;
      versions.unshift({content:saved,at:new Date().toLocaleTimeString("en-GB",{timeZone:"Asia/Dhaka"})});
      versions.length=Math.min(versions.length,5);
      history.replaceChildren(...versions.map((v,i)=>new Option("Before save "+v.at+" · "+(i+1),String(i))));
      revisions.hidden=false;
      saved = state();
      text = "Saved. Customers see it at once.";
    } catch (error) {
      text = refused(error) ? "Not saved. " + error.message : words ? "The texts of this page are saved, but the title, message, name or phone may not be. Open this page again to see what is saved." :
        error.status === 400 ? "Not saved. The router did not accept a text." : "The answer of the router was lost. Open this page again to see what is saved.";
    }
    if (session !== generation) return;
    lock(false);
    paint();
    info.textContent = text;
  }

  function lock(on) {
    wordsBusy = on;
    for (const el of columns.querySelectorAll("input,textarea,button")) el.disabled = on;
  }

  async function open() {
    // What was typed and not saved stays.
    if (wordsBusy || !csrf || (values && state() !== saved)) return;
    const session = generation;
    pageInfo.textContent = "Reading…";
    wordsBusy = true;
    let read = null;
    try { read = [await readWords(), await readPortal(editing), await readPayQr()]; } catch { /* shown below */ }
    if (session !== generation) return;
    wordsBusy = false;
    columns.hidden = !read;
    pageInfo.textContent = read ? "" : "The texts could not be read. Open this page again.";
    if (!read) return;
    wordsList = read[0];
    ({values, revision} = read[1]);
    own.clear();
    wordsList.forEach((word, i) => { if (word && word.own !== null) own.set(i, word.own); });
    samples.clear();
    saved = state();
    info.textContent = "";
    paint();
  }
  addView("Portal texts", wordsView, open, "edit", "Workspace");
  openWords = name => {
    const at = groups.findIndex(([title]) => title === name);
    if (at >= 0) { group = at; lit = -1; }
    showView(wordsView);
    if (values && !wordsBusy && at >= 0) paint();
    open();
  };

  const close = closeLive;
  closeLive = () => {
    close();
    clearTimeout(timer);
    wordsList = values = null;
    wordsBusy = false;
    own.clear();
    samples.clear();
    saved = "";
    versions.length=0;
    history.replaceChildren();
    revisions.hidden=true;
    fields.replaceChildren();
    stage.replaceChildren();
    columns.hidden = true;
    pageInfo.textContent = info.textContent = "";
  };
}
