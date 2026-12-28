//! Which notifications follow from what the router said. The router sends only
//! counts, so no name of a customer can appear on a locked phone.

use crate::settings::Settings;
use std::fmt::Write;

#[derive(Debug, Default, PartialEq)]
pub struct Counts {
    pub day: u32,
    pub expired: u32,
    pub grace: u32,
    pub expired_new: u32,
    pub grace_new: u32,
    /// enum LinkState in native/status.h
    pub line: u32,
    /// Customers who say that they paid, and when the newest of them said so.
    pub told: u32,
    pub told_at: u32,
    pub marks: Option<Vec<String>>,
}

fn number(text: &str, name: &str) -> Option<u32> {
    let rest = text.split_once(&format!("\"{name}\":"))?.1;
    rest[..rest.find(|c: char| !c.is_ascii_digit())?].parse().ok()
}

/// The one form that native/panel/watch.h writes.
pub fn counts(body: &[u8]) -> Option<Counts> {
    let text = std::str::from_utf8(body).ok()?.trim();
    let marks = text.split_once("\"marks\":")?.1.strip_suffix('}')?;
    let marks = if marks == "null" {
        None
    } else {
        let list = marks.strip_prefix('[')?.strip_suffix(']')?;
        let one = |part: &str| {
            let mark = part.strip_prefix('"')?.strip_suffix('"')?;
            (mark.len() == 8 && mark.bytes().all(|c| c.is_ascii_hexdigit())).then(|| mark.to_owned())
        };
        Some(if list.is_empty() { Vec::new() } else { list.split(',').map(one).collect::<Option<_>>()? })
    };
    Some(Counts {
        day: number(text, "day")?,
        expired: number(text, "expired")?,
        grace: number(text, "grace")?,
        expired_new: number(text, "expiredNew")?,
        grace_new: number(text, "graceNew")?,
        line: number(text, "line")?,
        // A router before 0.59.0 does not say it.
        told: number(text, "told").unwrap_or(0),
        told_at: number(text, "toldAt").unwrap_or(0),
        marks,
    })
}

#[derive(Debug, PartialEq)]
pub enum Heard {
    Counts(Counts),
    /// There is a way to the router and it says nothing.
    Nothing,
    /// The router needs a new sign-in in the app, or an older version runs.
    Refused,
    /// Not at home and no tunnel. That is no news.
    Away,
}

/// What was told before, so that nothing is told twice.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Memory {
    pub day: u32,
    pub silent: u32,
    pub down: bool,
    /// The newest customer who said that they paid.
    pub told: u32,
    /// None before the first look: what is there then is not new.
    pub marks: Option<Vec<String>>,
    /// The last answer of the router, for the settings page.
    pub refused: bool,
}

impl Memory {
    pub fn read(text: &str) -> Self {
        let mut m = Memory::default();
        for (name, value) in text.lines().filter_map(|line| line.split_once('=')) {
            match name {
                "day" => m.day = value.parse().unwrap_or(0),
                "silent" => m.silent = value.parse().unwrap_or(0),
                "down" => m.down = value == "1",
                "told" => m.told = value.parse().unwrap_or(0),
                "refused" => m.refused = value == "1",
                "marks" => m.marks = Some(value.split_whitespace().map(str::to_owned).collect()),
                _ => {}
            }
        }
        m
    }

    pub fn write(&self) -> String {
        let mut out = format!("day={}\nsilent={}\ndown={}\ntold={}\nrefused={}\n", self.day, self.silent, u8::from(self.down), self.told, u8::from(self.refused));
        if let Some(marks) = &self.marks {
            let _ = writeln!(out, "marks={}", marks.join(" "));
        }
        out
    }
}

pub struct Note {
    /// A newer note of the same kind takes the place of the old one, and one
    /// without a title takes it away.
    pub kind: &'static str,
    pub title: String,
    pub text: String,
}

fn people(n: u32) -> String {
    format!("{n} customer{}", if n == 1 { "" } else { "s" })
}

const MOST: usize = 512;

pub fn notes(settings: &Settings, memory: &mut Memory, heard: &Heard, hour: u32) -> Vec<Note> {
    let mut out = Vec::new();
    match heard {
        Heard::Away => {}
        Heard::Refused => (memory.refused, memory.silent) = (true, 0),
        Heard::Nothing => {
            memory.silent = memory.silent.saturating_add(1);
            // Once is a router that restarts or a weak signal.
            if memory.silent == 2 && settings.router {
                out.push(Note { kind: "router", title: "Router does not answer".into(), text: "No answer in the last two checks.".into() });
            }
        }
        Heard::Counts(now) => {
            let down = matches!(now.line, 3 | 4);
            // What was told is over.
            for (kind, over) in [("router", memory.silent > 1), ("line", memory.down && !down)] {
                if over {
                    out.push(Note { kind, title: String::new(), text: String::new() });
                }
            }
            (memory.refused, memory.silent) = (false, 0);
            if down && !memory.down && settings.router {
                out.push(Note { kind: "line", title: "Internet line is down".into(), text: "The router answers, but its internet line has no connection.".into() });
            }
            memory.down = down;
            // They wait for their internet, so this is told at any hour.
            if now.told == 0 {
                if memory.told != 0 {
                    out.push(Note { kind: "payments", title: String::new(), text: String::new() });
                }
            } else if now.told_at > memory.told && settings.customers {
                let title = format!("{} say{} the bill is paid", people(now.told), if now.told == 1 { "s" } else { "" });
                out.push(Note { kind: "payments", title, text: "Compare with your SMS, then turn the internet on.".into() });
            }
            memory.told = if now.told == 0 { 0 } else { memory.told.max(now.told_at) };
            // Plans end at midnight. Nobody wants to read that at night.
            if now.day > memory.day && hour >= 8 {
                // Without a look yesterday the changes of that day would be lost.
                let missed = memory.day != 0 && !next(memory.day, now.day);
                let old = (now.expired + now.grace).saturating_sub(now.expired_new + now.grace_new);
                memory.day = now.day;
                let title = match (now.expired_new, now.grace_new) {
                    (0, 0) if missed && old > 0 => Some(format!("{} to look at", people(old))),
                    (0, 0) => None,
                    (0, n) => Some(format!("{} to collect from today", people(n))),
                    (n, _) => Some(format!("{} expired today", people(n))),
                };
                if let Some(title) = title.filter(|_| settings.customers) {
                    out.push(Note { kind: "customers", title, text: format!("{} expired and {} in grace in all.", now.expired, now.grace) });
                }
            }
            if let Some(marks) = &now.marks {
                let known = memory.marks.get_or_insert_with(|| marks.clone());
                let fresh: Vec<_> = marks.iter().filter(|mark| !known.contains(mark)).cloned().collect();
                if !fresh.is_empty() && settings.devices {
                    let title = if fresh.len() == 1 { "New device on the customer network".into() } else { format!("{} new devices on the customer network", fresh.len()) };
                    out.push(Note { kind: "devices", title, text: "Not registered to anybody yet.".into() });
                }
                known.extend(fresh);
                let extra = known.len().saturating_sub(MOST);
                known.drain(..extra);
            }
        }
    }
    out
}

/// Is `to` the day after `from`? Both as 20261228.
fn next(from: u32, to: u32) -> bool {
    let (y, m, d) = (from / 10000, from / 100 % 100, from % 100);
    let leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
    let days = match m {
        4 | 6 | 9 | 11 => 30,
        2 => 28 + u32::from(leap),
        _ => 31,
    };
    to == if d < days { from + 1 } else if m < 12 { y * 10000 + (m + 1) * 100 + 1 } else { (y + 1) * 10000 + 101 }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn titles(m: &mut Memory, heard: &Heard, hour: u32) -> Vec<String> {
        notes(&Settings::default(), m, heard, hour).into_iter().map(|note| note.title).collect()
    }

    fn seen(day: u32, news: (u32, u32), all: (u32, u32), marks: &[&str]) -> Heard {
        Heard::Counts(Counts { day, expired: all.0, grace: all.1, expired_new: news.0, grace_new: news.1, line: 2, told: 0, told_at: 0, marks: Some(marks.iter().map(|m| m.to_string()).collect()) })
    }

    #[test]
    fn the_answer_of_the_router() {
        let good = br#"{"day":20261228,"expired":7,"grace":3,"expiredNew":2,"graceNew":1,"line":2,"marks":["0a1b2c3d","ffffffff"]}"#;
        let c = counts(good).unwrap();
        assert_eq!((c.day, c.expired, c.grace, c.expired_new, c.grace_new, c.line, c.marks.unwrap().len()), (20261228, 7, 3, 2, 1, 2, 2));
        assert_eq!(counts(&good[..good.len() - 1]), None);
        assert_eq!(counts(br#"{"day":1,"expired":7,"grace":3,"expiredNew":2,"graceNew":1,"line":2,"marks":["<b>"]}"#), None);
        assert_eq!(counts(br#"{"day":99999999999,"expired":7,"grace":3,"expiredNew":2,"graceNew":1,"line":2,"marks":null}"#), None);
        assert_eq!(counts(br#"{"day":1,"expired":7,"grace":3,"expiredNew":2,"graceNew":1,"line":2,"marks":null}"#).unwrap().marks, None);
        for bad in [&b""[..], b"{}", b"\xff", b"{\"marks\":}"] {
            assert_eq!(counts(bad), None);
        }
    }

    #[test]
    fn customers_once_a_day_and_not_at_night() {
        let mut m = Memory::default();
        assert!(titles(&mut m, &seen(20261228, (2, 1), (7, 3), &[]), 0).is_empty());
        assert_eq!(titles(&mut m, &seen(20261228, (2, 1), (7, 3), &[]), 8), ["2 customers expired today"]);
        assert!(titles(&mut m, &seen(20261228, (2, 1), (7, 3), &[]), 9).is_empty());
        assert!(titles(&mut m, &seen(20261229, (0, 0), (7, 3), &[]), 9).is_empty());
        assert_eq!(titles(&mut m, &seen(20261230, (0, 1), (7, 4), &[]), 9), ["1 customer to collect from today"]);
        // Two days without a look.
        assert_eq!(titles(&mut m, &seen(20270102, (0, 0), (7, 4), &[]), 9), ["11 customers to look at"]);
    }

    #[test]
    fn customers_who_say_they_paid() {
        let body = br#"{"day":20261228,"expired":7,"grace":3,"expiredNew":2,"graceNew":1,"line":2,"told":2,"toldAt":1798460000,"marks":[]}"#;
        let c = counts(body).unwrap();
        assert_eq!((c.told, c.told_at), (2, 1798460000));
        let mut m = Memory { day: 20261228, ..Memory::default() };
        let look = |told, told_at| Heard::Counts(Counts { day: 20261228, line: 2, told, told_at, ..Counts::default() });
        assert!(titles(&mut m, &look(0, 0), 3).is_empty());
        assert_eq!(titles(&mut m, &look(1, 100), 3), ["1 customer says the bill is paid"]);
        assert!(titles(&mut m, &look(1, 100), 3).is_empty());
        m = Memory::read(&m.write());
        // One is settled and another one asks: the number is the same.
        assert_eq!(titles(&mut m, &look(1, 200), 9), ["1 customer says the bill is paid"]);
        assert_eq!(titles(&mut m, &look(2, 300), 9), ["2 customers say the bill is paid"]);
        assert!(titles(&mut m, &look(1, 100), 9).is_empty());
        // All settled: the notification goes away.
        assert_eq!(titles(&mut m, &look(0, 0), 9), [""]);
        assert!(titles(&mut m, &look(0, 0), 9).is_empty());
        let off = Settings { customers: false, ..Settings::default() };
        assert!(notes(&off, &mut m, &look(1, 400), 9).is_empty());
    }

    #[test]
    fn devices_only_new_ones() {
        let mut m = Memory { day: 20261228, ..Memory::default() };
        let look = |marks: &[&str]| seen(20261228, (0, 0), (0, 0), marks);
        assert!(titles(&mut m, &look(&["a"]), 9).is_empty());
        assert_eq!(titles(&mut m, &look(&["a", "b"]), 9), ["New device on the customer network"]);
        assert!(titles(&mut m, &look(&["b"]), 9).is_empty());
        m = Memory::read(&m.write());
        assert!(titles(&mut m, &look(&["a", "b"]), 9).is_empty());
        assert_eq!(titles(&mut m, &look(&["c", "d"]), 9), ["2 new devices on the customer network"]);
        // Whoever joined while this was switched off is not news later.
        let off = Settings { devices: false, ..Settings::default() };
        assert!(notes(&off, &mut m, &look(&["e"]), 9).is_empty());
        assert!(titles(&mut m, &look(&["e"]), 9).is_empty());
    }

    #[test]
    fn silence_and_the_line() {
        let mut m = Memory { day: 20261228, ..Memory::default() };
        assert!(titles(&mut m, &Heard::Nothing, 9).is_empty());
        assert!(titles(&mut m, &Heard::Away, 9).is_empty());
        assert_eq!(titles(&mut m, &Heard::Nothing, 9), ["Router does not answer"]);
        assert!(titles(&mut m, &Heard::Nothing, 9).is_empty());
        let down = || Heard::Counts(Counts { day: 20261228, line: 3, ..Counts::default() });
        assert_eq!(titles(&mut m, &down(), 9), ["", "Internet line is down"]);
        assert!(titles(&mut m, &down(), 9).is_empty());
        let up = notes(&Settings::default(), &mut m, &Heard::Counts(Counts { day: 20261228, line: 2, ..Counts::default() }), 9);
        assert!(up.len() == 1 && up[0].kind == "line" && up[0].title.is_empty());
        assert!(titles(&mut m, &Heard::Refused, 9).is_empty() && m.refused && m.silent == 0);
    }

    #[test]
    fn days() {
        for (a, b) in [(20261228, 20261229), (20261231, 20270101), (20270228, 20270301), (20280228, 20280229), (20270430, 20270501)] {
            assert!(next(a, b));
        }
        assert!(!next(20261228, 20261230) && !next(20280228, 20280301));
    }
}
