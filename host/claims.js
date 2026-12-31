// Packaged billing only. Customers who say on the portal that they have paid.
// Nothing happens by itself: a claim waits until the owner confirms or refuses.
const claims = document.createElement("section"), claimList = block("claim-list"), claimCount = chip("", "warn"), claimMore = node("p", "");
const claimMost = 25, claimWays = ["", "Cash", "bKash", "Nagad", "Bank", "Other"];
claims.className = "panel claims";
claims.hidden = true;
claims.setAttribute("aria-label", "Payments to check");
{
  const hint = node("p", "A request never turns the internet on. Only your confirmation does. A short payment is kept as credit and the internet stays off. Of a customer who pays next month it clears the oldest months. " +
    "If another amount arrived, use Pay of the customer instead.");
  hint.className = "hint";
  claims.append(block("panel-head", node("h2", "Payments to check"), claimCount), node("p", "Compare the amount, time and last 4 digits with the message on your phone."),
    claimList, claimMore, hint);
  overviewTilesBox.before(claims);
}

async function readClaims() {
  const rows = [];
  for (let after = 0n, more = 1; more && rows.length < claimMost;) {
    const {frame} = await post("claims", {frame:after.toString(16).padStart(16, "0")});
    if (typeof frame !== "string" || !/^[0-9a-f]{3202}$/.test(frame)) throw new Error("Invalid claims");
    const n = (at, size) => BigInt("0x" + frame.slice(2 * at, 2 * (at + size)));
    const words = (at, size) => new TextDecoder("utf-8", {fatal:true}).decode(Uint8Array.from(frame.slice(2 * at, 2 * (at + size)).match(/../g), h => parseInt(h, 16))).replace(/\0+$/, "");
    const count = Number(n(0, 1)), today = Number(n(2, 4));
    more = Number(n(1, 1));
    if (count > 5 || more && !count) throw new Error("Invalid claims");
    for (let i = 0, at = 6; i < count; i++, at += 319) {
      const owner = n(at, 8);
      if (owner <= after) throw new Error("Invalid claims");
      after = owner;
      rows.push({owner:String(owner), revision:String(n(at + 8, 8)), at:Number(n(at + 16, 8)), today:Number(n(at + 24, 4)) === today, amount:n(at + 28, 4), due:n(at + 32, 8),
        grace:(n(at + 40, 1) & 1n) === 1n, later:(n(at + 40, 1) & 2n) === 2n, repeated:(n(at + 40, 1) & 4n) === 4n, refusals:Number(n(at + 41, 1)), customer:words(at + 42, 128), name:words(at + 170, 120), last:words(at + 290, 4), way:claimWays[Number(n(at + 294, 1))] || "", method:claimWays[Number(n(at + 294, 1))] || "Other", tx:words(at + 295, 24)});
    }
    rows.more = more === 1;
  }
  return rows;
}

// The card of one customer again, if the list has it.
async function renewCard(owner, session) {
  const fresh = await post("customers", {after:String(BigInt(owner) - 1n)}).catch(() => null);
  if (session !== generation || fresh?.id !== owner) return;
  const index = records.findIndex(item => item.row.id === owner);
  if (index < 0) return;
  const old = records[index].el, made = card(fresh);
  records[index] = records.pop();
  old.replaceWith(made);
  filterCards();
}

function claimTime(row) {
  const at = new Date(row.at * 1000), time = at.toLocaleTimeString("en-US", {timeZone:"Asia/Dhaka", hour:"numeric", minute:"2-digit"});
  return row.today ? time : at.toLocaleDateString("en-GB", {timeZone:"Asia/Dhaka"}) + ", " + time;
}

function claimCard(row) {
  const short = row.amount < row.due, name = row.customer || "Unnamed customer", list = document.createElement("dl"), info = node("p", "");
  const text = row.amount > row.due || short ? "Received " + taka(row.amount) : "Received";
  const yes = overviewButton(short ? text : text + (row.grace ? ", renew" : ", turn on"), () => settle(true)), no = overviewButton("Not found", () => settle(false));
  const written = node("dd", taka(row.amount)), title = node("h3", ""), open = overviewButton(name, () => showCustomer(row.owner));
  const warning = node("p", "This transaction ID was used before. Check that the same money is not counted twice.");
  warning.className = "repeated";
  info.setAttribute("role", "status");
  yes.className = short ? "" : "primary";
  no.className = "remove";
  written.className = short ? "short" : "";
  open.className = "link";
  title.append(open);
  list.append(node("dt", "Said paid at"), node("dd", claimTime(row)), node("dt", row.today ? "Due today" : "Due that day"), node("dd", taka(row.due)),
    node("dt", "Amount written"), written, node("dt", "Name written"), node("dd", row.name), node("dt", "Sent from number"), node("dd", [row.way, "•••• " + row.last].filter(Boolean).join(" · ")));
  if (row.tx) list.append(node("dt", "Transaction ID"), node("dd", row.tx));
  if (row.refusals) list.append(node("dt", "Not found today"), node("dd", row.refusals + (row.refusals === 1 ? " time" : " times")));
  const el = block("claim", block("panel-head", block("", title, node("small", customerId(row.owner) + " · " + (row.grace ? "Grace" : "Expired"))),
    chip(short ? taka(row.due - row.amount) + " short" : "Waiting", short ? "bad" : "warn")), list, ...(row.repeated ? [warning] : []), info, block("actions", yes, no));
  el.setAttribute("role", "group");
  el.setAttribute("aria-label", "Payment of " + name);

  async function settle(received) {
    if (confirming || !csrf) return;
    discardPayment();
    const session = generation;
    confirming = true;
    for (const button of claims.querySelectorAll(".claim button")) button.disabled = true;
    info.textContent = "Saving…";
    let asked = false, saved = false, result = "";
    try {
      if (received) {
        const review = await post("review", {owner:row.owner, revision:row.revision, amount:String(row.amount), op:"pay", basis:"daily", method:row.method, reference:"Bangla QR " + row.last + (row.tx ? " " + row.tx : "")});
        // Exactly what the card says: enough for all that is due, or credit only.
        // Of several unpaid months a short payment can clear some.
        if (review.owner !== row.owner || review.amount !== String(row.amount) || review.op !== "1" || (short ? review.months !== "0" && !row.later : review.months === "0")) throw Object.assign(new Error("Changed"), {status:409, changed:true});
        asked = true;
        const receipt = await post("confirm", {owner:row.owner, approval:review.approval});
        saved = true;
        if (["owner", "revision", "day", "op", "amount", "months", "credit", "fee", "end", "base"].some(key => receipt[key] !== review[key])) throw new Error("Receipt mismatch");
        result = "Payment saved · " + name + " · " + taka(row.amount) + " · " + (short ? (receipt.months === "0" ? "" : receipt.months + (receipt.months === "1" ? " month" : " months") + " cleared · ") + "Credit " + taka(receipt.credit) : "Paid through " + recordDate(receipt.end)) + " · Receipt #" + receipt.revision;
      } else {
        const {frame} = await post("claim-refuse", {frame:[row.owner, row.revision, row.at].map(value => BigInt(value).toString(16).padStart(16, "0")).join("")});
        if (frame !== "01" && frame !== "02") throw new Error("Invalid reply");
        result = frame === "01" ? name + " now sees that the money was not found." : "This request was already settled.";
      }
    } catch (error) {
      if (session !== generation) return;
      if (asked && !(!saved && [400, 404, 409, 507].includes(error.status))) {
        confirming = false;
        leave(error.status === 403 && !saved ? "The payment was not saved." : "Outcome uncertain. Sign in again and check the ledger before retrying payment.");
        return;
      }
      result = "Not saved. " + (refused(error) && !error.changed ? error.message : "The account changed or the router did not answer. Look at the list again.");
    } finally { if (session === generation) confirming = false; }
    if (session !== generation) return;
    staleOverview();
    if (saved) {
      // Pages that are open behind this one show the new date.
      await renewCard(row.owner, session);
      if (session !== generation) return;
    }
    await loadClaims(session);
    if (session !== generation) return;
    message.textContent = result;
    overviewRefresh.click();
  }
  return el;
}

async function loadClaims(session) {
  let rows;
  try { rows = await readClaims(); } catch { rows = null; }
  if (session !== generation || confirming) return;
  if (!rows) {
    // Never look as if nothing waits.
    claimList.replaceChildren(node("p", "The requests could not be read. Press Refresh."));
    claimCount.hidden = claimMore.hidden = true;
    claims.hidden = false;
    return;
  }
  claimCount.hidden = false;
  claimCount.textContent = rows.length + (rows.more ? "+" : "") + " waiting";
  claimMore.hidden = !rows.more;
  claimMore.textContent = "More are shown once some of these are settled.";
  claimList.replaceChildren(...rows.map(claimCard));
  claims.hidden = !rows.length;
}

{
  const close = closeLive;
  closeLive = () => { close(); claims.hidden = true; claimList.replaceChildren(); };
}
