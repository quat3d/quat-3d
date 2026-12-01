//! The HTTP layer the asset tools download through: a trait (so tests run
//! against an in-memory fake, never the network) and its reqwest client.

use std::future::Future;
use std::sync::Arc;
use std::time::Duration;

use reqwest::Url;
use thiserror::Error;

use super::dns::PublicOnly;

/// Hosts downloads may come from besides the configured API's own.
pub const DOWNLOAD_HOSTS: &[&str] = &["dl.polyhaven.org"];
/// Most redirects followed per request.
const MAX_REDIRECTS: usize = 3;

/// Why a download failed.
#[derive(Debug, Error)]
pub enum HttpError {
    /// No connection: offline, DNS, refused, TLS, proxy, timeout.
    #[error("could not reach {url}: {reason}")]
    Unreachable { url: String, reason: String },
    /// The server answered with an error status.
    #[error("{url} answered HTTP {status}")]
    Status { url: String, status: u16 },
    /// The body is larger than the caller allows.
    #[error("{url} is larger than the {limit}-byte limit")]
    TooLarge { url: String, limit: u64 },
    /// The URL (from an API response, or a redirect) is not one the asset
    /// tools may fetch.
    #[error("refusing to fetch {url}: {reason}")]
    Refused { url: String, reason: String },
}

/// Which URLs the asset tools may request. API responses are untrusted, so a
/// URL they name must be https on an allowed host ([`DOWNLOAD_HOSTS`] plus
/// the API's host), or share the configured API's exact origin (scheme, host
/// and port: a local mirror or test server). Anything else (plain http
/// elsewhere, loopback services such as the engine's own endpoint) is refused.
#[derive(Debug, Clone)]
pub struct UrlPolicy {
    api: Option<Url>,
    hosts: Vec<String>,
    /// Any https host with a public DNS name (an `asset_import` of a URL the
    /// user gave, #293).
    any_public: bool,
}

/// Whether `host` is a DNS name that can only be local: IP literals (any
/// address: a public IP is never needed for an asset host, and private,
/// loopback or link-local ones would reach the user's network),
/// `localhost` and the local / internal suffixes. Hosts that resolve to a
/// private address are caught at connect time by the import client's
/// resolver ([`PublicOnly`]).
fn local_host(url: &Url) -> bool {
    match url.host() {
        Some(url::Host::Domain(d)) => {
            let d = d.trim_end_matches('.').to_ascii_lowercase();
            !d.contains('.')
                || d == "localhost"
                || [".localhost", ".local", ".internal", ".lan", ".home.arpa"]
                    .iter()
                    .any(|s| d.ends_with(s))
        }
        Some(url::Host::Ipv4(_) | url::Host::Ipv6(_)) | None => true,
    }
}

impl UrlPolicy {
    /// The policy for an API at `api` (a base URL).
    #[must_use]
    pub fn new(api: &str) -> Self {
        let api = Url::parse(api).ok();
        let mut hosts: Vec<String> = DOWNLOAD_HOSTS.iter().map(|h| (*h).to_owned()).collect();
        if let Some(host) = api.as_ref().and_then(Url::host_str) {
            hosts.push(host.to_ascii_lowercase());
        }
        Self {
            api,
            hosts,
            any_public: false,
        }
    }

    /// The policy for a fixed set of `hosts` (https only), no API origin.
    #[must_use]
    pub fn hosts(hosts: &[&str]) -> Self {
        Self {
            api: None,
            hosts: hosts.iter().map(|h| h.to_ascii_lowercase()).collect(),
            any_public: false,
        }
    }

    /// Any https URL on a public DNS name (see [`local_host`]), plus
    /// `extra` origins (scheme, host and port) such as a test server.
    #[must_use]
    pub fn public_https() -> Self {
        Self {
            api: None,
            hosts: Vec::new(),
            any_public: true,
        }
    }

    /// Whether `url` may be requested.
    #[must_use]
    pub fn allows(&self, url: &Url) -> bool {
        if let Some(api) = &self.api
            && url.scheme() == api.scheme()
            && url.host_str() == api.host_str()
            && url.port_or_known_default() == api.port_or_known_default()
        {
            return true;
        }
        if url.scheme() != "https" || !url.username().is_empty() || url.password().is_some() {
            return false;
        }
        if self.any_public {
            return !local_host(url);
        }
        url.host_str()
            .is_some_and(|h| self.hosts.iter().any(|a| a.eq_ignore_ascii_case(h)))
    }

    /// Parses `url` and checks it.
    ///
    /// # Errors
    /// [`HttpError::Refused`] for an unparsable or disallowed URL.
    pub fn check(&self, url: &str) -> Result<Url, HttpError> {
        let refused = |reason: &str| HttpError::Refused {
            url: url.to_owned(),
            reason: reason.to_owned(),
        };
        let parsed = Url::parse(url).map_err(|_| refused("not a valid URL"))?;
        if self.allows(&parsed) {
            Ok(parsed)
        } else {
            Err(refused(&if self.any_public {
                "only https URLs on public host names are allowed (no IP addresses, \
                 localhost or local network names)"
                    .to_owned()
            } else {
                format!(
                    "only https from {} (or the configured API's origin) is allowed",
                    self.hosts.join(", ")
                )
            }))
        }
    }
}

/// Fetches whole response bodies.
pub trait Http: Send + Sync {
    /// GET `url` and return its body, failing with [`HttpError::TooLarge`]
    /// past `max_bytes` (checked against Content-Length and while reading).
    fn get(
        &self,
        url: &str,
        max_bytes: u64,
    ) -> impl Future<Output = Result<Vec<u8>, HttpError>> + Send;

    /// [`Http::get`] with one request header (an API key or token). The
    /// header goes only to `url`: a redirect is not followed with it.
    /// Instead its `Location` is checked against the URL policy and fetched
    /// as a second, plain [`Http::get`] without the header (APIs that answer
    /// with a 302 to signed storage). The secret must not appear in errors
    /// or logs.
    fn get_with_header(
        &self,
        url: &str,
        max_bytes: u64,
        header: (&str, &str),
    ) -> impl Future<Output = Result<Vec<u8>, HttpError>> + Send;
}

/// The real client: rustls with the platform's trust store, the standard
/// proxy environment variables, an identifying user agent and a timeout.
/// Every request and every redirect hop must pass `policy`.
#[derive(Debug, Clone)]
pub struct ReqwestHttp {
    client: reqwest::Client,
    /// For requests carrying a secret header: no redirects at all.
    no_redirect: reqwest::Client,
    policy: UrlPolicy,
}

impl ReqwestHttp {
    /// # Errors
    /// The TLS backend cannot be initialised.
    pub fn new(timeout: Duration, policy: UrlPolicy) -> Result<Self, reqwest::Error> {
        // A policy open to any public host also refuses names that resolve
        // to local or private addresses (`super::dns`).
        let builder = || {
            let b = reqwest::Client::builder()
                .user_agent(concat!("quat-mcp/", env!("CARGO_PKG_VERSION")))
                .timeout(timeout)
                .connect_timeout(Duration::from_secs(15));
            if policy.any_public {
                b.dns_resolver(Arc::new(PublicOnly))
            } else {
                b
            }
        };
        let redirects = policy.clone();
        let client = builder()
            .redirect(reqwest::redirect::Policy::custom(move |attempt| {
                if attempt.previous().len() >= MAX_REDIRECTS {
                    attempt.error(format!("more than {MAX_REDIRECTS} redirects"))
                } else if redirects.allows(attempt.url()) {
                    attempt.follow()
                } else {
                    let to = attempt.url().to_string();
                    attempt.error(format!("redirect to {to} is not an allowed download host"))
                }
            }))
            .build()?;
        let no_redirect = builder()
            .redirect(reqwest::redirect::Policy::none())
            .build()?;
        Ok(Self {
            client,
            no_redirect,
            policy,
        })
    }

    /// The URLs this client may request.
    #[must_use]
    pub fn policy(&self) -> &UrlPolicy {
        &self.policy
    }
}

fn unreachable(url: &str, e: &reqwest::Error) -> HttpError {
    // The chain carries the useful part (connection refused, DNS, proxy).
    let mut reason = e.to_string();
    let mut source = std::error::Error::source(e);
    while let Some(s) = source {
        reason.push_str(": ");
        reason.push_str(&s.to_string());
        source = s.source();
    }
    HttpError::Unreachable {
        url: url.to_owned(),
        reason,
    }
}

impl Http for ReqwestHttp {
    async fn get(&self, url: &str, max_bytes: u64) -> Result<Vec<u8>, HttpError> {
        let checked = self.policy.check(url)?;
        let response = self
            .client
            .get(checked)
            .send()
            .await
            .map_err(|e| unreachable(url, &e))?;
        read_body(url, response, max_bytes).await
    }

    async fn get_with_header(
        &self,
        url: &str,
        max_bytes: u64,
        (name, value): (&str, &str),
    ) -> Result<Vec<u8>, HttpError> {
        let checked = self.policy.check(url)?;
        let mut value =
            reqwest::header::HeaderValue::from_str(value).map_err(|_| HttpError::Refused {
                url: url.to_owned(),
                reason: format!("the {name} value is not a valid header value"),
            })?;
        value.set_sensitive(true);
        let response = self
            .no_redirect
            .get(checked)
            .header(name, value)
            .send()
            .await
            .map_err(|e| unreachable(url, &e))?;
        if response.status().is_redirection() {
            let target = redirect_target(&self.policy, url, &response)?;
            // A new request: no secret header, the policy-checked client.
            return self.get(target.as_str(), max_bytes).await;
        }
        read_body(url, response, max_bytes).await
    }
}

/// The `Location` of a redirect from `url`, resolved and checked against
/// `policy` (https on an allowed host, no credentials).
fn redirect_target(
    policy: &UrlPolicy,
    url: &str,
    response: &reqwest::Response,
) -> Result<Url, HttpError> {
    let refused = |reason: &str| HttpError::Refused {
        url: url.to_owned(),
        reason: reason.to_owned(),
    };
    let location = response
        .headers()
        .get(reqwest::header::LOCATION)
        .and_then(|v| v.to_str().ok())
        .ok_or_else(|| refused("redirected without a Location"))?;
    let target = response
        .url()
        .join(location)
        .map_err(|_| refused("redirected to an invalid Location"))?;
    policy.check(target.as_str())
}

/// The body of `response`, failing past `max_bytes`.
async fn read_body(
    url: &str,
    mut response: reqwest::Response,
    max_bytes: u64,
) -> Result<Vec<u8>, HttpError> {
    let status = response.status();
    if !status.is_success() {
        return Err(HttpError::Status {
            url: url.to_owned(),
            status: status.as_u16(),
        });
    }
    let too_large = || HttpError::TooLarge {
        url: url.to_owned(),
        limit: max_bytes,
    };
    if response.content_length().is_some_and(|n| n > max_bytes) {
        return Err(too_large());
    }
    let mut body = Vec::new();
    while let Some(chunk) = response.chunk().await.map_err(|e| unreachable(url, &e))? {
        if (body.len() + chunk.len()) as u64 > max_bytes {
            return Err(too_large());
        }
        body.extend_from_slice(&chunk);
    }
    Ok(body)
}

#[cfg(test)]
mod tests {
    use std::sync::{Arc, Mutex};

    use tokio::io::{AsyncReadExt, AsyncWriteExt};
    use tokio::net::TcpListener;

    use super::*;

    /// A loopback HTTP server: `/api` answers 302 to `location`, anything
    /// else 200 "body". Records each request's path and whether it carried
    /// an Authorization header.
    async fn server(location: &'static str) -> (String, Arc<Mutex<Vec<(String, bool)>>>) {
        let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
        let base = format!("http://{}", listener.local_addr().unwrap());
        let seen = Arc::new(Mutex::new(Vec::new()));
        let log = Arc::clone(&seen);
        tokio::spawn(async move {
            while let Ok((mut sock, _)) = listener.accept().await {
                let log = Arc::clone(&log);
                tokio::spawn(async move {
                    let mut buf = vec![0u8; 4096];
                    let mut len = 0;
                    while !buf[..len].windows(4).any(|w| w == b"\r\n\r\n") {
                        match sock.read(&mut buf[len..]).await {
                            Ok(0) | Err(_) => return,
                            Ok(n) => len += n,
                        }
                    }
                    let req = String::from_utf8_lossy(&buf[..len]).to_ascii_lowercase();
                    let path = req.split_whitespace().nth(1).unwrap_or("").to_owned();
                    log.lock()
                        .unwrap()
                        .push((path.clone(), req.contains("\r\nauthorization:")));
                    let reply = if path == "/api" {
                        format!(
                            "HTTP/1.1 302 Found\r\nLocation: {location}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
                        )
                    } else {
                        "HTTP/1.1 200 OK\r\nContent-Length: 4\r\nConnection: close\r\n\r\nbody"
                            .to_owned()
                    };
                    let _ = sock.write_all(reply.as_bytes()).await;
                });
            }
        });
        (base, seen)
    }

    #[tokio::test]
    async fn an_authenticated_redirect_is_followed_without_the_secret() {
        let (base, seen) = server("/cdn/model.glb").await;
        let http = ReqwestHttp::new(Duration::from_secs(5), UrlPolicy::new(&base)).unwrap();
        let body = http
            .get_with_header(
                &format!("{base}/api"),
                1024,
                ("Authorization", "Token s3cret"),
            )
            .await
            .unwrap();
        assert_eq!(body, b"body");
        let seen = seen.lock().unwrap().clone();
        assert_eq!(
            seen,
            vec![
                ("/api".to_owned(), true),
                ("/cdn/model.glb".to_owned(), false)
            ],
            "the token went only to the API"
        );
    }

    #[tokio::test]
    async fn an_authenticated_redirect_off_policy_is_refused() {
        let (base, seen) = server("http://evil.test/steal").await;
        let http = ReqwestHttp::new(Duration::from_secs(5), UrlPolicy::new(&base)).unwrap();
        let err = http
            .get_with_header(
                &format!("{base}/api"),
                1024,
                ("Authorization", "Token s3cret"),
            )
            .await
            .unwrap_err();
        assert!(matches!(err, HttpError::Refused { .. }), "{err}");
        assert!(!err.to_string().contains("s3cret"), "{err}");
        assert_eq!(seen.lock().unwrap().len(), 1);
    }

    #[test]
    fn public_policy() {
        let p = UrlPolicy::public_https();
        for ok in [
            "https://kenney.nl/a.zip",
            "https://cdn.example.com:8443/x.glb",
        ] {
            assert!(p.check(ok).is_ok(), "{ok}");
        }
        for bad in [
            "http://kenney.nl/a.zip",
            "https://127.0.0.1/x",
            "https://10.0.0.5/x",
            "https://[::1]/x",
            "https://93.184.216.34/x",
            "https://localhost/x",
            "https://nas.local/x",
            "https://intranet/x",
            "https://router.lan/x",
            "https://user:pw@kenney.nl/x",
            "file:///etc/passwd",
        ] {
            assert!(p.check(bad).is_err(), "{bad}");
        }
        let h = UrlPolicy::hosts(&["api.poly.pizza"]);
        assert!(h.check("https://api.poly.pizza/v1.1/model/x").is_ok());
        assert!(h.check("https://static.poly.pizza/x.glb").is_err());
    }
}
