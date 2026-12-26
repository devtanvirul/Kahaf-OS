// Packaged billing only. The card of one customer in the approved layout: the
// speed now, what was used today, the plan, the devices and the daily actions.
// Totals and presence are read once for all cards when the page opens.
let cardsUsed = null, cardsUsedAt = 0, cardsBusy = false;
const cardPaints = new WeakMap();

{
  const arranged = card;
  card = function customerCard(...given) {
    const article = arranged(...given), {row} = records.find(item => item.el === article);
    const press = text => [...article.querySelectorAll(".manage button")].find(el => el.textContent === text)?.click();
    const devices = [...article.children].find(el => el.tagName === "BUTTON" && el.textContent.startsWith("Devices ·"));
    const plan = article.querySelector(".plan"), usage = article.querySelector(".usage-area"), list = devices?.nextElementSibling;
    const top = article.querySelector(".card-top"), amount = node("strong", ""), state = node("span", "");

    const parts = plan.textContent.split(" · ");
    if (parts.length === 2) {
      const gap = node("span", " · ");
      gap.className = "gap";
      plan.replaceChildren(node("span", parts[0]), gap, node("span", parts[1]));
    }
    if (usage) {
      const today = block("today", node("small", "Today’s total"), amount);
      usage.prepend(today);
      top.after(usage);
    }
    usage?.after(plan);
    if (Number(row.devices)) top.after(liveStrip("owner", row.id, row.name || customerId(row.id)));
    state.className = "live-state presence";
    if (devices) {
      plan.after(state, devices);
      if (list && !list.className) devices.after(list);
    }

    const edit = iconButton("edit", "Edit", () => press("Edit profile")), portal = iconButton("phone", "Portal", () => press("Portal preview"));
    const actions = [edit, portal, article.querySelector(":scope>.pay")].filter(Boolean), daily = block("daily", ...actions);
    const history = article.querySelector(".billing"), open = article.querySelector(".manage-open");
    if (open) {
      article.append(daily, history, open, article.querySelector(".manage"));
      if (actions.length === 2) daily.classList.add("two");
    }

    cardPaints.set(article, () => {
      const used = cardsUsed?.get(row.id), online = liveOnline(row.id);
      amount.textContent = !cardsUsed ? "—" : usageGB(used || 0n);
      state.textContent = !Number(row.devices) ? "No device" : !presence ? "Not checked" : online ? online + " online now" : "Offline";
      state.classList.toggle("on", online > 0);
    });
    cardPaints.get(article)();
    return article;
  };
}

function paintCards() {
  for (const {el} of records) cardPaints.get(el)?.();
}

// Today's bytes of every customer. Null when a part of it cannot be read, so
// that a missing number never looks like zero.
async function readCardsUsed() {
  const used = new Map();
  for (let skip = 0; skip < 1024; skip += 8) {
    const {rows, more} = await readShareRows(0, 0, skip);
    for (const {owner, up, down} of rows) used.set(owner, up + down);
    if (!more) return used;
  }
  throw new Error("Too many totals");
}

async function readCards(now) {
  if (cardsBusy || !csrf || directory.hidden) return;
  if (!now && cardsUsed && performance.now() - cardsUsedAt < 60000) return paintCards();
  const session = generation;
  cardsBusy = true;
  try {
    const used = await readCardsUsed().catch(() => null);
    await readPresence().catch(() => null);
    if (session !== generation) return;
    cardsUsed = used;
    cardsUsedAt = performance.now();
    paintCards();
  } finally { cardsBusy = false; }
}

{
  const show = showView, close = closeLive;
  showView = function showCards(section) {
    show(section);
    if (section === directory) readCards();
  };
  closeLive = function closeCards() {
    close();
    cardsUsed = null;
    cardsUsedAt = 0;
  };
}
