#include "engine/core/command_stack.hpp"

#include <algorithm>

namespace engine::core {

namespace {

[[nodiscard]] std::unexpected<Error> fail(std::string what) {
    return std::unexpected(Error{std::move(what)});
}

// The commands of one transaction, applied in order and reverted in reverse.
// A failure halfway puts back what had been done, so a composite either
// applies or reverts entirely.
class Composite final : public Command {
public:
    explicit Composite(std::string label) : label_(std::move(label)) {}

    void add(std::unique_ptr<Command> child) { children_.push_back(std::move(child)); }
    [[nodiscard]] std::size_t size() const { return children_.size(); }
    [[nodiscard]] std::unique_ptr<Command> take_only() {
        auto only = std::move(children_.front());
        children_.clear();
        return only;
    }

    [[nodiscard]] std::expected<void, Error> apply() override {
        for (std::size_t i = 0; i < children_.size(); ++i) {
            if (auto r = children_[i]->apply(); !r) {
                undo_first(i);
                return r;
            }
        }
        return {};
    }

    [[nodiscard]] std::expected<void, Error> revert() override {
        for (std::size_t i = children_.size(); i-- > 0;) {
            if (auto r = children_[i]->revert(); !r) {
                redo_from(i + 1);
                return r;
            }
        }
        return {};
    }

    // Cancelling a transaction: revert every child it applied.
    [[nodiscard]] std::expected<void, Error> revert_all() { return revert(); }

    [[nodiscard]] std::string_view label() const override { return label_; }
    [[nodiscard]] std::size_t bytes() const override {
        std::size_t total = sizeof(*this) + label_.capacity();
        for (const auto& c : children_) total += c->bytes();
        return total;
    }

private:
    // Children [0, count) were applied: revert them, newest first.
    void undo_first(std::size_t count) {
        for (std::size_t i = count; i-- > 0;) (void)children_[i]->revert();
    }
    // Children [first, size) had been reverted: apply them again, oldest first.
    void redo_from(std::size_t first) {
        for (std::size_t i = first; i < children_.size(); ++i) (void)children_[i]->apply();
    }

    std::string                           label_;
    std::vector<std::unique_ptr<Command>> children_;
};

} // namespace

struct CommandStack::Impl {
    struct Entry {
        std::unique_ptr<Command> command;
        std::size_t              bytes = 0;
    };

    CommandStackOptions options;
    std::deque<Entry>   entries;       // [0, cursor) applied, [cursor, size) undone
    std::size_t         cursor = 0;
    std::size_t         total_bytes = 0;
    std::ptrdiff_t      clean = 0;     // the cursor value of the saved state; -1: unreachable
    bool                sealed = false;
    std::uint64_t       version = 0;

    // The open transaction (null when none) and how deeply it is nested.
    std::unique_ptr<Composite> transaction;
    std::size_t                depth = 0;

    void drop_redo() {
        while (entries.size() > cursor) {
            total_bytes -= entries.back().bytes;
            entries.pop_back();
        }
        if (clean > static_cast<std::ptrdiff_t>(cursor)) clean = -1;
    }

    void evict_oldest() {
        total_bytes -= entries.front().bytes;
        entries.pop_front();
        --cursor;
        // The saved state sat `clean` entries from the start; with one gone
        // it is one closer, or (if it was the state before the evicted entry)
        // out of reach.
        clean = clean >= 1 ? clean - 1 : -1;
    }

    void enforce_budget() {
        while (cursor > 0) {
            const bool too_many = options.max_entries != 0 && cursor > options.max_entries;
            const bool too_big =
                options.max_bytes != 0 && total_bytes > options.max_bytes && cursor > 1;
            if (!too_many && !too_big) break;
            evict_oldest();
        }
    }

    [[nodiscard]] std::expected<void, Error> record(std::unique_ptr<Command> command) {
        // The command has been applied. A new edit ends the redo branch.
        drop_redo();
        if (cursor > 0 && !sealed && clean != static_cast<std::ptrdiff_t>(cursor)) {
            Entry& top = entries[cursor - 1];
            const MergeId id = command->merge_id();
            if (id.type != nullptr && id == top.command->merge_id()) {
                total_bytes -= top.bytes;
                top.command->absorb(*command);
                top.bytes = top.command->bytes();
                total_bytes += top.bytes;
                ++version;
                enforce_budget();
                return {};
            }
        }
        const std::size_t bytes = command->bytes();
        entries.push_back(Entry{std::move(command), bytes});
        total_bytes += bytes;
        ++cursor;
        sealed = false;
        ++version;
        enforce_budget();
        return {};
    }
};

CommandStack::CommandStack(CommandStackOptions options) : impl_(std::make_unique<Impl>()) {
    impl_->options = options;
}
CommandStack::~CommandStack() = default;
CommandStack::CommandStack(CommandStack&&) noexcept = default;
CommandStack& CommandStack::operator=(CommandStack&&) noexcept = default;

std::expected<void, Error> CommandStack::execute(std::unique_ptr<Command> command) {
    if (!command) return fail("cannot execute a null command");
    if (auto r = command->apply(); !r) return r;
    return record(std::move(command));
}

std::expected<void, Error> CommandStack::record(std::unique_ptr<Command> command) {
    Impl& s = *impl_;
    if (!command) return fail("cannot record a null command");
    if (s.transaction) {
        s.transaction->add(std::move(command));
        ++s.version;
        return {};
    }
    return s.record(std::move(command));
}

std::expected<void, Error> CommandStack::undo() {
    Impl& s = *impl_;
    if (s.transaction) return fail("cannot undo while a transaction is open");
    if (s.cursor == 0) return fail("nothing to undo");
    Impl::Entry& e = s.entries[s.cursor - 1];
    if (auto r = e.command->revert(); !r) return r;
    --s.cursor;
    s.sealed = true;
    ++s.version;
    return {};
}

std::expected<void, Error> CommandStack::redo() {
    Impl& s = *impl_;
    if (s.transaction) return fail("cannot redo while a transaction is open");
    if (s.cursor == s.entries.size()) return fail("nothing to redo");
    Impl::Entry& e = s.entries[s.cursor];
    if (auto r = e.command->apply(); !r) return r;
    ++s.cursor;
    s.sealed = true;
    ++s.version;
    return {};
}

void CommandStack::seal() { impl_->sealed = true; }

std::expected<void, Error> CommandStack::begin_transaction(std::string label) {
    Impl& s = *impl_;
    if (!s.transaction) {
        s.transaction = std::make_unique<Composite>(std::move(label));
        s.depth = 0;
    }
    ++s.depth;
    return {};
}

std::expected<void, Error> CommandStack::end_transaction() {
    Impl& s = *impl_;
    if (!s.transaction) return fail("no transaction is open");
    if (--s.depth > 0) return {};
    std::unique_ptr<Composite> done = std::move(s.transaction);
    s.transaction.reset();
    if (done->size() == 0) return {};
    // The commands are already applied: record the group (or its only member)
    // without applying again.
    std::unique_ptr<Command> entry;
    if (done->size() == 1) {
        entry = done->take_only();
    } else {
        entry = std::move(done);
    }
    return s.record(std::move(entry));
}

std::expected<void, Error> CommandStack::cancel_transaction() {
    Impl& s = *impl_;
    if (!s.transaction) return fail("no transaction is open");
    std::unique_ptr<Composite> done = std::move(s.transaction);
    s.transaction.reset();
    s.depth = 0;
    ++s.version;
    return done->revert_all();
}

bool CommandStack::in_transaction() const { return impl_->transaction != nullptr; }

bool CommandStack::can_undo() const { return impl_->cursor > 0 && !impl_->transaction; }
bool CommandStack::can_redo() const {
    return impl_->cursor < impl_->entries.size() && !impl_->transaction;
}

std::string_view CommandStack::undo_label() const {
    const Impl& s = *impl_;
    return s.cursor > 0 ? s.entries[s.cursor - 1].command->label() : std::string_view{};
}

std::string_view CommandStack::redo_label() const {
    const Impl& s = *impl_;
    return s.cursor < s.entries.size() ? s.entries[s.cursor].command->label()
                                       : std::string_view{};
}

std::size_t CommandStack::undo_count() const { return impl_->cursor; }
std::size_t CommandStack::redo_count() const { return impl_->entries.size() - impl_->cursor; }
std::size_t CommandStack::bytes() const { return impl_->total_bytes; }
std::uint64_t CommandStack::version() const { return impl_->version; }

std::vector<CommandHistoryEntry> CommandStack::history() const {
    const Impl& s = *impl_;
    std::vector<CommandHistoryEntry> out;
    out.reserve(s.entries.size());
    for (std::size_t i = 0; i < s.entries.size(); ++i) {
        out.push_back({std::string(s.entries[i].command->label()), s.entries[i].bytes,
                       i < s.cursor});
    }
    return out;
}

void CommandStack::mark_clean() {
    impl_->clean = static_cast<std::ptrdiff_t>(impl_->cursor);
    // The saved state ends a run of merged edits.
    impl_->sealed = true;
    ++impl_->version;
}

bool CommandStack::is_clean() const {
    return impl_->clean == static_cast<std::ptrdiff_t>(impl_->cursor);
}

std::expected<void, Error> CommandStack::clear() {
    Impl& s = *impl_;
    if (s.transaction) return fail("cannot clear while a transaction is open");
    s.entries.clear();
    s.cursor = 0;
    s.total_bytes = 0;
    s.clean = 0;
    s.sealed = false;
    ++s.version;
    return {};
}

void CommandStack::set_options(CommandStackOptions options) {
    impl_->options = options;
    impl_->enforce_budget();
    ++impl_->version;
}

const CommandStackOptions& CommandStack::options() const { return impl_->options; }

} // namespace engine::core
