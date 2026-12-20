"use strict";
const el = id => document.getElementById(id);
const form = el("setup"), next = el("next");
let mode, step = 0;

function show(n, title, hint, action) {
  step = n;
  el("progress").textContent = n ? "ধাপ " + n + " / 3" : "নিরাপদ সংযোগ";
  el("heading").textContent = title;
  el("hint").textContent = hint;
  el("error").textContent = "";
  el("claim").hidden = n !== 1;
  el("choose").hidden = n !== 2;
  next.disabled = !action;
  next.hidden = !action;
  next.textContent = action || "";
  el("heading").focus();
}

function begin() {
  form.reset();
  show(1, mode === "setup" ? "অ্যাডমিন সেটআপ" : "পাসওয়ার্ড পুনরুদ্ধার",
    "বিশ্বস্ত মাধ্যমে পাওয়া ৩২ অক্ষরের কোড লিখুন। পরের ধাপে নতুন পাসওয়ার্ড বেছে নেবেন। কোডটি ৫ মিনিটের জন্য কার্যকর।",
    "পরের ধাপে যান");
}

function stop() {
  form.reset();
  show(0, "আবার যাচাই করুন", "এই অনুরোধের ফল নিশ্চিত করা যাচ্ছে না। একই কোড আবার ব্যবহার করবেন না। সাইন ইন করে দেখুন অথবা নতুন কোড নিন।", "সাইন ইন পৃষ্ঠা খুলুন");
}

form.onsubmit = async event => {
  event.preventDefault();
  if (next.disabled) return;
  if (!step || step === 3) {
    next.disabled = true;
    try {
      const res = await fetch("/", {cache:"no-store", credentials:"omit", redirect:"error"});
      if (res.ok && (await res.text()).includes('id="login"')) return location.replace("/");
    } catch { /* The private listener may still be handing off to the admin service. */ }
    next.disabled = false;
    el("error").textContent = "সাইন ইন পৃষ্ঠা এখনো চালু হয়নি। একটু পরে আবার চেষ্টা করুন।";
    return;
  }
  if (step === 1) {
    if (!/^[a-f0-9]{32}$/.test(el("code").value)) {
      el("error").textContent = "৩২টি অক্ষর লিখুন। শুধু 0–9 এবং a–f ব্যবহার করুন।";
      return;
    }
    show(2, "নতুন পাসওয়ার্ড দিন",
      "১২ থেকে ২৫৬ বাইটের পাসওয়ার্ড লিখুন। " + (mode === "setup" ?
      "কোড যাচাই করে অ্যাডমিন অ্যাকাউন্ট তৈরি হবে।" :
      "কোড যাচাই করে আগের পাসওয়ার্ড বদলাবে। গ্রাহকের তথ্য অপরিবর্তিত থাকবে।"),
      mode === "setup" ? "অ্যাকাউন্ট তৈরি করুন" : "পাসওয়ার্ড বদলান");
    el("password").focus();
    return;
  }
  const body = new TextEncoder().encode(el("password").value);
  if (body.length < 12 || body.length > 256 || body.includes(0)) {
    el("error").textContent = "পাসওয়ার্ড ১২ থেকে ২৫৬ বাইটের হতে হবে।";
    return;
  }
  if (el("password").value !== el("confirm").value) {
    el("error").textContent = "পাসওয়ার্ড দুটি মেলেনি। আবার লিখুন।";
    return;
  }
  next.disabled = true;
  try {
    const headers = {"Content-Type":"application/octet-stream", "X-Kahaf-Code":el("code").value};
    form.reset();
    const res = await fetch("/api/" + mode, {method:"POST", body, headers,
      credentials:"omit", cache:"no-store", redirect:"error"});
    if (res.status === 403) {
      begin();
      el("error").textContent = "কোডটি সঠিক নয়। পাঁচবার ভুল হলে সেটআপ বন্ধ হবে।";
    } else if (res.status === 201) {
      show(3, mode === "setup" ? "অ্যাকাউন্ট তৈরি হয়েছে" : "পাসওয়ার্ড বদলেছে",
        "অ্যাডমিন সার্ভিস চালু হলে পরের ধাপে নতুন পাসওয়ার্ড দিয়ে সাইন ইন করুন।",
        "সাইন ইন পৃষ্ঠা খুলুন");
    } else if (res.status === 410) {
      show(0, "কোডটি আর কার্যকর নেই", "সময় বা চেষ্টার সীমা শেষ হয়েছে। নতুন কোড নিয়ে আবার শুরু করুন।", "সাইন ইন পৃষ্ঠা খুলুন");
    } else stop();
  } catch { stop(); }
  finally { body.fill(0); }
};
window.addEventListener("pagehide", () => form.reset());
fetch("/mode", {cache:"no-store", credentials:"omit", redirect:"error"})
  .then(r => r.text()).then(value => {
    if (value !== "setup" && value !== "recover") return stop();
    mode = value;
    begin();
  }).catch(stop);
