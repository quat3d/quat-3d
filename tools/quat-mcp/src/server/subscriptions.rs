//! Resource subscriptions over the engine event ring (ROADMAP A11.2).
//!
//! Clients subscribe to `quat://` resources — legacy `resources/subscribe`
//! (protocol 2025-11-25 and older) or a `subscriptions/listen` stream
//! (2026-07-28). While anyone is subscribed, one task tails the engine's
//! scene events (`events.poll`, kinds [`EventKind::SCENE`]) and turns them
//! into `notifications/resources/updated` for the subscribed URIs and
//! `notifications/resources/list_changed` when scripts or shaders change
//! (the resource list names them).
//!
//! Rate limited: each URI is notified at most once per [`MIN_GAP`]; changes
//! in between are coalesced into one notification when the gap has passed.
//! When the engine restarts or events were dropped, every subscribed URI is
//! notified, since anything may have changed.

use std::collections::{BTreeMap, BTreeSet};
use std::sync::{Arc, Mutex, PoisonError};
use std::time::{Duration, Instant};

use rmcp::model::{ResourceUpdatedNotificationParam, SubscriptionFilter};
use rmcp::service::{RoleServer, SubscriptionSink};
use rmcp::{ErrorData, Peer};
use serde::Deserialize;
use serde_json::json;
use tokio::task::JoinHandle;

use super::resources::{self, ENTITY_PREFIX, SCRIPT_PREFIX, SHADER_PREFIX};
use super::{SCENE_SUMMARY_URI, SCRIPTING_REFERENCE_URI};
use crate::client::EngineClient;
use crate::params::EventKind;

/// How often the engine's events are read while anyone is subscribed.
pub const POLL_INTERVAL: Duration = Duration::from_millis(250);
/// Shortest time between two notifications for one URI.
pub const MIN_GAP: Duration = Duration::from_millis(500);
/// Events read per `events.poll` call.
const POLL_MAX: u32 = 500;
/// Key of the list-changed notification in the rate limiter.
const LIST_KEY: &str = "\u{0}list";

impl std::fmt::Debug for Subscriptions {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Subscriptions")
            .field("poll", &self.poll)
            .field("state", &self.state)
            .finish_non_exhaustive()
    }
}

/// Where a subscriber's notifications go.
#[derive(Debug, Clone)]
enum Sink {
    /// The session of a legacy `resources/subscribe`.
    Peer(Peer<RoleServer>),
    /// A `subscriptions/listen` stream.
    Listen(SubscriptionSink),
}

#[derive(Debug)]
struct Subscriber {
    sink: Sink,
    /// Normalised URI (see `resources::normalize_uri`) -> the URI as the
    /// client wrote it, which its notifications must carry.
    uris: BTreeMap<String, String>,
    list_changed: bool,
}

/// Where the scene stream was read up to.
#[derive(Debug, Clone, PartialEq, Eq)]
struct Cursor {
    seq: u64,
    /// The ring's run id: a different one means the engine restarted.
    run: Option<String>,
}

/// Which subscriber an id names.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
enum Key {
    /// The one legacy subscriber (the stdio session).
    Legacy,
    /// One listen stream.
    Listen(u64),
}

#[derive(Debug, Default)]
struct State {
    subscribers: BTreeMap<Key, Subscriber>,
    next_listen: u64,
    task: Option<JoinHandle<()>>,
    /// Where the scene stream was read up to; `None` until the engine
    /// answered once.
    cursor: Option<Cursor>,
    pending: BTreeSet<String>,
    last_sent: BTreeMap<String, Instant>,
}

/// The subscriptions of one server.
pub struct Subscriptions {
    engine: Arc<EngineClient>,
    poll: Duration,
    state: Mutex<State>,
}

/// One page of `events.poll`, the fields subscriptions need.
#[derive(Debug, Deserialize)]
struct Page {
    #[serde(default)]
    events: Vec<SceneEvent>,
    cursor: u64,
    #[serde(default)]
    more: bool,
    #[serde(default)]
    dropped: u64,
    last_seq: u64,
    #[serde(default)]
    run: Option<String>,
}

#[derive(Debug, Deserialize)]
struct SceneEvent {
    kind: String,
    #[serde(default)]
    entity_a: Option<u64>,
    #[serde(default)]
    name_a: Option<String>,
}

/// Whether `uri` can be subscribed to.
#[must_use]
pub fn subscribable(uri: &str) -> bool {
    uri == SCENE_SUMMARY_URI
        || [ENTITY_PREFIX, SCRIPT_PREFIX, SHADER_PREFIX]
            .iter()
            .any(|p| uri.strip_prefix(p).is_some_and(|rest| !rest.is_empty()))
}

impl Subscriptions {
    #[must_use]
    pub fn new(engine: Arc<EngineClient>, poll: Duration) -> Self {
        Self {
            engine,
            poll,
            state: Mutex::new(State::default()),
        }
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, State> {
        self.state.lock().unwrap_or_else(PoisonError::into_inner)
    }

    /// Legacy `resources/subscribe`. Returns once the stream position is
    /// taken, so a change made right after it is reported. (While the engine
    /// is not reachable the position is taken on its first answer.)
    ///
    /// # Errors
    /// `uri` names nothing that changes.
    pub async fn subscribe(
        self: &Arc<Self>,
        uri: &str,
        peer: Peer<RoleServer>,
    ) -> Result<(), ErrorData> {
        check(uri)?;
        self.take_cursor().await;
        let mut state = self.lock();
        let entry = state.subscribers.entry(Key::Legacy).or_insert(Subscriber {
            sink: Sink::Peer(peer.clone()),
            uris: BTreeMap::new(),
            list_changed: true,
        });
        entry.sink = Sink::Peer(peer);
        entry
            .uris
            .insert(resources::normalize_uri(uri), uri.to_owned());
        self.ensure_task(&mut state);
        Ok(())
    }

    /// Legacy `resources/unsubscribe`.
    pub fn unsubscribe(&self, uri: &str) {
        let mut state = self.lock();
        if let Some(s) = state.subscribers.get_mut(&Key::Legacy) {
            s.uris.remove(&resources::normalize_uri(uri));
            if s.uris.is_empty() {
                state.subscribers.remove(&Key::Legacy);
            }
        }
    }

    /// Take the scene stream's position now, unless one is held.
    async fn take_cursor(&self) {
        if self.lock().cursor.is_some() {
            return;
        }
        let params = json!({"stream": "scene", "since": 0, "max": 1, "kinds": EventKind::SCENE});
        let Ok(reply) = self.engine.call("events.poll", Some(params)).await else {
            return;
        };
        if let Ok(page) = serde_json::from_value::<Page>(reply) {
            let mut state = self.lock();
            state.cursor.get_or_insert(Cursor {
                seq: page.last_seq,
                run: page.run,
            });
        }
    }

    /// The part of a `subscriptions/listen` request this server serves.
    #[must_use]
    pub fn accept(requested: &SubscriptionFilter) -> SubscriptionFilter {
        let mut accepted = SubscriptionFilter::new();
        accepted.resources_list_changed = requested.resources_list_changed.filter(|b| *b);
        accepted.resource_subscriptions = requested
            .resource_subscriptions
            .as_ref()
            .map(|uris| {
                uris.iter()
                    .filter(|u| subscribable(u))
                    .cloned()
                    .collect::<Vec<_>>()
            })
            .filter(|uris| !uris.is_empty());
        accepted
    }

    /// Register a listen stream; returns the key to drop it with.
    ///
    /// rmcp acknowledges a `subscriptions/listen` before this runs, so a
    /// change can land between the acknowledgment and the registration. The
    /// stream therefore starts with one update for each subscribed URI
    /// (rate limited like the rest): a spurious update costs the client one
    /// re-read, a lost one would leave it stale.
    fn listen(self: &Arc<Self>, accepted: &SubscriptionFilter, sink: SubscriptionSink) -> Key {
        let mut state = self.lock();
        let key = Key::Listen(state.next_listen);
        state.next_listen += 1;
        let initial: Vec<String> = accepted
            .resource_subscriptions
            .iter()
            .flatten()
            .map(|u| resources::normalize_uri(u))
            .collect();
        state.pending.extend(initial);
        state.subscribers.insert(
            key,
            Subscriber {
                sink: Sink::Listen(sink),
                uris: accepted
                    .resource_subscriptions
                    .iter()
                    .flatten()
                    .map(|u| (resources::normalize_uri(u), u.clone()))
                    .collect(),
                list_changed: accepted.resources_list_changed == Some(true),
            },
        );
        self.ensure_task(&mut state);
        key
    }

    /// Serve one `subscriptions/listen` stream until the client cancels it.
    pub async fn serve_listen(self: &Arc<Self>, context: rmcp::service::SubscriptionContext) {
        self.take_cursor().await;
        let key = self.listen(context.accepted(), context.sink().clone());
        context.cancelled().await;
        self.lock().subscribers.remove(&key);
    }

    /// Start the poll task unless it runs.
    fn ensure_task(self: &Arc<Self>, state: &mut State) {
        if state.task.as_ref().is_some_and(|t| !t.is_finished()) {
            return;
        }
        let this = Arc::clone(self);
        state.task = Some(tokio::spawn(async move { this.run().await }));
    }

    async fn run(self: Arc<Self>) {
        loop {
            tokio::time::sleep(self.poll).await;
            if self.lock().subscribers.is_empty() {
                // The next subscription starts a new task and a new cursor.
                let mut state = self.lock();
                if state.subscribers.is_empty() {
                    state.cursor = None;
                    state.pending.clear();
                    return;
                }
            }
            self.read_events().await;
            self.send_due().await;
        }
    }

    /// Read every new scene event into `pending`.
    async fn read_events(&self) {
        loop {
            let since = self.lock().cursor.clone();
            let params = json!({
                "stream": "scene",
                "since": since.as_ref().map_or(0, |c| c.seq),
                "max": POLL_MAX,
                "kinds": EventKind::SCENE,
            });
            let Ok(reply) = self.engine.call("events.poll", Some(params)).await else {
                return; // engine not running: try again next tick
            };
            let Ok(page) = serde_json::from_value::<Page>(reply) else {
                tracing::warn!("events.poll returned an unexpected reply");
                return;
            };
            let mut state = self.lock();
            match since {
                // First read: start after what happened before anyone asked.
                None => {
                    state.cursor = Some(Cursor {
                        seq: page.last_seq,
                        run: page.run,
                    });
                    return;
                }
                // The engine restarted (another ring run; or, from an engine
                // without run ids, sequence numbers that start over) or events
                // were lost: anything may have changed.
                Some(c)
                    if c.run.is_some() && page.run.is_some() && c.run != page.run
                        || c.seq > page.last_seq
                        || page.dropped > 0 =>
                {
                    let all = everything(&state);
                    state.pending.extend(all);
                    state.cursor = Some(Cursor {
                        seq: page.last_seq,
                        run: page.run,
                    });
                    return;
                }
                Some(_) => {}
            }
            let subscribed = subscribed(&state);
            for event in &page.events {
                state.pending.extend(affected(&subscribed, event));
            }
            state.cursor = Some(Cursor {
                seq: page.cursor,
                run: page.run,
            });
            if !page.more {
                return;
            }
        }
    }

    /// Send the pending notifications whose gap has passed.
    async fn send_due(&self) {
        let (due, targets) = {
            let mut state = self.lock();
            let now = Instant::now();
            let due: Vec<String> = state
                .pending
                .iter()
                .filter(|u| state.last_sent.get(*u).is_none_or(|t| now - *t >= MIN_GAP))
                .cloned()
                .collect();
            for uri in &due {
                state.pending.remove(uri);
                state.last_sent.insert(uri.clone(), now);
            }
            state.last_sent.retain(|_, t| now - *t < MIN_GAP * 4);
            let targets: Vec<(Key, Sink, BTreeMap<String, String>, bool)> = state
                .subscribers
                .iter()
                .map(|(k, s)| (*k, s.sink.clone(), s.uris.clone(), s.list_changed))
                .collect();
            (due, targets)
        };
        if due.is_empty() {
            return;
        }
        let mut gone = Vec::new();
        for (key, sink, uris, list_changed) in targets {
            for uri in &due {
                let ok = if uri == LIST_KEY {
                    !list_changed || notify_list_changed(&sink).await
                } else {
                    // Notified with the URI as the client wrote it.
                    match uris.get(uri) {
                        Some(original) => notify_updated(&sink, original).await,
                        None => true,
                    }
                };
                if !ok {
                    gone.push(key);
                    break;
                }
            }
        }
        if !gone.is_empty() {
            let mut state = self.lock();
            for key in gone {
                state.subscribers.remove(&key);
            }
        }
    }
}

fn check(uri: &str) -> Result<(), ErrorData> {
    if subscribable(uri) {
        return Ok(());
    }
    let why = if uri == SCRIPTING_REFERENCE_URI || uri.starts_with(crate::skills::SCHEME) {
        "it never changes while the server runs"
    } else {
        "it is not a quat-mcp resource"
    };
    Err(ErrorData::invalid_params(
        format!(
            "cannot subscribe to `{uri}`: {why}; subscribable: {SCENE_SUMMARY_URI}, \
             {ENTITY_PREFIX}<id or name>, {SCRIPT_PREFIX}<path>, {SHADER_PREFIX}<name>"
        ),
        None,
    ))
}

/// Every URI someone subscribed to.
fn subscribed(state: &State) -> BTreeSet<String> {
    state
        .subscribers
        .values()
        .flat_map(|s| s.uris.keys().cloned())
        .collect()
}

/// Every subscribed URI, plus the resource list.
fn everything(state: &State) -> BTreeSet<String> {
    let mut all = subscribed(state);
    all.insert(LIST_KEY.to_owned());
    all
}

/// The `subscribed` URIs (and the list key) an event changes.
fn affected(subscribed: &BTreeSet<String>, event: &SceneEvent) -> BTreeSet<String> {
    let with_prefix = |prefix: &str| -> BTreeSet<String> {
        subscribed
            .iter()
            .filter(|u| u.starts_with(prefix))
            .cloned()
            .collect()
    };
    let mut out = BTreeSet::new();
    match event.kind.as_str() {
        "entity_created" | "entity_destroyed" | "component_changed" => {
            out.insert(SCENE_SUMMARY_URI.to_owned());
            if let Some(id) = event.entity_a {
                out.insert(resources::entity_uri(id));
            }
            match &event.name_a {
                Some(name) => {
                    out.insert(resources::entity_name_uri(name));
                }
                // A destroyed entity has no name left: any by-name
                // subscription may have named it.
                None if event.kind == "entity_destroyed" => {
                    out.extend(
                        with_prefix(ENTITY_PREFIX)
                            .into_iter()
                            .filter(|u| u[ENTITY_PREFIX.len()..].parse::<u64>().is_err()),
                    );
                }
                None => {}
            }
        }
        "scene_changed" | "scene_loaded" => {
            out.insert(SCENE_SUMMARY_URI.to_owned());
            out.extend(with_prefix(ENTITY_PREFIX));
        }
        "script_changed" => {
            out.extend(with_prefix(SCRIPT_PREFIX));
            out.insert(LIST_KEY.to_owned());
        }
        "shader_changed" => {
            out.extend(with_prefix(SHADER_PREFIX));
            out.insert(LIST_KEY.to_owned());
        }
        // selection_changed: no resource shows the selection.
        _ => {}
    }
    out.retain(|u| u == LIST_KEY || subscribed.contains(u));
    out
}

async fn notify_updated(sink: &Sink, uri: &str) -> bool {
    match sink {
        Sink::Peer(peer) => peer
            .notify_resource_updated(ResourceUpdatedNotificationParam::new(uri))
            .await
            .is_ok(),
        Sink::Listen(sink) => sink.notify_resource_updated(uri).await.is_ok(),
    }
}

async fn notify_list_changed(sink: &Sink) -> bool {
    match sink {
        Sink::Peer(peer) => peer.notify_resource_list_changed().await.is_ok(),
        Sink::Listen(sink) => sink.notify_resource_list_changed().await.is_ok(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn event(kind: &str, id: Option<u64>, name: Option<&str>) -> SceneEvent {
        SceneEvent {
            kind: kind.to_owned(),
            entity_a: id,
            name_a: name.map(str::to_owned),
        }
    }

    #[test]
    fn only_changing_resources_are_subscribable() {
        assert!(subscribable("quat://scene/summary"));
        assert!(subscribable("quat://entity/3"));
        assert!(subscribable("quat://script/ai/patrol.lua"));
        assert!(subscribable("quat://shader/lava"));
        assert!(!subscribable("quat://entity/"));
        assert!(!subscribable("quat://docs/scripting"));
        assert!(!subscribable("skill://build-level/SKILL.md"));
        let e = check("quat://docs/scripting").unwrap_err();
        assert!(e.message.contains("never changes"), "{}", e.message);
    }

    #[test]
    fn listen_filters_are_narrowed_to_what_changes() {
        let requested = SubscriptionFilter::builder()
            .resources_list_changed()
            .tools_list_changed()
            .resource_subscriptions(["quat://entity/1", "quat://docs/scripting"])
            .build();
        let accepted = Subscriptions::accept(&requested);
        assert_eq!(accepted.resources_list_changed, Some(true));
        assert_eq!(accepted.tools_list_changed, None);
        assert_eq!(
            accepted.resource_subscriptions,
            Some(vec!["quat://entity/1".to_owned()])
        );
        let none = Subscriptions::accept(&SubscriptionFilter::new());
        assert_eq!(none, SubscriptionFilter::new());
    }

    #[test]
    fn events_map_to_resources_by_id_and_name() {
        let state: BTreeSet<String> = [
            "quat://entity/3",
            "quat://entity/Tower",
            "quat://scene/summary",
            "quat://script/a.lua",
        ]
        .into_iter()
        .map(str::to_owned)
        .collect();
        let got = affected(&state, &event("component_changed", Some(3), Some("Box")));
        assert_eq!(
            got,
            BTreeSet::from(["quat://entity/3".into(), "quat://scene/summary".into()])
        );
        let got = affected(&state, &event("component_changed", Some(9), Some("Tower")));
        assert!(got.contains("quat://entity/Tower"));
        let got = affected(&state, &event("entity_destroyed", Some(9), None));
        assert!(
            got.contains("quat://entity/Tower"),
            "names may have gone with it"
        );
        assert!(!got.contains("quat://entity/3"));
        let got = affected(&state, &event("scene_loaded", None, None));
        assert!(got.contains("quat://entity/3") && got.contains("quat://entity/Tower"));
        let got = affected(&state, &event("script_changed", None, None));
        assert_eq!(
            got,
            BTreeSet::from(["quat://script/a.lua".into(), LIST_KEY.into()])
        );
        assert!(affected(&state, &event("selection_changed", Some(3), None)).is_empty());
    }
}
