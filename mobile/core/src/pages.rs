//! The few pages of the app itself, in the colours of the panel. They hold no
//! script and load nothing. Links and the form lead to https://app.invalid,
//! which does not exist: the app reads the address and stops there.

use crate::settings::{Settings, Theme};
use crate::trust;
use std::net::Ipv4Addr;

pub const BASE: &str = "https://app.invalid/";

const STYLE: &str = include_str!("style.css");
const LOGO: &str = r##"<span class="logo"><svg viewBox="0 0 38 38"><rect width="38" height="38" rx="10" fill="#0b2239"/><path fill="#ff9347" d="M18 7v17H8z"/><path fill="#fff" d="M21 11q8 4 9 13h-9z"/><path fill="none" stroke="#7fe0ea" stroke-width="3" stroke-linecap="round" d="M7 29q4-3 8 0t8 0 8 0"/></svg></span>"##;

pub fn escape(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    for c in text.chars() {
        match c {
            '&' => out.push_str("&amp;"),
            '<' => out.push_str("&lt;"),
            '>' => out.push_str("&gt;"),
            '"' => out.push_str("&quot;"),
            '\'' => out.push_str("&#39;"),
            c => out.push(c),
        }
    }
    out
}

fn page(body: &str) -> String {
    format!(
        "<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\
         <meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'; form-action {BASE}\">\
         <title>Kahaf OS</title><style>{STYLE}</style><main>{body}</main></html>"
    )
}

fn plain(ip: Option<Ipv4Addr>) -> String {
    ip.map(|ip| ip.to_string()).unwrap_or_default()
}

/// The addresses are typed by the owner. The app comes with none.
pub fn connect(settings: &Settings, problem: &str, home: Option<&str>, remote: Option<&str>) -> String {
    let home = home.map_or_else(|| plain(settings.home), str::to_owned);
    let remote = remote.map_or_else(|| plain(settings.remote), str::to_owned);
    let problem = if problem.is_empty() { String::new() } else { format!("<p class=\"bad\">{}</p>", escape(problem)) };
    let back = if settings.home.is_some() || settings.remote.is_some() { "<a class=\"plain\" href=\"open\">Cancel</a>" } else { "" };
    page(&format!(
        "<div class=\"brand\">{LOGO}<b>Kahaf OS</b></div><h1>Connect your router</h1>\
         <p>Do this once, at home on your own Wi-Fi. The addresses are the ones that you open in the browser now.</p>{problem}\
         <form action=\"save\"><label for=\"h\">Address at home</label>\
         <input id=\"h\" name=\"home\" inputmode=\"url\" autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" maxlength=\"60\" placeholder=\"192.168.x.x\" value=\"{}\">\
         <label for=\"r\">Address from outside, with ZeroTier (optional)</label>\
         <input id=\"r\" name=\"remote\" inputmode=\"url\" autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" maxlength=\"60\" placeholder=\"10.x.x.x\" value=\"{}\">\
         <button>Continue</button></form>{back}",
        escape(&home),
        escape(&remote)
    ))
}

pub fn waiting() -> String {
    page(&format!("<div class=\"center\">{LOGO}<h1>Looking for your router</h1><p>At home and through ZeroTier.</p></div>"))
}

/// The owner compares the code. This is the moment on which everything rests.
pub fn compare(settings: &Settings, ip: Ipv4Addr, authority: bool, hash: &[u8; 32], changed: bool) -> String {
    let line = if authority { "7, \"Stop the warnings\"" } else if settings.remote == Some(ip) { "5, \"Panel from outside\"" } else { "2, \"Certificate\"" };
    let code = trust::code(hash).as_bytes().chunks(24).map(|part| String::from_utf8_lossy(part).trim_end_matches(':').to_owned()).collect::<Vec<_>>().join("<br>");
    let changed = if changed {
        "<p class=\"bad\">The certificate at this address is not the one you confirmed before. That is normal after \"Renew certificate\" or \"New file\" in LuCI. In somebody else's Wi-Fi it is another router: then press \"It is different\".</p>"
    } else {
        ""
    };
    page(&format!(
        "<h1>Is this your router?</h1><p>{ip} answers for the first time in this app, or with something new. Compare the code before you type a password.</p>{changed}\
         <section><h2>Code of this router</h2><code>{code}</code></section>\
         <ol><li>Open LuCI on a computer or in the browser of this phone, at home.</li><li>Go to Services, Kahaf OS, line {line}.</li><li>Compare all eight pairs of each row with \"SHA-256 fingerprint\".</li></ol>\
         <a class=\"button\" href=\"same\">The code is the same</a><a class=\"plain bad\" href=\"different\">It is different</a>"
    ))
}

pub fn trouble(settings: &Settings, home: &str, remote: &str) -> String {
    let line = |name: &str, ip: Option<Ipv4Addr>, state: &str| {
        let Some(ip) = ip else { return String::new() };
        let text = match state {
            "silent" => "No answer.",
            "stranger" => "Another device answers there, not your router.",
            _ => "Your router answers in a way that the app does not understand.",
        };
        format!("<div class=\"row\"><div><b>{name}</b><small>{ip}</small><small>{text}</small></div></div>")
    };
    page(&format!(
        "<h1>Router not found</h1><section>{}{}</section><h2>What to check</h2>\
         <ul><li>At home: the phone is on your own Wi-Fi, not on the one of the customers.</li><li>Away: ZeroTier is switched on in this phone and the router has internet.</li><li>After a restart the router needs about two minutes.</li></ul>\
         <a class=\"button\" href=\"open\">Try again</a><a class=\"plain\" href=\"zerotier\">Open ZeroTier</a><a class=\"plain\" href=\"settings\">App settings</a>",
        line("At home", settings.home, home),
        line("From outside", settings.remote, remote)
    ))
}

pub struct Phone<'a> {
    pub version: &'a str,
    /// A fingerprint, face or PIN is set up on the phone.
    pub secure: bool,
    /// Android lets the app show notifications.
    pub allowed: bool,
    pub refused: bool,
}

pub fn settings(s: &Settings, phone: &Phone) -> String {
    let switch = |name: &str, title: &str, text: &str, on: bool| {
        format!("<a class=\"row\" href=\"switch?{name}={}\" role=\"switch\" aria-checked=\"{on}\"><div><b>{title}</b><small>{text}</small></div><u></u></a>", u8::from(!on))
    };
    let shown = |ip: Option<Ipv4Addr>| ip.map_or_else(|| "Not set".to_owned(), |ip| ip.to_string());
    let proof = if s.authority.is_some() { "Your own authority, confirmed by you" } else if s.leaves.is_empty() { "Not confirmed yet" } else { "Confirmed by you" };
    let lock = if phone.secure {
        switch("lock", "Fingerprint lock", "Fingerprint, face or PIN of the phone, after 1 minute away", s.lock)
    } else {
        "<div class=\"row\"><div><b>Fingerprint lock</b><small>Set up a screen lock in the settings of the phone first</small></div></div>".to_owned()
    };
    let state = if !phone.allowed {
        "<p class=\"bad\">Android does not let this app show notifications. <a href=\"allow\">Allow them</a></p>"
    } else if s.key.is_none() {
        "<p class=\"note\">Notifications start after the next sign-in in this app. The router needs Kahaf OS 0.58.0 or later.</p>"
    } else if phone.refused {
        "<p class=\"bad\">The router no longer accepts the key of this app. Sign in to the panel here once more.</p>"
    } else {
        "<p class=\"note\">Android looks about every 15 minutes, less often while the phone sleeps, and only at home or with ZeroTier on. No names of customers are shown.</p>"
    };
    let themes: String = Theme::ALL
        .iter()
        .map(|(theme, name, title)| format!("<a href=\"theme?{name}\" role=\"radio\" aria-checked=\"{}\">{title}</a>", *theme == s.theme))
        .collect();
    let outside = if s.remote.is_some_and(|ip| !s.confirmed(ip)) { ". Not confirmed: open the app once at home with ZeroTier on" } else { "" };
    page(&format!(
        "<h1>App settings</h1><h2>Router</h2><section>\
         <a class=\"row\" href=\"connect\"><div><b>At home</b><small>{}</small></div><i>Change</i></a>\
         <a class=\"row\" href=\"connect\"><div><b>From outside</b><small>{}{outside}</small></div><i>Change</i></a>\
         <div class=\"row\"><div><b>Router certificate</b><small>{proof}. Checked at every connection</small></div></div></section>\
         <h2>Appearance</h2><section><div class=\"theme\" role=\"radiogroup\" aria-label=\"Theme\">{themes}</div></section>\
         <h2>Security</h2><section>{lock}<a class=\"row\" href=\"forget\"><div><b>Sign out and forget</b><small>Deletes the sign-in, addresses and keys from this phone</small></div></a></section>\
         <h2>Notifications</h2><section>{}{}{}</section>{state}\
         <h2>App</h2><section><a class=\"row\" href=\"update\"><div><b>Version {}</b><small>See new versions on GitHub</small></div></a></section>\
         <a class=\"button\" href=\"open\">Back to the panel</a>",
        shown(s.home),
        shown(s.remote),
        switch("customers", "Expired and grace customers", "Once a day, from 8 in the morning", s.customers),
        switch("devices", "New unregistered device", "On the customer network", s.devices),
        switch("router", "Router or internet line down", "When it does not answer twice", s.router),
        escape(phone.version)
    ))
}

/// Why the page of a customer router did not open.
pub fn router_trouble(ip: Ipv4Addr) -> String {
    page(&format!(
        "<h1>The router page did not open</h1><p>{ip} did not answer. Check these, then try again.</p><section>\
         <div class=\"row\"><div><b>ZeroTier is on</b><small>Needed when you are away from home</small></div></div>\
         <div class=\"row\"><div><b>Customer routers from outside</b><small>Must be on in Network, for the same case</small></div></div>\
         <div class=\"row\"><div><b>Remote Management</b><small>Must be on in a router with DHCP. Not needed for an access point</small></div></div>\
         <div class=\"row\"><div><b>It has power</b><small>Devices shows when it was last seen. Phones have no such page</small></div></div></section>\
         <a class=\"button\" href=\"again\">Try again</a><a class=\"plain\" href=\"back\">Back to the panel</a>"
    ))
}
