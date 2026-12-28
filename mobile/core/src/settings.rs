//! What the app remembers. One "name=value" per line, unknown lines are dropped,
//! and a line that cannot be read counts as missing. No password is in here.

use std::fmt::Write;
use std::net::Ipv4Addr;

pub const PORT: u16 = 8443;

/// The colours of the app and, through it, of the panel.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Theme {
    #[default]
    System,
    Light,
    Dark,
}

impl Theme {
    pub const ALL: [(Theme, &str, &str); 3] = [(Theme::System, "system", "System"), (Theme::Light, "light", "Light"), (Theme::Dark, "dark", "Dark")];

    pub fn read(name: &str) -> Option<Theme> {
        Theme::ALL.iter().find(|one| one.1 == name).map(|one| one.0)
    }

    pub fn name(self) -> &'static str {
        Theme::ALL.iter().find(|one| one.0 == self).map_or("system", |one| one.1)
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Settings {
    pub home: Option<Ipv4Addr>,
    pub remote: Option<Ipv4Addr>,
    /// The owner's own authority, DER. The owner compared its code.
    pub authority: Option<Vec<u8>>,
    /// SHA-256 of single certificates that the owner compared.
    pub leaves: Vec<(Ipv4Addr, [u8; 32])>,
    /// Only reads counts, see policy/watch.h.
    pub key: Option<String>,
    pub lock: bool,
    pub customers: bool,
    pub devices: bool,
    pub router: bool,
    pub theme: Theme,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            home: None,
            remote: None,
            authority: None,
            leaves: Vec::new(),
            key: None,
            lock: true,
            customers: true,
            devices: true,
            router: true,
            theme: Theme::System,
        }
    }
}

impl Settings {
    pub fn read(text: &str) -> Self {
        let mut s = Settings::default();
        for (name, value) in text.lines().filter_map(|line| line.split_once('=')) {
            match name {
                "home" => s.home = address(value),
                "remote" => s.remote = address(value),
                "authority" => s.authority = unhex(value).filter(|der| !der.is_empty()),
                "leaf" => {
                    let parts = value.split_once(' ');
                    if let Some((Some(ip), Some(hash))) = parts.map(|(ip, hash)| (address(ip), unhex(hash)))
                        && let Ok(hash) = hash.try_into()
                    {
                        s.leaves.push((ip, hash));
                    }
                }
                "key" => s.key = Some(value.to_owned()).filter(|key| is_key(key)),
                "lock" => s.lock = value != "0",
                "customers" => s.customers = value != "0",
                "devices" => s.devices = value != "0",
                "router" => s.router = value != "0",
                "theme" => s.theme = Theme::read(value).unwrap_or_default(),
                _ => {}
            }
        }
        s
    }

    pub fn write(&self) -> String {
        let mut out = String::new();
        for (name, ip) in [("home", self.home), ("remote", self.remote)] {
            if let Some(ip) = ip {
                let _ = writeln!(out, "{name}={ip}");
            }
        }
        if let Some(der) = &self.authority {
            let _ = writeln!(out, "authority={}", hex(der));
        }
        for (ip, hash) in &self.leaves {
            let _ = writeln!(out, "leaf={ip} {}", hex(hash));
        }
        if let Some(key) = &self.key {
            let _ = writeln!(out, "key={key}");
        }
        for (name, on) in [("lock", self.lock), ("customers", self.customers), ("devices", self.devices), ("router", self.router)] {
            let _ = writeln!(out, "{name}={}", u8::from(on));
        }
        let _ = writeln!(out, "theme={}", self.theme.name());
        out
    }

    pub fn knows(&self, ip: Ipv4Addr) -> bool {
        self.home == Some(ip) || self.remote == Some(ip)
    }

    /// The owner has compared a certificate for this address before.
    pub fn confirmed(&self, ip: Ipv4Addr) -> bool {
        self.authority.is_some() || self.leaves.iter().any(|(at, _)| *at == ip)
    }

    /// New addresses. What was compared for an address that is gone goes too.
    /// The authority stays: it holds for the addresses in its own limits only.
    pub fn place(&mut self, home: Option<Ipv4Addr>, remote: Option<Ipv4Addr>) {
        if self.home != home {
            // Another router, so the notification key belongs to nobody here.
            self.key = None;
        }
        self.home = home;
        self.remote = remote;
        self.leaves.retain(|(ip, _)| home == Some(*ip) || remote == Some(*ip));
    }
}

pub fn is_key(text: &str) -> bool {
    text.len() == 112 && text.bytes().all(|c| matches!(c, b'0'..=b'9' | b'a'..=b'f'))
}

/// Only private IPv4 addresses. The panel never has another one, and a slip of
/// the finger must not send the owner to a stranger on the internet.
pub fn address(text: &str) -> Option<Ipv4Addr> {
    text.parse::<Ipv4Addr>().ok().filter(|ip| ip.is_private())
}

/// What a person types or pastes: also "https://192.168.1.1:8443/".
pub fn typed(text: &str) -> Option<Ipv4Addr> {
    let text = text.trim();
    let text = text.strip_prefix("https://").or_else(|| text.strip_prefix("http://")).unwrap_or(text);
    let text = text.split('/').next().unwrap_or("");
    address(text.strip_suffix(":8443").unwrap_or(text))
}

pub fn hex(bytes: &[u8]) -> String {
    bytes.iter().fold(String::with_capacity(bytes.len() * 2), |mut out, b| {
        let _ = write!(out, "{b:02x}");
        out
    })
}

pub fn unhex(text: &str) -> Option<Vec<u8>> {
    let digit = |c: u8| (c as char).to_digit(16).map(|v| v as u8);
    if !text.len().is_multiple_of(2) {
        return None;
    }
    text.as_bytes().chunks(2).map(|pair| Some(digit(pair[0])? << 4 | digit(pair[1])?)).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip() {
        let mut s = Settings { home: address("192.168.1.1"), remote: address("10.1.2.3"), ..Settings::default() };
        s.authority = Some(vec![1, 2, 255]);
        s.leaves.push((s.remote.unwrap(), [7; 32]));
        s.key = Some("ab".repeat(56));
        s.devices = false;
        assert_eq!(Settings::read(&s.write()), s);
        assert_eq!(Settings::read(&Settings::default().write()), Settings::default());
        for (theme, name, _) in Theme::ALL {
            s.theme = theme;
            assert_eq!(Settings::read(&s.write()), s);
            assert_eq!((Theme::read(name), theme.name()), (Some(theme), name));
        }
        // Settings of 1.1.0 and a name that nobody knows.
        assert_eq!(Settings::read("lock=1\n").theme, Theme::System);
        assert_eq!(Settings::read("theme=pink\n").theme, Theme::System);
    }

    #[test]
    fn damaged_lines_open_nothing() {
        let s = Settings::read("home=8.8.8.8\nremote=nonsense\nauthority=zz\nleaf=192.168.1.1 abcd\nleaf\nkey=short\nlock=\n\0\n=\n");
        assert_eq!(s, Settings::default());
        assert!(s.lock);
    }

    #[test]
    fn typed_addresses() {
        for good in ["192.168.1.1", " https://192.168.1.1:8443/ ", "http://192.168.1.1", "192.168.1.1:8443"] {
            assert_eq!(typed(good), address("192.168.1.1"), "{good}");
        }
        for bad in ["", "192.168.1", "1.1.1.1", "example.com", "192.168.1.1@evil.example", "https://192.168.1.1:9000/", "192.168.01.1", "::1", "127.0.0.1"] {
            assert_eq!(typed(bad), None, "{bad}");
        }
    }

    #[test]
    fn a_new_address_forgets_what_was_compared() {
        let (a, b, c) = (address("192.168.1.1"), address("10.0.0.2"), address("10.0.0.3"));
        let mut s = Settings { home: a, remote: b, key: Some("ab".repeat(56)), ..Settings::default() };
        s.leaves = vec![(a.unwrap(), [1; 32]), (b.unwrap(), [2; 32])];
        s.place(a, c);
        assert_eq!((s.leaves.len(), s.key.is_some()), (1, true));
        s.place(c, None);
        assert_eq!((s.leaves.len(), s.key.is_some()), (0, false));
    }
}
