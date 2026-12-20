# Kahaf OS V7.3

এটি অফলাইন রাউটার এমুলেটর। ব্যবহারের জন্য শুধু `Kahaf-OS-v7.3.html` ব্রাউজারে খুলুন। ডেমোতে নমুনা তথ্য ব্যবহার করুন। এই HTML কোনো রাউটার ফ্ল্যাশ করে না, নেটওয়ার্কে পরিবর্তন আনে না বা পেমেন্ট পাঠায় না।

## কীভাবে ব্যবহার করবেন

- প্রথম স্ক্রিন থেকে **Try demo** চাপলে সঙ্গে সঙ্গে ড্যাশবোর্ড খুলবে। চাইলে আগে ৬ বা ৬০ জনের নমুনা নেটওয়ার্ক বেছে নিন। নিজে কনফিগার করতে **Start setup** চাপুন।
- উপরের সূর্য, চাঁদ ও মনিটর আইকন থেকে Light, Dark ও System বাছুন। System ডিভাইসের থিম অনুসরণ করে। একই নিয়ন্ত্রণ **System → Appearance** অংশেও আছে।
- ড্যাশবোর্ডে আজকের মোট GB চাপলে রাউটারের দৈনিক রিপোর্ট খুলবে। Customers-এ প্রত্যেকের Data usage থেকে তার দিন, সপ্তাহ, মাস ও বছরের হিসাব দেখা যাবে।
- থিম বদলালে খোলা ফর্ম নতুন করে তৈরি হয় না। ব্রাউজারে স্টোরেজ অনুমোদিত থাকলে একই ফাইল আবার খুললে পছন্দ মনে থাকে। ফাইলের নাম, পাথ বা ব্রাউজার বদলালে একই স্টোরেজ নাও পাওয়া যেতে পারে।
- V7 নিজস্ব স্টোরেজ ব্যবহার করে। একই স্টোরেজে আগের সংস্করণের উপযুক্ত ডেমো ডেটা পাওয়া গেলে প্রথমবার তার একটি কপি নেয়। V6-এর সেভ বা ব্যাকআপে লেখে না। আলাদা ফাইলের মধ্যে স্বয়ংক্রিয় স্থানান্তর নিশ্চিত নয়। Wi-Fi পরীক্ষার নমুনা পাসওয়ার্ড শুধু খোলা ট্যাবে থাকে।

## V7.3 কার্ড ভিউ

- **Devices** থেকে Online, History বা Unassigned খুলুন। নাম, কাস্টমার, আইডি, SSID বা MAC দিয়ে খুঁজতে পারেন। প্রতিটি কার্ডে ইন্টারনেটের অনুমতি, সংযোগের সময়, আজকের ব্যবহার, AP, ব্যান্ড বা পোর্ট ও MAC দেখা যায়। **Online now** মানে রাউটারে সংযুক্ত। **Allowed** মানে ইন্টারনেট ব্যবহারের অনুমতি আছে।
- **Devices → Data usage** শুধু সেই ডিভাইসের হিসাব দেখায়। **Customers → Data usage** একই গ্রাহকের সব ডিভাইসের মোট হিসাব দেখায়। রিপোর্টে দিন, সপ্তাহ, মাস ও বছর বেছে আগের সময়ের হিসাবও দেখা যায়।
- **Billing → Collect bill**-এ মাসিক প্ল্যানের গ্রাহকদের কার্ড আছে। **Due now** বাছলে Grace ও Expired একসঙ্গে দেখা যাবে। নাম, ফোন, আইডি বা MAC দিয়ে খুঁজুন। মাসিক বিল, ক্রেডিট আর মেয়াদ দেখে **Pay / advance** চাপুন। ফ্রি প্ল্যান Customers-এ আছে।
- **Billing → Payment history** খুললে আগের পেমেন্টের কার্ড আসে। নাম, আইডি, মাধ্যম বা রেফারেন্স দিয়ে খোঁজা যায়। সর্বশেষ অপরিবর্তিত পেমেন্টের জন্য **Undo** আগের মেয়াদ ও ক্রেডিট ফেরায়। **Correct** প্রথমে পেমেন্ট ফেরত নেয়, তারপর নতুন টাকা রেকর্ডের ফর্ম খোলে। ফর্ম বন্ধ করলে পুরোনো পেমেন্টটি ফেরত নেওয়া অবস্থাতেই থাকবে।
- একাধিক রেকর্ড বাছতে **Select** চাপুন। **Collect bill** থেকে ডিলিট করলে গ্রাহক এবং সংশ্লিষ্ট ডিভাইস ও পেমেন্ট মুছে যাবে। **Payment history** থেকে ডিলিট করলে শুধু রেকর্ড মুছবে, ক্রেডিট বা মেয়াদ বদলাবে না। নিশ্চিত করার আগে রেকর্ডগুলো মিলিয়ে নিন।
- বড় তালিকায় প্রথমে ১২টি কার্ড আসে, তারপর স্ক্রলের সঙ্গে আরও ১২টি করে আসে। **Select** চাপলে ফিল্টারে মেলা সব রেকর্ড একসঙ্গে পাওয়া যায়। স্বয়ংক্রিয় লোড সমর্থন না করলে সবগুলো একসঙ্গেই দেখাবে।

## V7.2 থেকে রাখা ফিচার

- **Devices** ও **Overview → Needs attention** অংশে Customers-এর মতো কার্ড আছে। বড় তালিকা স্ক্রল করলে ১২টি করে কার্ড যোগ হয়। ব্রাউজারে এই সুবিধা না থাকলে পুরো তালিকা একবারে দেখায়। **Select** চাপলে ফিল্টারে মেলা সব রেকর্ড নির্বাচন করা যায়।
- **Network → Wi-Fi networks** থেকে প্রতিটি ব্যান্ডের Security বেছে নিন। **None · Open** রাখলে পাসওয়ার্ড ও দেখার আইকন লুকানো থাকে। WPA2 বা WPA3 বাছলে পাসওয়ার্ড দেওয়া যায়। Open-এ ফেরালে আগের ইনপুট মুছে যায়।
- **Portal preview → Edit text & phone** অথবা **System → Portal messages** থেকে **Support phone** সেট করে Save messages চাপুন। বাংলা বা ইংরেজি অঙ্ক ব্যবহার করা যায়। নম্বর খালি রাখলে কলের বাটন লুকানো থাকবে। ট্যাপ করলে ডিভাইসের সমর্থন অনুযায়ী ডায়ালার খুলতে পারে।
- **Customers → Edit → Phone** থেকে গ্রাহকের নম্বর সেট করুন। পোর্টালে গ্রাহকের নম্বর দেখাতে **Customer phone on portal** থেকে Show বাছুন। ডিফল্টে এটি Hide থাকে। সেটিংটি সব গ্রাহকের প্রিভিউতে প্রযোজ্য। পোর্টালের কল বাটন সবসময় সাপোর্ট নম্বর ব্যবহার করে।
- সেটিংস ব্রাউজারে থাকে। এই ডেমোতে আলাদা রাউটার সার্ভার নেই। নতুন নামে ফাইল খুললে আগের ফাইলের স্টোরেজ নাও পাওয়া যেতে পারে।

Developed by Tanvirul Islam · [devtanvirul.com](https://devtanvirul.com/)

## Last online

**Customers**, **Devices → History** এবং **Device details** থেকে শেষ সংযোগের সময় দেখা যাবে। সময়ের জন্য ডেমোতে বাছাই করা তারিখ এবং ঢাকা সময়ের ঘড়ি ব্যবহার হয়। একাধিক বর্তমান MAC থাকলে একটি সংযুক্ত থাকলেই কাস্টমার অনলাইন। সবগুলো অফলাইন হলে সর্বশেষ বিচ্ছিন্ন হওয়ার সময় দেখায়। পুরোনো রেকর্ডে সময় না থাকলে Time unknown দেখায়।

The local link state is independent of WAN, payment and access policy. `js/02-presence.js` stores one last disconnect date and time per MAC and the current connection start when known. Changes to LAN or Wi-Fi availability and manual device transitions use the same tracking logic. Offline metadata edits preserve the last known connection. Changes to a real router cannot be observed by this offline demo.

## Build and test

The development build needs Node.js 18 or later and no third-party packages. Run the following from this folder.

```sh
node build.cjs
node test.cjs
node test-ui.cjs
```

Open the generated `browser-tests.html` in a current browser. This temporary copy runs with in-memory storage and scripted confirmations. It exercises setup, independent Wi-Fi bands, all 11 main screens, dark and light modes, payment and reversal, MAC replacement, usage, portal notices, OpenWrt simulation, deletion and snapshot recovery. Resize the viewport and reload to repeat. A second browser or physical device is useful for testing OS theme changes. The automated checks cover the simulation only.

The Node tests include simulated access, multi-MAC usage, the collection and receipt grids, filtered actions, batch selection, lazy loading and payment changes. They do not test browser layout. The default build favors readable JavaScript. For compact JavaScript like the distributed HTML, install an optional local copy of `@babel/core` version 7, run `node build.cjs --release` and repeat both tests. This step is optional. The emulator itself has no external dependencies. The single `Kahaf-OS-v7.3.html` file is sufficient to run the demo.

For a manual scrolling check, load 60 demo customers and open Devices → History. With a fresh demo and the default network, scrolling to the end should load all 67 records, including the personal and unassigned devices. Check rapid scrolling, selecting a single filtered record and clearing the filter.

## Editing guide

- `js/07-cards.js` handles search controls, selection and incremental card rendering. `js/08-customers.js` provides the shared customer card for the overview and full list. Edit device-specific details in `js/10-devices.js`. Both billing grids and the original payment logic live in `js/11-billing.js`.
- Portal fields, phone formatting and the preview are in `js/12-portal.js`. Keep the support number distinct from the optional customer number. Keep user content escaped.
- `compact.cjs` shortens local JS bindings for the release only. `palette.cjs` aliases CSS tokens except for dynamic meter colors. `selectors.cjs` shortens an explicit list of private CSS class tokens in the release and test selectors. Keep that list exclusive to CSS classes. After changing scripts or styles, also test a compact build.


- Edit source files, then rebuild. The shell in `shell.html` supplies the document, CSP, modal containers and two insertion points.
- CSS and JS files are combined in filename order. They share a classic script scope to support the existing inline form and button handlers. Keep names unique. Use `e()` for user-supplied strings in HTML.
- `css/00-theme.css` holds both palettes. Use the shared color tokens for surfaces, labels, charts and status colors. Reserve fixed colors for the router drawing and its dark background. Layout, responsive rules and theme controls are in the other three CSS files.
- `js/01-appearance.js` owns theme selection, OS changes and local preference storage. Keep it independent of router state. Calling `render()` on a theme click would discard form drafts.
- `js/02-model.js` owns the saved state and access policy. Supply defaults and a compatibility step for new fields. The V6 key is read only on the first launch when available. Keep the UI preference separate from router backups.
- `js/03-accounting.js` handles date ranges and simulated traffic. Its prefix sums depend on the 113-day pattern. Compare against the reference in `test.cjs` when the model changes.
- Files 04–06 cover network setup, traffic and overview. Files 07–12 cover data cleanup, customers, MACs, devices, payments and customer notices. Files 13–16 cover system controls, firmware simulation, router tests and the two console layouts.
- `js/17-navigation.js` lists screens, icons, descriptions and optional post-render hooks. Existing numeric page IDs are used by shortcuts. Append new pages and register their navigation links. Add a browser check for each new workflow.

After any change, check keyboard focus, Bengali text, open forms, device widths from 320 px up, and data persistence after a refresh. Test firmware, connectivity and captive portal behavior on hardware separately before deploying any real router code.
