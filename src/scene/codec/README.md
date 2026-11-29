# Codec components

One file per component of the scene's JSON codec
(`include/engine/scene/component_json.hpp`). Scene files, the remote API,
Lua scripts and the editor all read and write components through it.

## Adding a component

Add `src/scene/codec/<name>.cpp`, which defines

```cpp
namespace engine::scene::codec {
std::expected<void, core::Error> register_<name>(ComponentRegistry& registry);
}
```

and registers a `ComponentCodec` whose `name` is `<name>`. The build finds
the file (a `CONFIGURE_DEPENDS` glob) and generates the call to it
(`engine_components.cpp.in`, `cmake/QuatRegistration.cmake`). Do not edit
any other list. The `EngineComponents` tests check that every file in this
directory registers the component it is named after.

Shared helpers are in `src/scene/component_json_internal.hpp`, for example
`field_codec<T>`, `merge<T>`, colour, range and path readers, and physics
invalidation. Larger field codecs that other code also uses stay in their
own files and are called from here, for example `particle_json.cpp`,
`weather_json.cpp` and `world_clock_json.cpp`.

## Play/Stop and Duplicate

The editor's Play/Stop snapshot and its Duplicate copy every registered
component through the codec's `snapshot` and `duplicate` hooks
(`include/engine/scene/scene_snapshot.hpp`). There is no list of
components to keep in step, and the registry refuses a codec without both.

- `typed_codec<T>` (and `field_codec<T>`, which uses it) fills them by
  copying `T`. Pass `CopyResets<T>` for state a copy must not keep:
  `snapshot` for what belongs to the play session (an audio source's
  sound), `duplicate` for handles a copy must not share (a rigid body's
  body). Each reset runs on the copy, never on the live component.
- A codec that owns more types than `T`, such as a resolved runtime part,
  adds them with `add_copy_hooks<U>(codec, resets)`. Examples are
  `instanced_mesh` (`InstancedMeshParts`) and `dynamic_mesh`
  (`DynamicMeshRuntime`).
- Caches that systems rebuild, such as `SplineCache`, are not copied.

## Canonical order

`ComponentCodec::order` sets the order in which scene files, scripts and
listings visit components, and `ComponentCodec::after` names the components
this one must come after: those its `apply` reads or refers to (a scatter
after its instanced mesh, a rigid body after its collider, a joint after the
body). Both are declared in the component's own file; there is no table to
edit.

- Engine components use values from 100 up to 9999, each its own. Pick an
  unused value that sorts after everything you list in `after`.
- The registry refuses an order that contradicts an `after`, either way round
  (`ComponentRegistry::add`). `EngineComponents.OrderMeetsEveryConstraint`
  also checks that the values are distinct and that `transform` comes first.
- To see the current order, list `scene.components` over the remote API, or
  iterate `component_infos()`.

Game components (G17.1) default to `ComponentCodec::k_default_order`, which
comes after every engine component.
