# Undo and redo: `core::CommandStack`

`engine/core/command_stack.hpp` (ROADMAP E1) is the engine's undo stack. It
has no editor, scene or Vulkan dependency, so the editor, the remote
endpoint and a game at runtime use the same one. It is part of the SDK's
stable API.

## Commands

An edit is a `Command`: `apply()` performs it (and runs again on every redo),
`revert()` undoes it, `label()` names it for "Undo <label>". A command keeps
what it needs to do both, and reports `bytes()` for the memory budget.
`LambdaCommand` builds one from two callables, and `ValueEdit<T>` sets a value
through a setter (apply sets the new value, revert the old one).

```cpp
core::CommandStack stack;
stack.execute(std::make_unique<core::ValueEdit<float>>(
    "Set intensity", /*target*/ entity_field_id, old_value, new_value,
    [&](const float& v) -> std::expected<void, core::Error> {
        light.intensity = v;
        return {};
    }));
stack.undo();   // intensity is old_value again
stack.redo();
```

`record(command)` is `execute` without the `apply()`: it records an edit that
has already happened (a widget wrote the value, a gizmo drag finished), whose
`revert()` undoes it as it stands. The editor records through it.

Everything returns `std::expected`: a command whose `apply()` fails is not
recorded, and an undo or redo whose command fails leaves the stack where it
was.

## Merging a drag

A command that returns a `MergeId` (the address of a per-class static as
`type`, and a `target` for what it edits) merges with the next command of the
same type and target: the first keeps its original state and takes the last
end state (`absorb`). A slider drag or a gizmo drag executes one command per
frame and is one undo step. Call `seal()` when the drag ends (mouse release,
focus lost). An undo, a redo and the saved state also end a run. The stack
compares merge ids and never downcasts across types.

## Transactions

`begin_transaction("Move group")` ... `end_transaction()` (or the RAII
`ScopedTransaction`) make everything executed in between one entry: applied in
order, reverted in reverse, and applied or reverted entirely (a failure halfway
puts back what was done). Transactions nest; only the outermost makes an entry,
an empty one makes none and a one-command one records that command.
`cancel_transaction()` reverts what it applied and drops it. While one is
open, undo, redo and clear are refused.

## Budget and the clean marker

`CommandStackOptions` bounds the undo entries by bytes (16 MiB) and by count
(1000); the oldest are dropped, the newest stays. `mark_clean()` records the
state a save wrote and `is_clean()` follows it through undo and redo: true at
that state, false when it can no longer be reached (its entry was evicted, or a
new edit discarded the redo entries it lay in).

`history()` lists every entry (label, bytes, applied or undone), and
`version()` counts changes, for a UI or the remote endpoint to tell that the
stack moved. The stack is single-threaded.

## The editor (E1.2)

`EditorShell` owns an `EditHistory` (`include/engine/scene/edit_history.hpp`), which
owns the stack and turns editor actions into commands from
`engine/scene/entity_edit.hpp`:

- **Property edits** are `make_entity_edit` commands: one entity's name and
  writable codec components as JSON before and after, pruned to the
  components that changed, applied through the component codecs. The shell
  wraps everything its panels draw: it captures the selected entity before
  (only on a frame where input is active) and after, and records the edit
  if they differ. That one scope covers every inspector field, the gizmo,
  adding and removing a component, a rename, and any panel that writes the
  selected entity. The merge target is the widget that holds the mouse or
  keyboard (or the gizmo), so a drag is one step.
- **Structural edits** (create, duplicate, delete, re-parent) are
  `make_scene_edit` commands: the whole scene before and after as exact
  `SceneSnapshot`s, restored with `restore_scene`. Entity ids come back
  unchanged, so the selection and later commands stay valid. They cost the
  scene's size; the stack's budget evicts them accordingly.
  Undoing or redoing one restores the whole scene (`restore_scene`: every
  entity is destroyed and rebuilt, so physics bodies and audio sources are
  recreated and `scene_loaded` fires), which also reverts anything changed
  since that is not in the history: the Renderer, weather and season panels,
  edits to entities other than the selected one, and (until E1.3) remote
  edits. A structural command that restores only the affected entities is the
  longer-term fix.
- The dirty marker clears when the save is written (the application reports
  it), not when it is requested: a failed write stays dirty.
- Nothing is recorded while the scene plays. A scene load or swap the editor
  did not make (a remote `scene.load`) clears the history, since the entities
  it names are gone; Play / Stop swaps and the editor's own restores do not.

## Remote edits (E1.3)

The application owns one `scene::EditHistory`; the editor and the remote
endpoint record into it, so `edit.undo` takes back what the person did and the
person's Ctrl+Z takes back what a model did. `RpcServer::set_call_filter`
wraps every synchronous method; `src/remote/world/edit_history_commands.cpp`
holds the policy table: `scene.update` / `remove_components` are property
edits (one entity before and after), `scene.create` / `destroy` /
`set_parent` / `duplicate` / `clear` are structural (scene snapshots) and
`scene.batch` is one structural step whose inner calls record nothing
(`EditHistory::SuppressScope`). A method joins the table only when everything
it changes lives in the scene's entities and components. A scene too large to
snapshot (20 000 entities) is edited but forgets the history rather than
leaving it stale.

Methods outside the table (`material.set`, `physics.set`, `terrain.set`, ...)
change the scene without recording, so a later structural undo restores the
whole scene and reverts them silently; #652 tracks restoring only the
affected subtree. A call that fails after partly changing the scene is not
recorded either.
