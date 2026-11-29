//! Resource subscriptions over the engine event ring (ROADMAP A11.2):
//! legacy `resources/subscribe` on 2025-11-25 and `subscriptions/listen` on
//! 2026-07-28, against a mock engine whose `events.poll` serves a scripted
//! event list.

// The legacy resources/subscribe and unsubscribe are what these tests check.
#![allow(deprecated)]

mod common;

use std::sync::{Arc, Mutex};
use std::time::Duration;

use common::{Action, MockEngine, client_with};
use quat_mcp::{EngineClient, EngineConfig, QuatServer};
use rmcp::model::{
    ProtocolVersion, ResourceUpdatedNotificationParam, ServerNotification, SubscribeRequestParams,
    SubscriptionFilter, UnsubscribeRequestParams,
};
use rmcp::service::{NotificationContext, RunningService};
use rmcp::{ClientHandler, RoleClient, Service, ServiceExt};
use serde_json::{Value, json};

const POLL: Duration = Duration::from_millis(20);

/// The engine's scene event ring, as the mock serves it, with its run id.
#[derive(Clone, Default)]
struct Ring(Arc<Mutex<Vec<Value>>>, Arc<Mutex<String>>);

impl Ring {
    fn push(&self, kind: &str, entity: Option<u64>, name: Option<&str>) {
        let mut events = self.0.lock().unwrap();
        let seq = events.len() + 1;
        events.push(json!({"seq": seq, "kind": kind, "time_s": 0.0,
                           "entity_a": entity, "entity_b": null, "name_a": name}));
    }

    fn handler(&self) -> impl Fn(&str, &Value) -> Action + Send + Sync + 'static {
        let ring = self.clone();
        move |method, params| match method {
            "events.poll" => {
                assert_eq!(
                    params["stream"], "scene",
                    "subscriptions read the scene stream"
                );
                let events = ring.0.lock().unwrap();
                let run = ring.1.lock().unwrap().clone();
                let since = params["since"].as_u64().unwrap_or(0);
                let wanted: Vec<String> = params["kinds"]
                    .as_array()
                    .map(|k| {
                        k.iter()
                            .filter_map(|v| v.as_str().map(str::to_owned))
                            .collect()
                    })
                    .unwrap_or_default();
                assert!(wanted.contains(&"component_changed".to_owned()), "{params}");
                assert!(
                    !wanted.contains(&"contact_added".to_owned()),
                    "scene kinds only"
                );
                let last = events.len() as u64;
                let page: Vec<Value> = events
                    .iter()
                    .filter(|e| e["seq"].as_u64() > Some(since))
                    .cloned()
                    .collect();
                Action::Reply(json!({"events": page, "cursor": last, "more": false,
                                     "dropped": 0, "oldest_seq": 1, "last_seq": last,
                                     "capacity": 8192, "stream": "scene", "run": run}))
            }
            "script.list" => Action::Reply(json!({"running": false, "scripts": []})),
            "shader.list" => Action::Reply(json!({"can_compile": true, "shaders": []})),
            _ => Action::Error(-32601, format!("no method {method}")),
        }
    }
}

/// Records the notifications a legacy client receives.
#[derive(Clone, Default)]
struct Watcher(Arc<Mutex<Vec<String>>>);

impl ClientHandler for Watcher {
    async fn on_resource_updated(
        &self,
        params: ResourceUpdatedNotificationParam,
        _context: NotificationContext<RoleClient>,
    ) {
        self.0.lock().unwrap().push(params.uri);
    }

    async fn on_resource_list_changed(&self, _context: NotificationContext<RoleClient>) {
        self.0.lock().unwrap().push("list".into());
    }
}

impl Watcher {
    fn seen(&self) -> Vec<String> {
        self.0.lock().unwrap().clone()
    }

    async fn wait_for(&self, n: usize) -> Vec<String> {
        for _ in 0..200 {
            if self.seen().len() >= n {
                break;
            }
            tokio::time::sleep(Duration::from_millis(10)).await;
        }
        self.seen()
    }
}

async fn connect<S: Service<RoleClient>>(
    engine: &MockEngine,
    client: S,
    version: ProtocolVersion,
) -> RunningService<RoleClient, S> {
    let mut cfg = EngineConfig::new(engine.addr_string());
    cfg.timeout = Duration::from_secs(5);
    let server = QuatServer::new(Arc::new(EngineClient::new(cfg)), Duration::from_secs(10))
        .with_subscription_poll(POLL);
    let (server_io, client_io) = tokio::io::duplex(1 << 20);
    tokio::spawn(async move {
        let running = server.serve(server_io).await.expect("server starts");
        let _ = running.waiting().await;
    });
    client_with(client, client_io, version).await
}

/// Let the server read the ring once, so later pushes are new to it.
async fn settle() {
    tokio::time::sleep(POLL * 5).await;
}

#[tokio::test]
async fn legacy_subscribe_notifies_and_rate_limits() {
    let ring = Ring::default();
    ring.push("entity_created", Some(1), Some("Old")); // before anyone asked
    let engine = MockEngine::start(None, ring.handler()).await;
    let watcher = Watcher::default();
    let client = connect(&engine, watcher.clone(), ProtocolVersion::V_2025_11_25).await;
    let caps = client
        .peer_info()
        .unwrap()
        .capabilities
        .resources
        .clone()
        .unwrap();
    assert_eq!(caps.subscribe, Some(true));
    assert_eq!(caps.list_changed, Some(true));

    for uri in [
        "quat://entity/3",
        "quat://entity/Tower",
        "quat://scene/summary",
    ] {
        client
            .subscribe(SubscribeRequestParams::new(uri))
            .await
            .expect("subscribe");
    }
    let refused = client
        .subscribe(SubscribeRequestParams::new("quat://docs/scripting"))
        .await
        .expect_err("static resources cannot be subscribed");
    assert!(refused.to_string().contains("never changes"), "{refused}");
    settle().await;
    assert!(
        watcher.seen().is_empty(),
        "history is not replayed: {:?}",
        watcher.seen()
    );

    ring.push("component_changed", Some(3), Some("Box"));
    ring.push("selection_changed", Some(3), None);
    let seen = watcher.wait_for(2).await;
    assert_eq!(seen, ["quat://entity/3", "quat://scene/summary"]);

    // A burst for one entity inside the gap is one more notification.
    for _ in 0..5 {
        ring.push("component_changed", Some(9), Some("Tower"));
    }
    let seen = watcher.wait_for(4).await;
    tokio::time::sleep(Duration::from_millis(100)).await;
    let tower = watcher
        .seen()
        .iter()
        .filter(|u| *u == "quat://entity/Tower")
        .count();
    assert_eq!(tower, 1, "{seen:?}");

    client
        .unsubscribe(UnsubscribeRequestParams::new("quat://entity/3"))
        .await
        .expect("unsubscribe");
    let before = watcher.seen().len();
    ring.push("entity_destroyed", Some(3), None);
    tokio::time::sleep(Duration::from_millis(700)).await;
    let after: Vec<String> = watcher.seen()[before..].to_vec();
    assert!(!after.contains(&"quat://entity/3".to_owned()), "{after:?}");
    assert!(
        after.contains(&"quat://entity/Tower".to_owned()),
        "by-name: {after:?}"
    );
    client.cancel().await.unwrap();
}

/// The next notification of a listen stream, as a URI (or "list").
async fn next_uri(sub: &mut rmcp::service::Subscription) -> String {
    let n = tokio::time::timeout(Duration::from_secs(3), sub.next())
        .await
        .expect("a notification in time")
        .expect("stream open")
        .expect("notification");
    match n {
        ServerNotification::ResourceUpdatedNotification(n) => n.params.uri,
        ServerNotification::ResourceListChangedNotification(_) => "list".to_owned(),
        other => panic!("unexpected {other:?}"),
    }
}

#[tokio::test]
async fn listen_streams_updates_and_list_changes() {
    let ring = Ring::default();
    let engine = MockEngine::start(None, ring.handler()).await;
    let client = connect(&engine, (), ProtocolVersion::V_2026_07_28).await;
    let filter = SubscriptionFilter::builder()
        .resources_list_changed()
        .resource_subscriptions(["quat://entity/7", "quat://script/coin.lua", "quat://nope"])
        .build();
    let mut sub = client.listen(filter).await.expect("listen");
    assert_eq!(
        sub.acknowledged().resource_subscriptions,
        Some(vec![
            "quat://entity/7".to_owned(),
            "quat://script/coin.lua".to_owned()
        ])
    );
    // The stream starts with one update per subscribed URI.
    let mut initial = vec![next_uri(&mut sub).await, next_uri(&mut sub).await];
    initial.sort();
    assert_eq!(initial, ["quat://entity/7", "quat://script/coin.lua"]);
    tokio::time::sleep(Duration::from_millis(600)).await; // past the rate limit

    ring.push("component_changed", Some(7), Some("Lamp"));
    ring.push("script_changed", None, None);
    let mut got = vec![
        next_uri(&mut sub).await,
        next_uri(&mut sub).await,
        next_uri(&mut sub).await,
    ];
    got.sort();
    assert_eq!(got, ["list", "quat://entity/7", "quat://script/coin.lua"]);
    drop(sub);
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn an_engine_restart_refreshes_everything() {
    let ring = Ring::default();
    for i in 0..10 {
        ring.push("entity_created", Some(i), None);
    }
    let engine = MockEngine::start(None, ring.handler()).await;
    let watcher = Watcher::default();
    let client = connect(&engine, watcher.clone(), ProtocolVersion::V_2025_11_25).await;
    client
        .subscribe(SubscribeRequestParams::new("quat://shader/lava"))
        .await
        .expect("subscribe");
    settle().await;
    // A new engine run with more events than the old cursor: only its run
    // id gives the restart away.
    *ring.1.lock().unwrap() = "second-run".into();
    for i in 0..12 {
        ring.push("entity_created", Some(i), None);
    }
    let seen = watcher.wait_for(2).await;
    assert!(seen.contains(&"quat://shader/lava".to_owned()), "{seen:?}");
    assert!(seen.contains(&"list".to_owned()), "{seen:?}");
    client.cancel().await.unwrap();
}

#[tokio::test]
async fn a_change_right_after_subscribing_is_reported() {
    // No settle: the stream position is taken before subscribe returns.
    for v in [ProtocolVersion::V_2025_11_25, ProtocolVersion::V_2026_07_28] {
        let ring = Ring::default();
        ring.push("component_changed", Some(1), Some("Old"));
        let engine = MockEngine::start(None, ring.handler()).await;
        if v.has_initialize() {
            let watcher = Watcher::default();
            let client = connect(&engine, watcher.clone(), v.clone()).await;
            client
                .subscribe(SubscribeRequestParams::new("quat://entity/My Tower"))
                .await
                .expect("subscribe");
            ring.push("component_changed", Some(4), Some("My Tower"));
            let seen = watcher.wait_for(1).await;
            assert_eq!(
                seen,
                ["quat://entity/My Tower"],
                "{v}: as the client wrote it"
            );
            client.cancel().await.unwrap();
        } else {
            let client = connect(&engine, (), v.clone()).await;
            let filter = SubscriptionFilter::builder()
                .resource_subscription("quat://entity/4")
                .build();
            let mut sub = client.listen(filter).await.expect("listen");
            // A change racing the acknowledgment is covered by the stream's
            // initial update; a later one gets its own.
            ring.push("component_changed", Some(4), Some("Lamp"));
            for round in 0..2 {
                let next = tokio::time::timeout(Duration::from_secs(3), sub.next())
                    .await
                    .expect("a notification in time")
                    .expect("stream open")
                    .expect("notification");
                let ServerNotification::ResourceUpdatedNotification(n) = next else {
                    panic!("unexpected {next:?}");
                };
                assert_eq!(n.params.uri, "quat://entity/4", "{v} round {round}");
                ring.push("component_changed", Some(4), Some("Lamp"));
            }
            drop(sub);
            client.cancel().await.unwrap();
        }
    }
}

#[tokio::test]
async fn resubscribing_after_the_poll_task_stopped_loses_nothing() {
    let ring = Ring::default();
    let engine = MockEngine::start(None, ring.handler()).await;
    let watcher = Watcher::default();
    let client = connect(&engine, watcher.clone(), ProtocolVersion::V_2025_11_25).await;
    for round in 0..3 {
        client
            .subscribe(SubscribeRequestParams::new("quat://entity/5"))
            .await
            .expect("subscribe");
        ring.push("component_changed", Some(5), None);
        let seen = watcher.wait_for(round + 1).await;
        assert_eq!(seen.len(), round + 1, "round {round}: {seen:?}");
        client
            .unsubscribe(UnsubscribeRequestParams::new("quat://entity/5"))
            .await
            .expect("unsubscribe");
        // Long enough for the task to see no subscribers and stop, and for
        // the rate limit to pass.
        tokio::time::sleep(Duration::from_millis(600)).await;
    }
    client.cancel().await.unwrap();
}
