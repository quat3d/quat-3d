//! Unit tests of `subscriptions`: what can be subscribed, filter
//! narrowing, and the event -> URI mapping.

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
