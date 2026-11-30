//! An in-memory [`Http`] for the import and adapter tests: no network.
//! Serves fixed bodies by URL (anything else is a 404), records every
//! request with the header it carried, and enforces `max_bytes` like the
//! real client.

use std::collections::HashMap;
use std::sync::Mutex;

use serde_json::Value;

use super::http::{Http, HttpError};

/// One recorded request: the URL and the header name it carried, if any
/// (never the secret value).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Request {
    pub url: String,
    pub header: Option<String>,
}

#[derive(Default)]
pub struct FakeHttp {
    bodies: HashMap<String, Vec<u8>>,
    /// URL → the header (name, value) it must carry, else 401.
    required: HashMap<String, (String, String)>,
    requests: Mutex<Vec<Request>>,
}

#[allow(dead_code, reason = "helpers for the source adapter tests")]
impl FakeHttp {
    pub fn with(mut self, url: &str, body: impl Into<Vec<u8>>) -> Self {
        self.bodies.insert(url.to_owned(), body.into());
        self
    }

    pub fn json(self, url: &str, v: &Value) -> Self {
        self.with(url, v.to_string())
    }

    /// `url` answers 401 unless the request carries `header: value`.
    pub fn requires(mut self, url: &str, header: &str, value: &str) -> Self {
        self.required
            .insert(url.to_owned(), (header.to_owned(), value.to_owned()));
        self
    }

    pub fn requests(&self) -> Vec<Request> {
        self.requests.lock().unwrap().clone()
    }

    pub fn requested(&self, url: &str) -> bool {
        self.requests().iter().any(|r| r.url == url)
    }

    fn serve(
        &self,
        url: &str,
        max_bytes: u64,
        header: Option<(&str, &str)>,
    ) -> Result<Vec<u8>, HttpError> {
        self.requests.lock().unwrap().push(Request {
            url: url.to_owned(),
            header: header.map(|(n, _)| n.to_owned()),
        });
        if let Some((name, value)) = self.required.get(url) {
            let ok = header.is_some_and(|(n, v)| n.eq_ignore_ascii_case(name) && v == value);
            if !ok {
                return Err(HttpError::Status {
                    url: url.to_owned(),
                    status: 401,
                });
            }
        }
        let body = self.bodies.get(url).ok_or_else(|| HttpError::Status {
            url: url.to_owned(),
            status: 404,
        })?;
        if body.len() as u64 > max_bytes {
            return Err(HttpError::TooLarge {
                url: url.to_owned(),
                limit: max_bytes,
            });
        }
        Ok(body.clone())
    }
}

impl Http for FakeHttp {
    async fn get(&self, url: &str, max_bytes: u64) -> Result<Vec<u8>, HttpError> {
        self.serve(url, max_bytes, None)
    }

    async fn get_with_header(
        &self,
        url: &str,
        max_bytes: u64,
        header: (&str, &str),
    ) -> Result<Vec<u8>, HttpError> {
        self.serve(url, max_bytes, Some(header))
    }
}
