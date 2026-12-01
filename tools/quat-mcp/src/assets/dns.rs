//! The import client's DNS resolver (#293): a public host name that
//! resolves to a loopback, private, link-local, shared (CGNAT) or
//! unique-local address is refused at connect time, so neither a URL the
//! user gave nor a redirect can reach services on the user's machine or
//! network. Checking the resolved addresses (rather than the name) also
//! covers DNS rebinding: the addresses checked are the ones connected to.
//!
//! Through an HTTP proxy the proxy resolves the target, and this resolver
//! sees only the proxy's own name (which the user configured).

use std::net::{IpAddr, Ipv4Addr, SocketAddr};

use ipnet::Ipv4Net;
use reqwest::dns::{Addrs, Name, Resolve, Resolving};
use thiserror::Error;

/// IPv4 ranges `std` has no stable predicate for.
const NON_PUBLIC_V4: [Ipv4Net; 3] = [
    // "This network" (RFC 1122), beyond 0.0.0.0 itself.
    Ipv4Net::new_assert(Ipv4Addr::UNSPECIFIED, 8),
    // Shared address space, carrier-grade NAT (RFC 6598).
    Ipv4Net::new_assert(Ipv4Addr::new(100, 64, 0, 0), 10),
    // IETF protocol assignments (RFC 6890).
    Ipv4Net::new_assert(Ipv4Addr::new(192, 0, 0, 0), 24),
];

/// Whether `ip` is a public unicast address an asset host can have.
#[must_use]
pub fn is_public(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(a) => {
            !(a.is_loopback()
                || a.is_private()
                || a.is_link_local()
                || a.is_unspecified()
                || a.is_broadcast()
                || a.is_documentation()
                || a.is_multicast()
                || NON_PUBLIC_V4.iter().any(|n| n.contains(&a)))
        }
        IpAddr::V6(a) => match a.to_ipv4_mapped() {
            Some(v4) => is_public(IpAddr::V4(v4)),
            None => {
                !(a.is_loopback()
                    || a.is_unspecified()
                    || a.is_unique_local()
                    || a.is_unicast_link_local()
                    || a.is_multicast())
            }
        },
    }
}

/// A name with no public address.
#[derive(Debug, Error)]
#[error("{host} resolves only to local or private addresses; asset downloads need a public host")]
pub struct NotPublic {
    host: String,
}

/// The system resolver, keeping only public addresses.
#[derive(Debug, Clone, Copy, Default)]
pub struct PublicOnly;

impl Resolve for PublicOnly {
    fn resolve(&self, name: Name) -> Resolving {
        let host = name.as_str().to_owned();
        Box::pin(async move {
            let found: Vec<SocketAddr> =
                tokio::net::lookup_host((host.as_str(), 0)).await?.collect();
            let public = only_public(found);
            if public.is_empty() {
                return Err(Box::new(NotPublic { host }) as _);
            }
            Ok(Box::new(public.into_iter()) as Addrs)
        })
    }
}

fn only_public(addrs: Vec<SocketAddr>) -> Vec<SocketAddr> {
    addrs.into_iter().filter(|a| is_public(a.ip())).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn local_and_private_addresses_are_not_public() {
        for local in [
            "127.0.0.1",
            "10.1.2.3",
            "172.16.0.1",
            "192.168.1.1",
            "169.254.169.254",
            "100.64.0.1",
            "0.0.0.0",
            "0.1.2.3",
            "255.255.255.255",
            "224.0.0.1",
            "::1",
            "::",
            "fd00::1",
            "fe80::1",
            "::ffff:127.0.0.1",
            "::ffff:10.0.0.1",
        ] {
            assert!(!is_public(local.parse().unwrap()), "{local}");
        }
        for public in [
            "93.184.216.34",
            "1.1.1.1",
            "2606:4700::1111",
            "::ffff:8.8.8.8",
        ] {
            assert!(is_public(public.parse().unwrap()), "{public}");
        }
    }

    #[test]
    fn only_public_addresses_are_kept() {
        let addrs = vec![
            "10.0.0.1:443".parse().unwrap(),
            "93.184.216.34:443".parse().unwrap(),
        ];
        assert_eq!(
            only_public(addrs),
            vec!["93.184.216.34:443".parse().unwrap()]
        );
    }

    #[tokio::test]
    async fn localhost_is_refused() {
        let err = PublicOnly
            .resolve("localhost".parse().unwrap())
            .await
            .err()
            .unwrap();
        assert!(err.to_string().contains("local or private"), "{err}");
    }
}
