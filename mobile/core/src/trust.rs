//! Is this certificate the one of the owner's router? The answer depends only
//! on what the owner compared with LuCI, never on the authorities of the phone.

use crate::settings::Settings;
use rustls::pki_types::{CertificateDer, ServerName, UnixTime};
use std::net::Ipv4Addr;

pub fn digest(bytes: &[u8]) -> [u8; 32] {
    let mut out = [0; 32];
    out.copy_from_slice(ring::digest::digest(&ring::digest::SHA256, bytes).as_ref());
    out
}

/// As LuCI writes it: 7C:41:9E…
pub fn code(hash: &[u8; 32]) -> String {
    hash.iter().map(|b| format!("{b:02X}")).collect::<Vec<_>>().join(":")
}

/// Signature, dates, use, address, and the limits inside the authority itself.
pub fn signed_by(authority: &[u8], leaf: &[u8], ip: Ipv4Addr, now: UnixTime) -> bool {
    let (authority, leaf) = (CertificateDer::from(authority), CertificateDer::from(leaf));
    let (Ok(anchor), Ok(end)) = (webpki::anchor_from_trusted_cert(&authority), webpki::EndEntityCert::try_from(&leaf)) else {
        return false;
    };
    let name = ServerName::IpAddress(std::net::IpAddr::V4(ip).into());
    end.verify_for_usage(&[webpki::ring::ECDSA_P256_SHA256], &[anchor], &[], now, webpki::KeyUsage::server_auth(), None, None).is_ok()
        && end.verify_is_valid_for_subject_name(&name).is_ok()
}

pub fn trusted(settings: &Settings, ip: Ipv4Addr, leaf: &[u8], now: UnixTime) -> bool {
    if !settings.knows(ip) || leaf.is_empty() {
        return false;
    }
    let hash = digest(leaf);
    settings.leaves.iter().any(|(at, known)| *at == ip && *known == hash)
        || settings.authority.as_ref().is_some_and(|authority| signed_by(authority, leaf, ip, now))
}
