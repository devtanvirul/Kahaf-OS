// Only the separate payments lab loads this entry point. Never expose a
// writable route through a directory-only or read-only report listener.
if (typeof panelBody === "function") {
  const standardBody = panelBody;
  panelBody = function paymentBody(route, data) {
    if (route === "review")
      return [data.owner, data.revision, data.amount, data.op, data.basis].join(",");
    if (route === "confirm") return data.owner + "," + data.approval;
    return standardBody(route, data);
  };
}

let activePayment = null;
let confirming = false;
function discardPayment() {
  if (activePayment) activePayment();
  confirming = false;
}
card = function paymentCard(customer) {
  const article = directoryCard(customer);
  article.append(billingHistory(customer.id));
  return article;
};

function paymentActions(owner, entry) {
  const box = document.createElement("div");
  box.className = "quote";
  const op = document.createElement("select");
  op.setAttribute("aria-label", "লেনদেন");
  op.add(new Option("পেমেন্ট", "pay"));
  if (entry.op === "1" || entry.op === "2") {
    op.add(new Option("সংশোধন", "correct"));
    op.add(new Option("পেমেন্ট বাতিল", "undo"));
  }
  const money = document.createElement("input");
  money.setAttribute("aria-label", "টাকার পরিমাণ");
  money.inputMode = "numeric";
  money.placeholder = "পূর্ণ টাকায় লিখুন";
  money.maxLength = 19;
  const basis = document.createElement("select");
  basis.setAttribute("aria-label", "মেয়াদ গণনা");
  basis.add(new Option("স্বয়ংক্রিয়", "auto"));
  basis.add(new Option("আগের মেয়াদ থেকে", "paid"));
  const presets = document.createElement("div");
  presets.className = "month-options";
  for (const months of [1, 3, 6, 12]) {
    const quick = node("button", months + " মাস");
    quick.onclick = async () => {
      if (confirming) return;
      reset();
      const current = serial;
      money.value = "";
      review.disabled = true;
      try {
        const quote = await post("quote", {owner, value:String(months), unit:"months", basis:basis.value});
        if (serial !== current || !box.isConnected) return;
        if (quote.revision !== entry.revision) throw new Error("Changed revision");
        money.value = quote.amount;
        details.textContent = months + " মাস · ৳" + quote.amount;
      } catch {
        if (serial === current) details.textContent = "সর্বশেষ হিসাব আবার দেখুন।";
      } finally {
        if (serial === current) review.disabled = false;
      }
    };
    presets.append(quick);
  }
  const review = node("button", "হিসাব যাচাই করুন");
  const details = document.createElement("div");
  details.setAttribute("role", "status");
  let serial = 0, expiry;
  function reset() {
    clearTimeout(expiry);
    serial++;
    details.replaceChildren();
    review.disabled = false;
    presets.hidden = op.value !== "pay";
    money.hidden = basis.hidden = op.value === "undo";
    if (activePayment === reset) activePayment = null;
  }
  box.oninput = reset;
  review.onclick = async () => {
    if (confirming) return;
    discardPayment();
    reset();
    const amount = money.hidden ? "0" : money.value;
    if (!money.hidden && !/^[1-9][0-9]{0,18}$/.test(amount)) {
      details.textContent = "সঠিক পরিমাণ লিখুন।";
      return;
    }
    activePayment = reset;
    const current = serial;
    review.disabled = true;
    const request = {owner, revision:entry.revision, amount, op:op.value,
                     basis:basis.hidden ? "auto" : basis.value};
    try {
      const result = await post("review", request);
      if (current !== serial || !box.isConnected) return;
      if (result.owner !== owner || result.revision !== String(BigInt(entry.revision)+1n)
          || result.amount !== amount || result.op !== String(op.selectedIndex+1))
        throw new Error("Review mismatch");
      const date = result.end.replace(/(....)(..)(..)/, "$3/$2/$1");
      const action = op.selectedOptions[0].textContent;
      const value = op.value === "undo" ? entry.amount : result.amount;
      const customer = box.closest("article").querySelector("h2").textContent;
      details.append(node("strong", customer + " · #" + owner),
          node("p", action + " · ৳" + value + " · " + (op.value === "pay" ? "নতুন এন্ট্রি" :
              "আগের এন্ট্রি #" + entry.revision + " · ৳" + entry.amount)),
          node("p", "নতুন মেয়াদ " + date + " · জমা ৳" + result.credit));
      const confirm = node("button", "নিশ্চিত করুন");
      const cancel = node("button", "ফিরে যান");
      cancel.onclick = () => { reset(); review.focus(); };
      confirm.onclick = async () => {
        if (current !== serial || !box.isConnected || confirm.disabled || confirming) return;
        clearTimeout(expiry);
        confirming = true;
        for (const field of [confirm, cancel, op, money, basis]) field.disabled = true;
        const session = generation;
        try {
          const receipt = await post("confirm", {owner, approval:result.approval});
          if (["owner","revision","day","op","amount","months","credit","fee","end","base"]
              .some(key => receipt[key] !== result[key])) throw new Error("Receipt mismatch");
          if (session !== generation) return;
          const row = await post("customers", {after:String(BigInt(owner)-1n)});
          if (row?.id !== owner) throw new Error("Directory changed");
          const index = records.findIndex(item => item.row.id === owner);
          if (index < 0) throw new Error("Directory changed");
          const old = records[index].el;
          const fresh = card(row);
          records[index] = records.pop();
          old.replaceWith(fresh);
          filterCards();
          message.textContent = "হিসাব সংরক্ষিত · #" + owner + " · রসিদ #" + receipt.revision;
          if (!fresh.hidden) fresh.querySelector(".billing button").click();
        } catch {
          if (session === generation || !csrf)
            clearSession("ফলাফল নিশ্চিত নয়। আবার লগইন করে হিসাব দেখুন। যাচাই ছাড়া পেমেন্ট আবার দেবেন না।");
        } finally {
          if (session === generation) confirming = false;
          if (activePayment === reset) activePayment = null;
        }
      };
      details.append(confirm, cancel);
      // The service is authoritative. Remove a stale button even on an idle tab.
      expiry = setTimeout(() => {
        if (current === serial && box.isConnected && !confirm.disabled) {
          reset();
          details.textContent = "যাচাইয়ের সময় শেষ। আবার হিসাব যাচাই করুন।";
        }
      }, 60000);
      cancel.focus();
    } catch {
      if (current === serial) {
        reset();
        details.textContent = "হিসাব যাচাই করা যায়নি। সর্বশেষ তথ্য দেখুন।";
      }
    }
  };
  box.append(op, money, basis, presets, review, details);
  return box;
}
