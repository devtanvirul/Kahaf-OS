// Packaged billing only. Part of the System page: connects the owner's own
// Telegram bot, see bot/. The token goes to the router once and is never sent
// back. What the bot does is asked from the router, never guessed.
const botBlock = document.createElement("div"), botState = node("p", ""), botCode = node("output", ""), botLeft = node("p", "");
const botForm = document.createElement("form"), botToken = document.createElement("input"), botConnect = node("button", "Connect");
const botNew = overviewButton("New code", () => changeBot("bot-code", "")), botDrop = overviewButton("Disconnect bot", () => reviewBot(false));
const botOther = overviewButton("Link another account", () => reviewBot(true)), botStatus = node("p", "");
let botBusy = false, botWait = 0;
const botModes = ["The bot is starting. This can take a minute.", "The bot is starting.", "Connecting to Telegram…", "",
  "Telegram does not accept this token. Copy it again from @BotFather and paste it here.",
  "The router does not reach Telegram now. It tries again by itself.",
  "Another program uses this bot too, so messages can get lost. Make a new bot for this router only.",
  "The panel password or the time on the router changed, so the bot is signed out. Paste the token again."];

{
  const label = node("label", "Bot token");
  Object.assign(botToken, {type:"password", autocomplete:"off", spellcheck:false, maxLength:90, placeholder:"123456789:AA…"});
  label.append(botToken);
  botForm.append(label, botConnect);
  botBlock.id = "telegram";
  botBlock.hidden = true;
  botCode.setAttribute("aria-label", "Code");
  botStatus.setAttribute("role", "status");
  botDrop.className = "remove";
  botConnect.className = "primary";
  botBlock.append(node("h2", "Telegram bot"),
    node("p", "Manage customers and payments from Telegram on your phone, also while you are away. It cannot change the network, the Wi-Fi or this page."),
    botState, botCode, botLeft, botForm, block("actions", botNew, botOther, botDrop), botStatus);
  system.append(botBlock);
}

function readBot({frame}) {
  if (typeof frame !== "string" || !/^0[01]0[01]0[0-7][0-9a-f]{212}$/.test(frame)) throw new Error("Invalid bot");
  const bytes = Uint8Array.from(frame.match(/../g), v => parseInt(v, 16));
  const words = (at, size) => new TextDecoder("utf-8", {fatal:true}).decode(bytes.subarray(at, at + size)).replace(/\0+$/, "");
  return {token:bytes[0] === 1, account:bytes[1] === 1, mode:bytes[2], code:words(3, 6), left:bytes[9] * 256 + bytes[10], bot:words(11, 33), name:words(44, 65)};
}

function renderBot(row) {
  const called = row.bot ? "@" + row.bot : "the bot", again = row.token && (row.mode === 4 || row.mode === 7);
  botBlock.hidden = false;
  botState.textContent = !row.token ? "In Telegram write /newbot to @BotFather, choose a name, and paste the token that it gives you. The token stays on this router." :
    botModes[row.mode] || (row.account ? "Connected. " + called.replace("the", "The") + " answers only " + row.name + "." :
      row.code ? "Open " + called + " in Telegram and send it this code:" : "The code is no longer valid. Make a new one to link your Telegram.");
  botCode.hidden = botLeft.hidden = !row.code || row.mode !== 3;
  botCode.textContent = row.code.replace(/(...)(...)/, "$1 $2");
  botLeft.textContent = "Valid for " + Math.max(1, Math.ceil(row.left / 60)) + (row.left > 60 ? " minutes" : " minute") + ". From then on the bot answers only the account that sent it.";
  botForm.hidden = row.token && !again;
  botNew.hidden = !row.token || row.account || row.mode !== 3;
  botOther.hidden = !row.account || again;
  botDrop.hidden = !row.token;
  clearTimeout(botWait);
  // Only while something is about to change.
  if (row.token && !again && (row.code || row.mode !== 3)) botWait = setTimeout(() => { if (!system.hidden && csrf) loadBot(); }, 3000);
}

async function loadBot(message) {
  if (botBusy || !csrf) return;
  const session = generation;
  botBusy = true;
  try {
    const row = readBot(await post("bot", {frame:"01"}));
    if (session !== generation) return;
    renderBot(row);
    if (message !== undefined) botStatus.textContent = message;
  } catch {
    if (session !== generation) return;
    botStatus.textContent = "Could not read the state of the bot. Press Refresh.";
  } finally { if (session === generation) botBusy = false; }
}

async function changeBot(route, frame, done = "") {
  if (botBusy || !csrf) return;
  const session = generation;
  let message = done;
  botBusy = true;
  clearTimeout(botWait);
  for (const button of botBlock.querySelectorAll("button")) button.disabled = true;
  botStatus.textContent = "Saving…";
  try {
    const reply = await post(route, {frame:frame || "01"});
    if (reply.frame !== "01") throw new Error("Invalid reply");
    if (route !== "bot-code") botToken.value = "";
  } catch (error) {
    message = refused(error) ? error.message : error.status === 400 ? "Not saved. Check the token." : "The answer was lost. The state above was read again.";
  }
  if (session !== generation) return;
  for (const button of botBlock.querySelectorAll("button")) button.disabled = false;
  botBusy = false;
  await loadBot(message);
}

botForm.onsubmit = event => {
  event.preventDefault();
  const token = botToken.value.trim();
  if (!/^\d{5,16}:[\w-]{30,}$/.test(token) || token.length > 79) {
    botStatus.textContent = "This is no bot token. It looks like 123456789:AA… and has no spaces.";
    return;
  }
  changeBot("bot-save", [...token].map(sign => sign.charCodeAt(0).toString(16)).join("").padEnd(160, "0"));
};

function reviewBot(other) {
  if (botBusy || !csrf || document.querySelector("dialog")) return;
  const box = document.createElement("dialog"), title = other ? "Link another account" : "Disconnect bot";
  box.className = "customer-editor";
  box.id = "botReview";
  box.setAttribute("aria-label", title);
  box.append(node("h2", title), node("p", other ? "The account that is linked now gets no more answers. Then send the new code from the other one." :
    "The bot stops at once, and the router forgets the token and the account. Customers and payments stay as they are."),
    overviewButton(other ? "Continue" : "Disconnect", () => { box.close(); changeBot(other ? "bot-code" : "bot-drop", "", other ? "" : "The bot is disconnected."); }),
    " ", overviewButton("Cancel", () => box.close()));
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
}

{
  const load = loadSystem, close = closeSystem;
  loadSystem = async () => { loadBot(""); await load(); };
  closeSystem = () => {
    close();
    clearTimeout(botWait);
    botBusy = false;
    botBlock.hidden = true;
    botToken.value = botState.textContent = botCode.textContent = botStatus.textContent = "";
    byId("botReview")?.close();
  };
}
