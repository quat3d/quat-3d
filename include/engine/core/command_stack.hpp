#pragma once

// CommandStack — undo and redo for any edit (ROADMAP E1.1).
//
// An edit is a `Command`: it knows how to apply itself and how to revert
// itself. The stack applies a command when it is executed, keeps it, and
// reverts and re-applies it on undo and redo. The library has no editor,
// scene or Vulkan dependency, so games use it at runtime (G16) the same way
// the editor and the remote endpoint do.
//
//   * Merging. A slider or gizmo drag produces one edit per frame; a command
//     that returns a `merge_id()` folds a following command of the same
//     type and target into itself, so one undo reverts the whole drag.
//     `seal()` ends a run (mouse release, focus change); an undo, a redo, and
//     the clean state also end it.
//   * Transactions. `begin_transaction` / `end_transaction` (or the RAII
//     `ScopedTransaction`) group several commands into one entry, applied in
//     order and reverted in reverse. They nest; only the outermost makes an
//     entry. `cancel_transaction` reverts what the transaction applied and
//     drops it.
//   * A memory budget. Each command reports `bytes()`; the oldest undo
//     entries are dropped once all entries' bytes pass `max_bytes`, or past
//     `max_entries`, never the newest.
//   * A clean marker. `mark_clean()` records the state a save wrote;
//     `is_clean()` is true whenever the stack is back at that state, through
//     undo and redo, and false once the marked state can no longer be reached
//     (its entry was evicted, or a new edit discarded the redo entries it
//     lay in).
//
// Every operation is fallible and reports it through std::expected: a
// command that fails to apply is not recorded, and a revert or re-apply that
// fails leaves the stack where it was. Single-threaded: call it from the
// thread that owns the data the commands edit.

#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::core {

// Two commands merge only when both have a non-null `type` and the same
// `type` and `target`. `type` identifies the concrete command class (the
// address of a per-class static works), `target` what it edits (an entity
// id, a field id, a hash of both). The stack never downcasts across types.
struct MergeId {
    const void*   type = nullptr;
    std::uint64_t target = 0;

    friend constexpr bool operator==(const MergeId&, const MergeId&) = default;
};

class Command {
public:
    virtual ~Command() = default;

    // Performs the edit. Called when the command is executed and again on
    // every redo, so it must be repeatable. A failure leaves the data as it
    // was.
    [[nodiscard]] virtual std::expected<void, Error> apply() = 0;
    // Undoes apply(), restoring the data apply() found.
    [[nodiscard]] virtual std::expected<void, Error> revert() = 0;
    // What the user sees in "Undo <label>" and the history.
    [[nodiscard]] virtual std::string_view label() const = 0;

    // Bytes the command keeps alive (its captured state), for the budget.
    // The default is a rough size for a command that holds little.
    static constexpr std::size_t k_default_bytes = 128;
    [[nodiscard]] virtual std::size_t bytes() const { return k_default_bytes; }

    // Merging (see MergeId). `absorb` receives the command that was just
    // applied after this one, with the same merge id; afterwards this
    // command's apply() must reach `next`'s end state and its revert() this
    // command's original state. `next` is discarded.
    [[nodiscard]] virtual MergeId merge_id() const { return {}; }
    virtual void absorb(Command& next) { (void)next; }
};

// A command made of two callables, for edits that need no class.
class LambdaCommand final : public Command {
public:
    using Action = std::function<std::expected<void, Error>()>;

    LambdaCommand(std::string label, Action apply, Action revert,
                  std::size_t bytes = k_default_bytes)
        : label_(std::move(label)), apply_(std::move(apply)), revert_(std::move(revert)),
          bytes_(bytes) {}

    [[nodiscard]] std::expected<void, Error> apply() override { return apply_(); }
    [[nodiscard]] std::expected<void, Error> revert() override { return revert_(); }
    [[nodiscard]] std::string_view label() const override { return label_; }
    [[nodiscard]] std::size_t bytes() const override { return bytes_; }

private:
    std::string label_;
    Action      apply_;
    Action      revert_;
    std::size_t bytes_;
};

// Sets a value through `set`: apply() sets `after`, revert() sets `before`.
// Edits of the same `target` (a stable id for the thing edited: an entity
// and field hashed together) merge, keeping the first `before` and the last
// `after`, so a drag is one undo step.
template <typename T>
class ValueEdit final : public Command {
public:
    using Setter = std::function<std::expected<void, Error>(const T&)>;

    ValueEdit(std::string label, std::uint64_t target, T before, T after, Setter set)
        : label_(std::move(label)), target_(target), before_(std::move(before)),
          after_(std::move(after)), set_(std::move(set)) {}

    [[nodiscard]] std::expected<void, Error> apply() override { return set_(after_); }
    [[nodiscard]] std::expected<void, Error> revert() override { return set_(before_); }
    [[nodiscard]] std::string_view label() const override { return label_; }
    [[nodiscard]] std::size_t bytes() const override {
        return sizeof(*this) + label_.capacity();
    }
    [[nodiscard]] MergeId merge_id() const override { return {&type_tag, target_}; }
    // Safe: the stack only passes a command whose merge id has this class's
    // type tag, so `next` is a ValueEdit<T>.
    void absorb(Command& next) override { after_ = static_cast<ValueEdit&>(next).after_; }

private:
    // Non-const on purpose: a const char is a candidate for identical-constant
    // folding (MSVC /OPT:ICF), which would give two instantiations one address.
    static inline char type_tag = 0;

    std::string   label_;
    std::uint64_t target_;
    T             before_;
    T             after_;
    Setter        set_;
};

struct CommandStackOptions {
    // The entries' total bytes() (redo entries included) above which the
    // oldest undo entries are dropped (0: no limit). The newest always stays.
    std::size_t max_bytes = std::size_t{16} * 1024 * 1024;
    // The most undo entries kept (0: no limit).
    std::size_t max_entries = 1000;
};

// One line of CommandStack::history(), oldest first.
struct CommandHistoryEntry {
    std::string label;
    std::size_t bytes = 0;
    bool        applied = true; // false: undone, waiting for a redo
};

class CommandStack {
public:
    explicit CommandStack(CommandStackOptions options = {});
    ~CommandStack();
    // A moved-from stack can only be destroyed or assigned to.
    CommandStack(CommandStack&&) noexcept;
    CommandStack& operator=(CommandStack&&) noexcept;
    CommandStack(const CommandStack&) = delete;
    CommandStack& operator=(const CommandStack&) = delete;

    // Applies `command` and records it, discarding any redo entries. In a
    // transaction it joins the transaction instead. If apply() fails the
    // error is returned and nothing is recorded.
    [[nodiscard]] std::expected<void, Error> execute(std::unique_ptr<Command> command);
    // Records a command whose edit has already happened (a widget wrote the
    // value, the user finished a gizmo drag): everything execute() does
    // except calling apply(). The command's revert() must undo the edit as
    // it stands, and its apply() must redo it.
    [[nodiscard]] std::expected<void, Error> record(std::unique_ptr<Command> command);

    // Reverts the newest applied entry / re-applies the newest undone one.
    // Both fail while a transaction is open or when there is nothing to do,
    // and leave the stack unchanged when the command's own revert or apply
    // fails.
    [[nodiscard]] std::expected<void, Error> undo();
    [[nodiscard]] std::expected<void, Error> redo();

    // The next execute() starts a new entry even if it could merge.
    void seal();

    // Opens a transaction (or nests in the open one, whose label stays: a
    // nested label is ignored). Returns expected for a future failure; today
    // it always succeeds.
    [[nodiscard]] std::expected<void, Error> begin_transaction(std::string label);
    // Closes one level; the outermost makes the entry (an empty transaction
    // makes none, a one-command transaction records that command alone).
    [[nodiscard]] std::expected<void, Error> end_transaction();
    // Reverts what the open transaction applied, and closes it (whatever its
    // nesting depth). If a revert fails the transaction stays open with every
    // edit still applied, and the error is returned.
    [[nodiscard]] std::expected<void, Error> cancel_transaction();
    [[nodiscard]] bool in_transaction() const;

    [[nodiscard]] bool can_undo() const;
    [[nodiscard]] bool can_redo() const;
    // The label of what undo() / redo() would act on ("" when none).
    [[nodiscard]] std::string_view undo_label() const;
    [[nodiscard]] std::string_view redo_label() const;
    [[nodiscard]] std::size_t undo_count() const;
    [[nodiscard]] std::size_t redo_count() const;
    // Bytes of every entry, undo and redo.
    [[nodiscard]] std::size_t bytes() const;
    [[nodiscard]] std::vector<CommandHistoryEntry> history() const;
    // Counts every change to the stack's contents or position, so a UI or
    // the remote endpoint can tell that it changed.
    [[nodiscard]] std::uint64_t version() const;

    // The clean marker. Marking inside an open transaction leaves the stack
    // dirty (the transaction's edits are in no entry yet) until the next mark.
    void mark_clean();
    [[nodiscard]] bool is_clean() const;

    // Drops every entry (fails while a transaction is open). The stack is
    // clean afterwards: call it when a document is loaded or saved.
    [[nodiscard]] std::expected<void, Error> clear();

    void set_options(CommandStackOptions options);
    [[nodiscard]] const CommandStackOptions& options() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Closes a transaction when it goes out of scope (committing it unless
// cancel() was called).
class ScopedTransaction {
public:
    // `ok()` is false when the transaction could not be opened.
    ScopedTransaction(CommandStack& stack, std::string label)
        : stack_(&stack), open_(stack.begin_transaction(std::move(label)).has_value()) {}
    ~ScopedTransaction() {
        if (open_) (void)stack_->end_transaction();
    }
    ScopedTransaction(const ScopedTransaction&) = delete;
    ScopedTransaction& operator=(const ScopedTransaction&) = delete;

    [[nodiscard]] bool ok() const { return open_; }
    // Reverts the transaction's commands and closes it.
    [[nodiscard]] std::expected<void, Error> cancel() {
        if (!open_) return {};
        open_ = false;
        return stack_->cancel_transaction();
    }

private:
    CommandStack* stack_;
    bool          open_;
};

} // namespace engine::core
