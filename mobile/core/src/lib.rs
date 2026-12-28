//! Everything in the app that decides something. The Java side shows windows
//! and passes on what Android tells it, see mobile/README.md.
//!
//! One entry: a question and its parts, separated by zero bytes, in UTF-8. The
//! answer has the same form. A question that cannot be read, and a mistake in
//! here, give an empty answer, which the Java side takes as "no".

pub mod links;
pub mod net;
pub mod pages;
pub mod settings;
pub mod trust;
pub mod watch;

use links::Go;
use net::Failure;
use rustls::pki_types::UnixTime;
use settings::{PORT, Settings, Theme, address, hex, typed, unhex};
use std::net::Ipv4Addr;
use watch::{Heard, Memory};

/// The parts of a question. A missing one reads as empty.
struct Parts<'a>(Vec<&'a str>);

impl<'a> Parts<'a> {
    fn at(&self, i: usize) -> &'a str {
        self.0.get(i).copied().unwrap_or("")
    }
    fn settings(&self) -> Settings {
        Settings::read(self.at(1))
    }
    fn ip(&self, i: usize) -> Option<Ipv4Addr> {
        address(self.at(i))
    }
}

pub fn answer(question: &str) -> Option<Vec<String>> {
    let q = Parts(question.split('\0').collect());
    let one = |text: String| Some(vec![text]);
    let yes = |yes: bool| yes.then(|| vec!["yes".to_owned()]);
    match q.at(0) {
        // For the web views. 1 settings, 2 address, 3 certificate or link
        "trusted" => yes(trust::trusted(&q.settings(), q.ip(2)?, &unhex(q.at(3))?, UnixTime::now())),
        "panel-loads" => yes(links::panel_loads(q.ip(2)?, q.at(3))),
        "router-loads" => yes(links::router_loads(q.ip(2)?, q.at(3))),
        "panel-link" => Some(go(links::from_panel(q.ip(2)?, q.at(3)))),
        "router-link" => Some(go(links::from_router(q.ip(2)?, q.at(3)))),
        "router-host" => one(links::router_host(q.at(3))?.to_string()),

        // Slow, never on the thread of the screen.
        // 2 address in use: it stays while it works, or empty
        "find" => Some(find(&q.settings(), q.ip(2), PORT)),
        "check" => Some(check(&q.settings(), Memory::read(q.at(2)), q.at(3), q.at(4).parse().unwrap_or(12), PORT)),

        // 1 settings, and the new ones come back
        "save" => {
            let mut s = q.settings();
            let (home, remote) = (typed(q.at(2)), typed(q.at(3)));
            let wrong = |ip: Option<Ipv4Addr>, text: &str| ip.is_none() && !text.trim().is_empty();
            let problem = if wrong(home, q.at(2)) || wrong(remote, q.at(3)) {
                "Enter the private address of the router, for example 192.168.x.x, without anything else."
            } else if home.is_none() && remote.is_none() {
                "Enter at least one address."
            } else if home == remote {
                "Both addresses are the same. Leave the second one empty."
            } else {
                s.place(home, remote);
                return Some(vec!["saved".into(), s.write()]);
            };
            Some(vec!["wrong".into(), pages::connect(&s, problem, Some(q.at(2)), Some(q.at(3)))])
        }
        // 2 address, 3 certificate, 4 authority or empty, as the owner saw them
        "confirm" => {
            let (mut s, ip, leaf) = (q.settings(), q.ip(2)?, unhex(q.at(3))?);
            if !s.knows(ip) || leaf.is_empty() {
                return None;
            }
            let authority = unhex(q.at(4))?;
            s.leaves.retain(|(at, _)| *at != ip);
            if authority.is_empty() {
                s.leaves.push((ip, trust::digest(&leaf)));
            } else if trust::signed_by(&authority, &leaf, ip, UnixTime::now()) {
                s.authority = Some(authority);
            } else {
                return None;
            }
            one(s.write())
        }
        "key" => {
            let mut s = q.settings();
            s.key = Some(q.at(2).to_owned()).filter(|key| settings::is_key(key));
            s.key.is_some().then(|| vec![s.write()])
        }
        "switch" => {
            let (mut s, (name, on)) = (q.settings(), q.at(2).split_once('=')?);
            let on = on == "1";
            *match name {
                "lock" => &mut s.lock,
                "customers" => &mut s.customers,
                "devices" => &mut s.devices,
                "router" => &mut s.router,
                _ => return None,
            } = on;
            one(s.write())
        }
        // 2 the choice, or nothing to hear the present one
        "theme" => {
            let mut s = q.settings();
            if q.at(2).is_empty() {
                return one(s.theme.name().to_owned());
            }
            s.theme = Theme::read(q.at(2))?;
            one(s.write())
        }
        "locked" => yes(q.settings().lock),
        "watching" => yes({
            let s = q.settings();
            s.key.is_some() && (s.customers || s.devices || s.router)
        }),
        "home" => one(q.settings().home?.to_string()),
        "way" => yes(net::way(q.at(1), q.ip(2)?)),
        "ready" => yes(q.settings().home.is_some() || q.settings().remote.is_some()),

        "page-connect" => one(pages::connect(&q.settings(), "", None, None)),
        "page-waiting" => one(pages::waiting()),
        "page-trouble" => one(pages::trouble(&q.settings(), q.at(2), q.at(3))),
        "page-router" => one(pages::router_trouble(q.ip(2)?)),
        "page-settings" => {
            let phone = pages::Phone { version: q.at(2), secure: q.at(3) == "yes", allowed: q.at(4) == "yes", refused: Memory::read(q.at(5)).refused };
            one(pages::settings(&q.settings(), &phone))
        }
        _ => None,
    }
}

fn go(go: Go) -> Vec<String> {
    let name = |text: &str| vec![text.to_owned()];
    match go {
        Go::Stay => name("stay"),
        Go::Router => name("router"),
        Go::Browser => name("browser"),
        Go::Nowhere => name("nowhere"),
        Go::Key(key) => vec!["key".into(), key],
    }
}

/// "at", address, "home" or "remote". Or "compare", address, certificate,
/// authority and the page. Or "trouble" and the page.
fn find(s: &Settings, used: Option<Ipv4Addr>, port: u16) -> Vec<String> {
    let at = |ip: Ipv4Addr, name: &str| vec!["at".into(), ip.to_string(), name.into()];
    // Both at once, so that being away costs no waiting. Home wins.
    let start = |ip: Option<Ipv4Addr>| {
        ip.map(|ip| {
            let s = s.clone();
            (ip, std::thread::spawn(move || net::probe(&s, ip, port)))
        })
    };
    let end = |job: Option<(Ipv4Addr, std::thread::JoinHandle<_>)>| job.map(|(ip, job)| (ip, job.join().unwrap_or(Err(Failure::Broken))));
    // A page in use is not thrown away because another way has opened.
    if let Some(ip) = used.filter(|ip| s.knows(*ip))
        && net::probe(s, ip, port).is_ok()
    {
        return at(ip, if s.home == Some(ip) { "home" } else { "remote" });
    }
    let (home, remote) = (start(s.home), start(s.remote));
    let home = end(home);
    let here = home.as_ref().filter(|(_, result)| result.is_ok()).map(|(ip, _)| at(*ip, "home"));
    // LuCI is at hand at home, so the way from outside is compared there too.
    if let Some(here) = &here
        && s.remote.is_none_or(|ip| s.confirmed(ip))
    {
        return here.clone();
    }
    let remote = end(remote);
    if let Some((ip, Ok(()))) = remote {
        return here.unwrap_or_else(|| at(ip, "remote"));
    }
    for (ip, result) in [&home, &remote].into_iter().flatten() {
        if !matches!(result, Err(Failure::Stranger(leaf)) if !leaf.is_empty()) {
            continue;
        }
        let Ok(found) = net::look(*ip, port) else { continue };
        let before = s.confirmed(*ip);
        let hash = trust::digest(found.authority.as_ref().unwrap_or(&found.leaf));
        return vec![
            "compare".into(),
            ip.to_string(),
            hex(&found.leaf),
            found.authority.as_deref().map(hex).unwrap_or_default(),
            pages::compare(s, *ip, found.authority.is_some(), &hash, before),
        ];
    }
    if let Some(here) = here {
        return here;
    }
    let state = |one: &Option<(Ipv4Addr, Result<(), Failure>)>| match one {
        Some((_, Err(Failure::Silent))) => "silent",
        Some((_, Err(Failure::Stranger(_)))) => "stranger",
        _ => "broken",
    };
    vec!["trouble".into(), pages::trouble(s, state(&home), state(&remote))]
}

/// The look in the background. The new memory, then kind, title and text of
/// each notification.
fn check(s: &Settings, mut memory: Memory, nets: &str, hour: u32, port: u16) -> Vec<String> {
    let heard = match &s.key {
        None => Heard::Away,
        Some(key) => listen(s, key, nets, port),
    };
    let notes = watch::notes(s, &mut memory, &heard, hour);
    let mut out = vec![memory.write()];
    for note in notes {
        out.extend([note.kind.to_owned(), note.title, note.text]);
    }
    out
}

fn listen(s: &Settings, key: &str, nets: &str, port: u16) -> Heard {
    let mut heard = Heard::Away;
    for ip in [s.home, s.remote].into_iter().flatten().filter(|ip| net::way(nets, *ip)) {
        match net::alerts(s, ip, port, key) {
            Ok((200, body)) => match watch::counts(&body) {
                Some(counts) => return Heard::Counts(counts),
                None => heard = Heard::Away,
            },
            // 400 is a version that does not know the question.
            Ok((400 | 403, _)) => return Heard::Refused,
            // The clock is not set yet, or the records are busy.
            Ok(_) | Err(Failure::Broken) => return Heard::Away,
            // Somebody else's Wi-Fi with the same addresses.
            Err(Failure::Stranger(_)) => {}
            Err(Failure::Silent) => heard = Heard::Nothing,
        }
    }
    heard
}

#[unsafe(no_mangle)]
pub extern "system" fn Java_com_devtanvirul_kahaf_Core_answer<'a>(
    mut env: jni::EnvUnowned<'a>,
    _: jni::objects::JClass<'a>,
    question: jni::objects::JByteArray<'a>,
) -> jni::objects::JByteArray<'a> {
    env.with_env(|env| -> Result<_, jni::errors::Error> {
        let bytes = env.convert_byte_array(&question)?;
        let answer = std::str::from_utf8(&bytes).ok().and_then(answer).unwrap_or_default();
        env.byte_array_from_slice(answer.join("\0").as_bytes())
    })
    .resolve::<jni::errors::ThrowRuntimeExAndDefault>()
}

