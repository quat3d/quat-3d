// E1.1: core::CommandStack — apply / revert, drag merging, transactions, the
// memory budget, the clean marker and redo truncation. CPU only.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/command_stack.hpp"

namespace {

using engine::core::Command;
using engine::core::CommandStack;
using engine::core::CommandStackOptions;
using engine::core::Error;
using engine::core::LambdaCommand;
using engine::core::ScopedTransaction;
using engine::core::ValueEdit;

// A document of integers the commands edit, with an operation log.
struct Doc {
    int                      value = 0;
    std::vector<std::string> log;
};

std::unique_ptr<Command> add(Doc& doc, int delta, std::string label = "add") {
    return std::make_unique<LambdaCommand>(
        std::move(label),
        [&doc, delta]() -> std::expected<void, Error> {
            doc.value += delta;
            doc.log.push_back("+" + std::to_string(delta));
            return {};
        },
        [&doc, delta]() -> std::expected<void, Error> {
            doc.value -= delta;
            doc.log.push_back("-" + std::to_string(delta));
            return {};
        });
}

std::unique_ptr<Command> set_value(Doc& doc, std::uint64_t target, int before, int after) {
    return std::make_unique<ValueEdit<int>>(
        "set value", target, before, after, [&doc](const int& v) -> std::expected<void, Error> {
            doc.value = v;
            return {};
        });
}

// A command whose apply and revert can be made to fail.
struct Flaky {
    bool fail_apply = false;
    bool fail_revert = false;
};

std::unique_ptr<Command> flaky(Doc& doc, Flaky& f, int delta) {
    return std::make_unique<LambdaCommand>(
        "flaky",
        [&doc, &f, delta]() -> std::expected<void, Error> {
            if (f.fail_apply) return std::unexpected(Error{"apply refused"});
            doc.value += delta;
            return {};
        },
        [&doc, &f, delta]() -> std::expected<void, Error> {
            if (f.fail_revert) return std::unexpected(Error{"revert refused"});
            doc.value -= delta;
            return {};
        });
}

TEST(CommandStack, ExecuteUndoRedoRoundTrips) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 5, "five")).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 3, "three")).has_value());
    EXPECT_EQ(doc.value, 8);
    EXPECT_EQ(stack.undo_label(), "three");
    EXPECT_TRUE(stack.can_undo());
    EXPECT_FALSE(stack.can_redo());

    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 5);
    EXPECT_EQ(stack.redo_label(), "three");
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
    EXPECT_FALSE(stack.can_undo());

    ASSERT_TRUE(stack.redo().has_value());
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 8);
    EXPECT_FALSE(stack.can_redo());
}

TEST(CommandStack, NothingToUndoOrRedoIsAnError) {
    CommandStack stack;
    const auto u = stack.undo();
    ASSERT_FALSE(u.has_value());
    EXPECT_EQ(u.error().message, "nothing to undo");
    const auto r = stack.redo();
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().message, "nothing to redo");
    EXPECT_EQ(stack.undo_label(), "");
    EXPECT_EQ(stack.redo_label(), "");
}

TEST(CommandStack, ANullCommandIsRefused) {
    CommandStack stack;
    EXPECT_FALSE(stack.execute(nullptr).has_value());
    EXPECT_EQ(stack.undo_count(), 0U);
}

TEST(CommandStack, RecordKeepsAnEditThatAlreadyHappened) {
    Doc doc;
    CommandStack stack;
    doc.value = 7; // the edit was made by the caller
    doc.log.clear();
    ASSERT_TRUE(stack.record(add(doc, 7, "seven")).has_value());
    EXPECT_EQ(doc.value, 7);
    EXPECT_TRUE(doc.log.empty()) << "record never applies";
    EXPECT_EQ(stack.undo_label(), "seven");
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 7);
    EXPECT_FALSE(stack.record(nullptr).has_value());
}

TEST(CommandStack, RecordMergesLikeExecuteAndJoinsATransaction) {
    Doc doc;
    CommandStack stack;
    doc.value = 1; // the first drag step already happened
    ASSERT_TRUE(stack.record(set_value(doc, 3, 0, 1)).has_value());
    doc.value = 2;
    ASSERT_TRUE(stack.record(set_value(doc, 3, 1, 2)).has_value());
    EXPECT_EQ(stack.undo_count(), 1U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);

    ASSERT_TRUE(stack.redo().has_value());
    ASSERT_TRUE(stack.begin_transaction("group").has_value());
    doc.value += 10;
    ASSERT_TRUE(stack.record(add(doc, 10, "ten")).has_value());
    doc.value += 100;
    ASSERT_TRUE(stack.record(add(doc, 100, "hundred")).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_EQ(stack.undo_count(), 2U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 2);
}

TEST(CommandStack, AFailedApplyIsNotRecorded) {
    Doc doc;
    Flaky f{.fail_apply = true};
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    const std::uint64_t before = stack.version();
    const auto r = stack.execute(flaky(doc, f, 10));
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().message, "apply refused");
    EXPECT_EQ(doc.value, 1);
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.version(), before);
}

TEST(CommandStack, AFailedRevertLeavesTheStackWhereItWas) {
    Doc doc;
    Flaky f;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(flaky(doc, f, 4)).has_value());
    f.fail_revert = true;
    const auto r = stack.undo();
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().message, "revert refused");
    EXPECT_EQ(doc.value, 4);
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.redo_count(), 0U);
    f.fail_revert = false;
    EXPECT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
}

TEST(CommandStack, AFailedRedoLeavesTheStackWhereItWas) {
    Doc doc;
    Flaky f;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(flaky(doc, f, 4)).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    f.fail_apply = true;
    EXPECT_FALSE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 0);
    EXPECT_EQ(stack.redo_count(), 1U);
    f.fail_apply = false;
    EXPECT_TRUE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 4);
}

TEST(CommandStack, ANewEditDiscardsTheRedoEntries) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1, "one")).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 2, "two")).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 4, "four")).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(stack.redo_count(), 2U);

    ASSERT_TRUE(stack.execute(add(doc, 100, "hundred")).has_value());
    EXPECT_EQ(doc.value, 101);
    EXPECT_EQ(stack.redo_count(), 0U);
    EXPECT_FALSE(stack.can_redo());
    EXPECT_EQ(stack.undo_count(), 2U);
    const auto h = stack.history();
    ASSERT_EQ(h.size(), 2U);
    EXPECT_EQ(h[0].label, "one");
    EXPECT_EQ(h[1].label, "hundred");
}

TEST(CommandStack, HistoryListsAppliedAndUndoneEntries) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1, "a")).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1, "b")).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1, "c")).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    const auto h = stack.history();
    ASSERT_EQ(h.size(), 3U);
    EXPECT_TRUE(h[0].applied);
    EXPECT_TRUE(h[1].applied);
    EXPECT_FALSE(h[2].applied);
    EXPECT_EQ(h[2].label, "c");
    EXPECT_GT(h[2].bytes, 0U);
}

TEST(CommandStack, VersionCountsEveryChange) {
    Doc doc;
    CommandStack stack;
    std::uint64_t v = stack.version();
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    EXPECT_GT(stack.version(), v);
    v = stack.version();
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_GT(stack.version(), v);
    v = stack.version();
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_GT(stack.version(), v);
    v = stack.version();
    EXPECT_FALSE(stack.redo().has_value()); // refused: nothing changed
    EXPECT_EQ(stack.version(), v);
}

// ---- merging -----------------------------------------------------------------------

TEST(CommandStackMerge, ADragIsOneUndoStep) {
    Doc doc;
    CommandStack stack;
    int at = 0;
    for (int next : {1, 2, 3, 4, 5}) {
        ASSERT_TRUE(stack.execute(set_value(doc, 7, at, next)).has_value());
        at = next;
    }
    EXPECT_EQ(doc.value, 5);
    EXPECT_EQ(stack.undo_count(), 1U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0) << "one undo reverts the whole drag";
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 5);
}

TEST(CommandStackMerge, DifferentTargetsDoNotMerge) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 0, 1)).has_value());
    ASSERT_TRUE(stack.execute(set_value(doc, 2, 1, 2)).has_value());
    EXPECT_EQ(stack.undo_count(), 2U);
}

TEST(CommandStackMerge, DifferentTypesWithTheSameTargetDoNotMerge) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 0, 1)).has_value());
    // A ValueEdit<float> on the same target id: another type, no merge, and
    // no cross-type downcast.
    ASSERT_TRUE(stack
                    .execute(std::make_unique<ValueEdit<float>>(
                        "float", 1, 0.0F, 1.0F,
                        [](const float&) -> std::expected<void, Error> { return {}; }))
                    .has_value());
    EXPECT_EQ(stack.undo_count(), 2U);
}

TEST(CommandStackMerge, SealEndsARun) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 0, 1)).has_value());
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 1, 2)).has_value());
    stack.seal();
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 2, 3)).has_value());
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 3, 4)).has_value());
    EXPECT_EQ(stack.undo_count(), 2U);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 2);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
}

TEST(CommandStackMerge, AnUndoEndsARun) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 0, 1)).has_value());
    ASSERT_TRUE(stack.execute(set_value(doc, 2, 0, 10)).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.redo().has_value());
    // The edit after a redo is a new step, not a merge into the redone one.
    ASSERT_TRUE(stack.execute(set_value(doc, 2, 10, 11)).has_value());
    EXPECT_EQ(stack.undo_count(), 3U);
}

TEST(CommandStackMerge, TheSavedStateIsNotMergedInto) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 0, 1)).has_value());
    stack.mark_clean();
    ASSERT_TRUE(stack.execute(set_value(doc, 1, 1, 2)).has_value());
    EXPECT_EQ(stack.undo_count(), 2U) << "merging would change the saved state";
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_TRUE(stack.is_clean());
    EXPECT_EQ(doc.value, 1);
}

// A command that grows when merged: the stack re-reads its size.
struct Growing final : Command {
    static constexpr char tag = 0;
    std::size_t           size = 100;

    std::expected<void, Error> apply() override { return {}; }
    std::expected<void, Error> revert() override { return {}; }
    std::string_view           label() const override { return "growing"; }
    std::size_t                bytes() const override { return size; }
    engine::core::MergeId      merge_id() const override { return {&tag, 1}; }
    void                       absorb(Command& next) override { size += static_cast<Growing&>(next).size; }
};

TEST(CommandStackMerge, TheMergedEntryIsReSized) {
    CommandStack stack;
    ASSERT_TRUE(stack.execute(std::make_unique<Growing>()).has_value());
    ASSERT_TRUE(stack.execute(std::make_unique<Growing>()).has_value());
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.bytes(), 200U);
}

// ---- transactions ------------------------------------------------------------------

TEST(CommandStackTransaction, GroupsCommandsIntoOneEntry) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("move group").has_value());
    EXPECT_TRUE(stack.in_transaction());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 10)).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 100)).has_value());
    EXPECT_EQ(doc.value, 111);
    EXPECT_EQ(stack.undo_count(), 0U) << "nothing is recorded until the transaction ends";
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_FALSE(stack.in_transaction());
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.undo_label(), "move group");

    doc.log.clear();
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
    EXPECT_EQ(doc.log, (std::vector<std::string>{"-100", "-10", "-1"})) << "reverted in reverse";
    doc.log.clear();
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 111);
    EXPECT_EQ(doc.log, (std::vector<std::string>{"+1", "+10", "+100"})) << "re-applied in order";
}

TEST(CommandStackTransaction, NestedTransactionsMakeOneEntry) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("outer").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.begin_transaction("inner").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 2)).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_TRUE(stack.in_transaction()) << "the outer one is still open";
    ASSERT_TRUE(stack.execute(add(doc, 4)).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.undo_label(), "outer");
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
}

TEST(CommandStackTransaction, AnEmptyOneMakesNoEntryAndAOneCommandOneIsThatCommand) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("nothing").has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_EQ(stack.undo_count(), 0U);

    ASSERT_TRUE(stack.begin_transaction("group").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1, "only")).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_EQ(stack.undo_label(), "only");
}

TEST(CommandStackTransaction, UndoRedoAndClearAreRefusedWhileOpen) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.begin_transaction("t").has_value());
    EXPECT_FALSE(stack.undo().has_value());
    EXPECT_FALSE(stack.redo().has_value());
    EXPECT_FALSE(stack.clear().has_value());
    EXPECT_FALSE(stack.can_undo());
    EXPECT_FALSE(stack.can_redo());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_TRUE(stack.can_redo());
}

TEST(CommandStackTransaction, CancelRevertsWhatItApplied) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1000, "before")).has_value());
    ASSERT_TRUE(stack.begin_transaction("drag").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 2)).has_value());
    ASSERT_TRUE(stack.cancel_transaction().has_value());
    EXPECT_EQ(doc.value, 1000);
    EXPECT_FALSE(stack.in_transaction());
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_FALSE(stack.cancel_transaction().has_value()) << "none is open";
    EXPECT_FALSE(stack.end_transaction().has_value());
}

TEST(CommandStackTransaction, ACancelWhoseRevertFailsKeepsTheTransactionOpen) {
    Doc doc;
    Flaky f;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("drag").has_value());
    ASSERT_TRUE(stack.execute(flaky(doc, f, 5)).has_value());
    f.fail_revert = true;
    EXPECT_FALSE(stack.cancel_transaction().has_value());
    EXPECT_TRUE(stack.in_transaction());
    EXPECT_EQ(doc.value, 5) << "the edit is still applied";
    f.fail_revert = false;
    EXPECT_TRUE(stack.cancel_transaction().has_value());
    EXPECT_EQ(doc.value, 0);
    EXPECT_FALSE(stack.in_transaction());
}

TEST(CommandStackTransaction, MarkingCleanInsideOneStaysDirty) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("drag").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    stack.mark_clean();
    EXPECT_FALSE(stack.is_clean());
    ASSERT_TRUE(stack.cancel_transaction().has_value());
    EXPECT_FALSE(stack.is_clean()) << "the data no longer matches what was saved";
    stack.mark_clean();
    EXPECT_TRUE(stack.is_clean());
}

TEST(CommandStackTransaction, ACommandThatFailsInsideDoesNotJoin) {
    Doc doc;
    Flaky f{.fail_apply = true};
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("t").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    EXPECT_FALSE(stack.execute(flaky(doc, f, 50)).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    EXPECT_EQ(doc.value, 1);
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 0);
}

TEST(CommandStackTransaction, AGroupThatFailsToRedoPutsBackWhatItDid) {
    Doc doc;
    Flaky f;
    CommandStack stack;
    ASSERT_TRUE(stack.begin_transaction("group").has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.execute(flaky(doc, f, 10)).has_value());
    ASSERT_TRUE(stack.end_transaction().has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_EQ(doc.value, 0);
    f.fail_apply = true; // the second member refuses
    EXPECT_FALSE(stack.redo().has_value());
    EXPECT_EQ(doc.value, 0) << "the first member was reverted again";
    EXPECT_EQ(stack.redo_count(), 1U);
}

TEST(CommandStackTransaction, AScopedTransactionCommitsOrCancels) {
    Doc doc;
    CommandStack stack;
    {
        ScopedTransaction t(stack, "scoped");
        ASSERT_TRUE(t.ok());
        ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
        ASSERT_TRUE(stack.execute(add(doc, 2)).has_value());
    }
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_FALSE(stack.in_transaction());
    {
        ScopedTransaction t(stack, "cancelled");
        ASSERT_TRUE(stack.execute(add(doc, 100)).has_value());
        ASSERT_TRUE(t.cancel().has_value());
    }
    EXPECT_EQ(doc.value, 3);
    EXPECT_EQ(stack.undo_count(), 1U);
    EXPECT_FALSE(stack.in_transaction());
}

// ---- budget ------------------------------------------------------------------------

std::unique_ptr<Command> sized(Doc& doc, std::size_t bytes, std::string label) {
    return std::make_unique<LambdaCommand>(
        std::move(label), [&doc]() -> std::expected<void, Error> { ++doc.value; return {}; },
        [&doc]() -> std::expected<void, Error> { --doc.value; return {}; }, bytes);
}

TEST(CommandStackBudget, TheOldestEntriesAreDroppedPastTheByteBudget) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 1000, .max_entries = 0});
    for (int i = 0; i < 5; ++i) {
        ASSERT_TRUE(stack.execute(sized(doc, 400, "e" + std::to_string(i))).has_value());
    }
    EXPECT_EQ(stack.undo_count(), 2U) << "two 400-byte entries fit in 1000";
    EXPECT_LE(stack.bytes(), 1000U);
    const auto h = stack.history();
    ASSERT_EQ(h.size(), 2U);
    EXPECT_EQ(h[0].label, "e3");
    EXPECT_EQ(h[1].label, "e4");
    EXPECT_EQ(doc.value, 5) << "dropping an entry never touches the data";
}

TEST(CommandStackBudget, TheNewestEntryAlwaysStays) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 100, .max_entries = 0});
    ASSERT_TRUE(stack.execute(sized(doc, 5000, "huge")).has_value());
    EXPECT_EQ(stack.undo_count(), 1U);
    ASSERT_TRUE(stack.undo().has_value());
}

TEST(CommandStackBudget, TheEntryCountIsBoundedToo) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 0, .max_entries = 3});
    for (int i = 0; i < 10; ++i) ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    EXPECT_EQ(stack.undo_count(), 3U);
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(stack.undo().has_value());
    EXPECT_EQ(doc.value, 7);
    EXPECT_FALSE(stack.undo().has_value());
}

TEST(CommandStackBudget, LoweringTheBudgetEvicts) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 0, .max_entries = 0});
    for (int i = 0; i < 6; ++i) ASSERT_TRUE(stack.execute(sized(doc, 100, "e")).has_value());
    EXPECT_EQ(stack.undo_count(), 6U);
    stack.set_options(CommandStackOptions{.max_bytes = 250, .max_entries = 0});
    EXPECT_EQ(stack.undo_count(), 2U);
    EXPECT_EQ(stack.options().max_bytes, 250U);
}

TEST(CommandStackBudget, EvictingTheEntriesAfterTheSavedStateKeepsItReachable) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 0, .max_entries = 2});
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    stack.mark_clean(); // saved after entry 1
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value()); // evicts entry 1
    EXPECT_FALSE(stack.is_clean());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_TRUE(stack.is_clean()) << "the saved state is the base of what is left";
    EXPECT_EQ(doc.value, 1);
}

TEST(CommandStackBudget, EvictingTheEntryAfterTheSavedStateLosesIt) {
    Doc doc;
    CommandStack stack(CommandStackOptions{.max_bytes = 0, .max_entries = 2});
    // The saved state is the initial one, before every entry.
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FALSE(stack.is_clean()) << "undoing cannot reach the state before the evicted entry";
}

// ---- the clean marker --------------------------------------------------------------

TEST(CommandStackClean, ANewStackIsClean) {
    CommandStack stack;
    EXPECT_TRUE(stack.is_clean());
}

TEST(CommandStackClean, FollowsUndoAndRedoBackToTheSavedState) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    EXPECT_FALSE(stack.is_clean());
    stack.mark_clean();
    EXPECT_TRUE(stack.is_clean());
    ASSERT_TRUE(stack.execute(add(doc, 2)).has_value());
    EXPECT_FALSE(stack.is_clean());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_TRUE(stack.is_clean());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FALSE(stack.is_clean());
    ASSERT_TRUE(stack.redo().has_value());
    EXPECT_TRUE(stack.is_clean());
}

TEST(CommandStackClean, AnEditAfterUndoingPastTheSavedStateMakesItUnreachable) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.execute(add(doc, 2)).has_value());
    stack.mark_clean(); // saved after two entries
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.undo().has_value());
    ASSERT_TRUE(stack.execute(add(doc, 9)).has_value()); // drops the redo entries
    EXPECT_FALSE(stack.is_clean());
    ASSERT_TRUE(stack.undo().has_value());
    EXPECT_FALSE(stack.is_clean()) << "the saved state's entries were discarded";
    stack.mark_clean();
    EXPECT_TRUE(stack.is_clean());
}

TEST(CommandStackClean, ClearLeavesTheStackClean) {
    Doc doc;
    CommandStack stack;
    ASSERT_TRUE(stack.execute(add(doc, 1)).has_value());
    ASSERT_TRUE(stack.clear().has_value());
    EXPECT_EQ(stack.undo_count(), 0U);
    EXPECT_EQ(stack.bytes(), 0U);
    EXPECT_TRUE(stack.is_clean());
    EXPECT_FALSE(stack.can_undo());
}

TEST(CommandStack, IsMovable) {
    Doc doc;
    CommandStack a;
    ASSERT_TRUE(a.execute(add(doc, 1)).has_value());
    CommandStack b(std::move(a));
    EXPECT_EQ(b.undo_count(), 1U);
    ASSERT_TRUE(b.undo().has_value());
    EXPECT_EQ(doc.value, 0);
}

} // namespace
