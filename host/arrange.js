// Packaged panels only, last in the bundle. Puts the parts that the earlier
// files made into the pages of the present layout. It adds no requests.
const stateColors = {Active:"good", Grace:"warn", Expired:"bad", Free:"blue"};
const directory = byId("directory");
{
  const billing = typeof addCustomer !== "undefined";
  const head = pageHead(directory, "Customers", node("p", billing ? "Accounts, plans and devices. Dates follow Dhaka time." :
    "Read only. Dates follow Dhaka time."));
  directory.querySelector("small").remove();
  directory.querySelector("h1").remove();
  directory.prepend(head);
  byId("matches").after(byId("resetFilters"));
  if (billing) {
    const dress = (button, look) => button.prepend(icon(look));
    dress(addCustomer, "plus");
    addCustomer.classList.add("primary");
    head.lastChild.append(addCustomer);
    byId("results").append(customerTools);
    byId("filters").before(block("notices", byId("scope"), byId("traffic")));

    const billingPage = document.createElement("section");
    billingPage.id = "billing";
    billingPage.hidden = true;
    dress(portalButton, "phone");
    dress(backupButton, "db");
    showReceipts.remove();
    const collect = iconButton("plus", "Collect bill", () => pickCustomer("Collect bill", {due:true, chosen:payCustomer}));
    collect.classList.add("primary");
    billingPage.append(pageHead(billingPage, "Billing", node("p", "Payments of all customers. Dates follow Dhaka time."),
      portalButton, backupButton, collect), receipts);
    directory.after(billingPage);
    addView("Billing", billingPage, () => {
      if (!receipts.hasChildNodes()) showReceipts.onclick();
    }, "wallet", "Workspace", true);
    // Not a page of its own. It opens the same dialog as the button on Billing.
    navGroups.get("Workspace").append(iconButton("db", "Backups", () => { openMenu(false); backupButton.click(); }));
  }
}

// One customer. Daily actions stay in sight, the rest opens under Manage.
const plainCard = card;
card = function arrangedCard(...given) {
  const article = plainCard(...given), {row} = records.find(item => item.el === article);
  const title = article.querySelector("h2"), small = article.querySelector("small"), choose = article.querySelector(".choose");
  const phone = title.nextElementSibling.nextElementSibling?.tagName === "P" ? title.nextElementSibling : null;
  const plan = (phone || title).nextElementSibling;
  small.textContent = customerId(row.id) + (phone ? " · " + phone.textContent : "");
  phone?.remove();
  plan.className = "plan";
  article.classList.add("customer", "folio");
  article.prepend(cardTop([...(row.name.trim() || "?")][0].toUpperCase(), stateColors[row.state] || "plain", title,
    chip(row.state, stateColors[row.state] || "plain"), small));
  if (choose) article.prepend(choose);

  const manage = block("manage"), buttons = new Map([...article.querySelectorAll(":scope > button")].map(el => [el.textContent, el]));
  for (const [text, look] of [["Edit profile","edit"], ["Plan and access","gear"], ["Speed limits","pulse"],
      ["Add device","plus"], ["Portal preview","phone"], ["Delete customer","trash"]]) {
    const button = buttons.get(text);
    if (!button) continue;
    button.prepend(icon(look));
    if (text === "Delete customer") button.classList.add("remove");
    manage.append(button);
  }
  const pay = buttons.get("Pay");
  if (pay) {
    pay.prepend(icon("wallet"));
    pay.classList.add("primary");
  }
  for (const [text, look] of [["Billing history","wallet"], ["Data usage","chart"]])
    [...article.querySelectorAll("button")].find(el => el.textContent === text)?.prepend(icon(look));
  for (const button of buttons.values())
    if (button.textContent.startsWith("Devices ·")) button.prepend(icon("devices"));
  if (manage.childElementCount) {
    const open = iconButton("gear", "Manage", () => {
      manage.hidden = !manage.hidden;
      open.setAttribute("aria-expanded", String(!manage.hidden));
    });
    open.className = "manage-open";
    open.setAttribute("aria-expanded", "false");
    manage.hidden = true;
    article.append(open, manage);
  }
  return article;
};
