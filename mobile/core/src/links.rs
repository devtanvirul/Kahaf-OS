//! Where an address may lead. The page in the window never decides this.

use crate::settings::{PORT, address, is_key};
use std::net::Ipv4Addr;

#[derive(Debug, PartialEq)]
pub enum Go {
    Stay,
    /// A window of its own, in another process, for another router's page.
    Router,
    Browser,
    /// The panel hands over the key for notifications.
    Key(String),
    Nowhere,
}

/// Scheme, host and port. Anything unusual is None.
fn split(url: &str) -> Option<(&str, &str, u16)> {
    if url.bytes().any(|c| c <= b' ' || c == b'\\' || c == 0x7f) {
        return None;
    }
    let (scheme, rest) = url.split_once("://")?;
    let usual = match scheme {
        "https" | "wss" => 443,
        "http" | "ws" => 80,
        _ => return None,
    };
    let place = rest.split(['/', '?', '#']).next()?;
    if place.contains(['@', '[', '%']) {
        return None;
    }
    let (host, port) = match place.split_once(':') {
        Some((host, port)) if port.bytes().all(|c| c.is_ascii_digit()) => (host, port.parse().ok()?),
        Some(_) => return None,
        None => (place, usual),
    };
    (!host.is_empty() && port != 0).then_some((scheme, host, port))
}

fn is_panel(panel: Ipv4Addr, url: &str) -> bool {
    matches!(split(url), Some(("https", host, PORT)) if address(host) == Some(panel))
}

/// A click in the panel, or a page that wants to go somewhere.
pub fn from_panel(panel: Ipv4Addr, url: &str) -> Go {
    if let Some(key) = url.strip_prefix("kahaf-app:watch/") {
        return if is_key(key) { Go::Key(key.to_owned()) } else { Go::Nowhere };
    }
    if is_panel(panel, url) {
        return Go::Stay;
    }
    elsewhere(url)
}

fn elsewhere(url: &str) -> Go {
    match split(url) {
        Some(("http" | "https", host, _)) => match host.parse::<Ipv4Addr>() {
            Ok(ip) if ip.is_private() => Go::Router,
            Ok(_) => Go::Nowhere,
            // A name. Names of the own network do not exist on the way outside.
            Err(_) if host.contains('.') && host.bytes().any(|c| c.is_ascii_alphabetic()) => Go::Browser,
            Err(_) => Go::Nowhere,
        },
        _ => Go::Nowhere,
    }
}

/// May the panel load this? Only from itself, whatever the page says.
pub fn panel_loads(panel: Ipv4Addr, url: &str) -> bool {
    is_panel(panel, url) || url.starts_with("data:") || url.strip_prefix("blob:").is_some_and(|url| is_panel(panel, url))
}

/// The host of a router page, if the app opens it at all.
pub fn router_host(url: &str) -> Option<Ipv4Addr> {
    match split(url) {
        Some(("http" | "https", host, _)) => address(host),
        _ => None,
    }
}

/// A router page may use its own address on every port and nothing else. So a
/// manipulated customer router reaches neither the panel nor other routers.
pub fn router_loads(host: Ipv4Addr, url: &str) -> bool {
    let own = |url: &str| split(url).is_some_and(|(_, at, _)| address(at) == Some(host));
    own(url) || url == "about:blank" || url.starts_with("data:") || url.strip_prefix("blob:").is_some_and(own)
}

pub fn from_router(host: Ipv4Addr, url: &str) -> Go {
    if router_loads(host, url) && !url.starts_with("data:") {
        return Go::Stay;
    }
    match elsewhere(url) {
        Go::Browser => Go::Browser,
        _ => Go::Nowhere,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    const PANEL: Ipv4Addr = Ipv4Addr::new(192, 168, 1, 1);
    const OTHER: Ipv4Addr = Ipv4Addr::new(10, 66, 0, 21);

    #[test]
    fn panel_links() {
        for url in ["https://192.168.1.1:8443", "https://192.168.1.1:8443/", "https://192.168.1.1:8443/?a#b"] {
            assert_eq!(from_panel(PANEL, url), Go::Stay, "{url}");
        }
        // Access points and routers with DHCP, and LuCI.
        for url in ["http://10.66.0.21/", "http://10.66.1.9:8080/", "https://10.66.0.21/", "http://192.168.1.1/cgi-bin/luci/admin/system/flash", "http://192.168.1.1:8443/"] {
            assert_eq!(from_panel(PANEL, url), Go::Router, "{url}");
        }
        assert_eq!(from_panel(PANEL, "https://devtanvirul.com/"), Go::Browser);
        let key = "0f".repeat(56);
        assert_eq!(from_panel(PANEL, &format!("kahaf-app:watch/{key}")), Go::Key(key));
        for url in [
            "", "javascript:alert(1)", "intent://x#Intent;end", "file:///data/data", "content://x", "kahaf-app:watch/zz", "kahaf-app:unlock",
            "https://192.168.1.1:8443@evil.example/", "https://192.168.1.1:8443\\@evil.example/", "http://8.8.8.8/", "http://127.0.0.1/", "http://localhost/",
            "http://[::1]/", "https://192.168.1.1:84430000/", "https://192.168.1.1:/", "tel:123", "http://0300.0250.1.1/", "http://3232235777/", "HTTP://10.66.0.21/",
            "http://10.66.0.21 /",
        ] {
            assert_eq!(from_panel(PANEL, url), Go::Nowhere, "{url}");
        }
    }

    #[test]
    fn panel_loads_only_itself() {
        for url in ["https://192.168.1.1:8443/app.js", "blob:https://192.168.1.1:8443/1-2", "data:image/png;base64,"] {
            assert!(panel_loads(PANEL, url), "{url}");
        }
        for url in ["http://192.168.1.1:8443/app.js", "https://192.168.1.1/app.js", "https://192.168.1.10:8443/", "https://192.168.1.1:8443.evil.example/", "https://evil.example/", "blob:https://evil.example/1", "file:///x"] {
            assert!(!panel_loads(PANEL, url), "{url}");
        }
    }

    #[test]
    fn router_pages_stay_among_themselves() {
        assert_eq!(router_host("http://10.66.0.21/"), Some(OTHER));
        assert_eq!(router_host("http://example.com/"), None);
        for url in ["http://10.66.0.21/a", "https://10.66.0.21:8443/", "ws://10.66.0.21:81/x"] {
            assert!(router_loads(OTHER, url), "{url}");
        }
        for url in ["https://192.168.1.1:8443/", "http://10.66.0.22/", "http://10.66.0.1/", "https://cdn.example/x.js", "http://localhost/", "kahaf-app:watch/00"] {
            assert!(!router_loads(OTHER, url), "{url}");
        }
        assert_eq!(from_router(OTHER, "http://10.66.0.21/next"), Go::Stay);
        assert_eq!(from_router(OTHER, "http://10.66.0.22/"), Go::Nowhere);
        assert_eq!(from_router(OTHER, "https://vendor.example/help"), Go::Browser);
        assert_eq!(from_router(OTHER, &format!("kahaf-app:watch/{}", "0f".repeat(56))), Go::Nowhere);
    }
}
