//! One HTTPS request to the router over a socket of its own. The panel itself
//! runs in Android's web view, which asks trust.rs about the certificate too.

use crate::settings::{PORT, Settings};
use crate::trust;
use rustls::client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier};
use rustls::crypto::{CryptoProvider, verify_tls12_signature, verify_tls13_signature};
use rustls::pki_types::pem::PemObject;
use rustls::pki_types::{CertificateDer, ServerName, UnixTime};
use rustls::{CertificateError, ClientConfig, ClientConnection, DigitallySignedStruct, Error, SignatureScheme, StreamOwned};
use std::io::{ErrorKind, Read, Write};
use std::net::{Ipv4Addr, SocketAddr, TcpStream};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

const ANSWER: usize = 64 * 1024;

#[derive(Debug)]
struct Judge {
    ip: Ipv4Addr,
    /// None: look at the certificate, for a person who compares it. Nothing is
    /// sent over such a connection except the request for the public file.
    settings: Option<Settings>,
    seen: Mutex<Vec<u8>>,
    provider: Arc<CryptoProvider>,
}

impl ServerCertVerifier for Judge {
    fn verify_server_cert(&self, leaf: &CertificateDer<'_>, _: &[CertificateDer<'_>], _: &ServerName<'_>, _: &[u8], now: UnixTime) -> Result<ServerCertVerified, Error> {
        if let Ok(mut seen) = self.seen.lock() {
            *seen = leaf.to_vec();
        }
        match &self.settings {
            Some(settings) if !trust::trusted(settings, self.ip, leaf, now) => Err(CertificateError::UnknownIssuer.into()),
            _ => Ok(ServerCertVerified::assertion()),
        }
    }

    // The router has to prove that it holds the key of the certificate.
    fn verify_tls12_signature(&self, message: &[u8], cert: &CertificateDer<'_>, dss: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, Error> {
        verify_tls12_signature(message, cert, dss, &self.provider.signature_verification_algorithms)
    }

    fn verify_tls13_signature(&self, message: &[u8], cert: &CertificateDer<'_>, dss: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, Error> {
        verify_tls13_signature(message, cert, dss, &self.provider.signature_verification_algorithms)
    }

    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        self.provider.signature_verification_algorithms.supported_schemes()
    }
}

#[derive(Debug, PartialEq)]
pub enum Failure {
    /// Nobody answers at this address.
    Silent,
    /// Somebody answers, but not the owner's router. The certificate, or empty
    /// for something without HTTPS.
    Stranger(Vec<u8>),
    /// The router, but the answer cannot be used.
    Broken,
}

pub struct Line {
    stream: StreamOwned<ClientConnection, TcpStream>,
    end: Instant,
    ip: Ipv4Addr,
}

fn open(ip: Ipv4Addr, port: u16, settings: Option<&Settings>, wait: Duration) -> Result<(Line, Vec<u8>), Failure> {
    // The newer default needs a C++ library ten times the size of this one.
    #[allow(deprecated)]
    let provider = Arc::new(rustls::crypto::ring::default_provider());
    let judge = Arc::new(Judge { ip, settings: settings.cloned(), seen: Mutex::default(), provider: provider.clone() });
    let config = ClientConfig::builder_with_provider(provider)
        .with_safe_default_protocol_versions()
        .map_err(|_| Failure::Broken)?
        .dangerous()
        .with_custom_certificate_verifier(judge.clone())
        .with_no_client_auth();
    let name = ServerName::IpAddress(std::net::IpAddr::V4(ip).into());
    let mut tls = ClientConnection::new(Arc::new(config), name).map_err(|_| Failure::Broken)?;
    let mut socket = TcpStream::connect_timeout(&SocketAddr::from((ip, port)), wait).map_err(|e| match e.kind() {
        // A machine is there and has nothing on this port.
        ErrorKind::ConnectionRefused => Failure::Stranger(Vec::new()),
        _ => Failure::Silent,
    })?;
    let end = Instant::now() + Duration::from_secs(10);
    let _ = socket.set_read_timeout(Some(Duration::from_secs(5)));
    let _ = socket.set_write_timeout(Some(Duration::from_secs(5)));
    while tls.is_handshaking() {
        let done = tls.complete_io(&mut socket);
        if done.is_err() || Instant::now() > end {
            let seen = judge.seen.lock().map(|seen| seen.clone()).unwrap_or_default();
            return Err(match done {
                Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) && seen.is_empty() => Failure::Silent,
                _ => Failure::Stranger(seen),
            });
        }
    }
    let seen = judge.seen.lock().map(|seen| seen.clone()).unwrap_or_default();
    Ok((Line { stream: StreamOwned::new(tls, socket), end, ip }, seen))
}

impl Line {
    fn ask(mut self, request: &str) -> Result<(u16, Vec<u8>), Failure> {
        let mut all = Vec::new();
        let mut part = [0; 4096];
        self.stream.write_all(request.as_bytes()).and_then(|()| self.stream.flush()).map_err(|_| Failure::Broken)?;
        loop {
            match self.stream.read(&mut part) {
                Ok(0) => break,
                Ok(n) => all.extend_from_slice(&part[..n]),
                // The router closes the connection without a goodbye.
                Err(e) if e.kind() == ErrorKind::UnexpectedEof => break,
                Err(_) => return Err(Failure::Broken),
            }
            if all.len() > ANSWER || Instant::now() > self.end {
                return Err(Failure::Broken);
            }
        }
        answer(&all).ok_or(Failure::Broken)
    }
}

fn answer(all: &[u8]) -> Option<(u16, Vec<u8>)> {
    let head = all.windows(4).position(|w| w == b"\r\n\r\n")?;
    let line = std::str::from_utf8(all.get(..12)?).ok()?;
    Some((line.strip_prefix("HTTP/1.1 ")?.parse().ok()?, all[head + 4..].to_vec()))
}

/// Is the owner's router at this address right now?
pub fn probe(settings: &Settings, ip: Ipv4Addr, port: u16) -> Result<(), Failure> {
    open(ip, port, Some(settings), Duration::from_secs(2)).map(|_| ())
}

pub struct Found {
    pub leaf: Vec<u8>,
    /// Only if it really signed that certificate for this address.
    pub authority: Option<Vec<u8>>,
}

/// What a person has to compare before the first use.
pub fn look(ip: Ipv4Addr, port: u16) -> Result<Found, Failure> {
    let (line, leaf) = open(ip, port, None, Duration::from_secs(4))?;
    let file = line.ip;
    let file = line.ask(&format!("GET /kahaf-ca.crt HTTP/1.1\r\nHost: {file}:{PORT}\r\nConnection: close\r\n\r\n"));
    let authority = match file {
        Ok((200, text)) => CertificateDer::from_pem_slice(&text).ok().map(|der| der.to_vec()),
        _ => None,
    }
    .filter(|authority| trust::signed_by(authority, &leaf, ip, UnixTime::now()));
    Ok(Found { leaf, authority })
}

/// Sends the key, so the certificate is checked before the first byte.
pub fn alerts(settings: &Settings, ip: Ipv4Addr, port: u16, key: &str) -> Result<(u16, Vec<u8>), Failure> {
    let (line, _) = open(ip, port, Some(settings), Duration::from_secs(5))?;
    let host = format!("{ip}:{PORT}");
    line.ask(&format!(
        "POST /api/alerts HTTP/1.1\r\nHost: {host}\r\nOrigin: https://{host}\r\nContent-Type: application/octet-stream\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{key}",
        key.len()
    ))
}

/// Networks of the phone as "address/prefix". A tunnel or Wi-Fi that holds the
/// address means that the way to the router exists.
pub fn way(nets: &str, ip: Ipv4Addr) -> bool {
    nets.split_whitespace().filter_map(|net| net.split_once('/')).any(|(own, bits)| {
        let (Ok(own), Ok(bits @ 8..=30)) = (own.parse::<Ipv4Addr>(), bits.parse::<u32>()) else { return false };
        (u32::from(own) ^ u32::from(ip)) >> (32 - bits) == 0
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ways() {
        let ip = Ipv4Addr::new(192, 168, 1, 1);
        assert!(way("10.0.0.5/8 192.168.1.77/24", ip));
        for none in ["", "192.168.2.7/24", "0.0.0.0/0", "192.168.1.1/32", "x/24", "192.168.1.1", "fe80::1/64"] {
            assert!(!way(none, ip), "{none}");
        }
    }

    #[test]
    fn answers() {
        assert_eq!(answer(b"HTTP/1.1 200 OK\r\nA: b\r\n\r\n{}"), Some((200, b"{}".to_vec())));
        for bad in [&b""[..], b"HTTP/1.1 200 OK\r\n", b"HTTP/1.0 200 OK\r\n\r\n", b"\r\n\r\n", b"HTTP/1.1 2x0 OK\r\n\r\n"] {
            assert_eq!(answer(bad), None);
        }
    }
}
