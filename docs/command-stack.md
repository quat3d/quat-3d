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
