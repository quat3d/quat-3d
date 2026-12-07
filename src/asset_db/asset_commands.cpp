#include "engine/asset_db/asset_commands.hpp"

#include <atomic>
#include <filesystem>

#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace {

[[nodiscard]] std::string leaf(const std::string& path) {
    return core::path_to_utf8(core::path_from_utf8(path).filename());
}

[[nodiscard]] std::expected<void, core::Error> drop(const std::expected<std::vector<AssetDatabase::Moved>, core::Error>& r) {
    if (!r) return std::unexpected(r.error());
    return {};
}

class MoveCommand final : public core::Command {
public:
    MoveCommand(std::shared_ptr<AssetDatabase> db, std::string from, std::string to)
        : db_(std::move(db)), from_(std::move(from)), to_(std::move(to)),
          label_((std::filesystem::path(from_).parent_path() == std::filesystem::path(to_).parent_path() ? "Rename " : "Move ") +
                 leaf(from_)) {}
    [[nodiscard]] std::expected<void, core::Error> apply() override { return drop(db_->move(from_, to_)); }
    [[nodiscard]] std::expected<void, core::Error> revert() override { return drop(db_->move(to_, from_)); }
    [[nodiscard]] std::string_view label() const override { return label_; }

private:
    std::shared_ptr<AssetDatabase> db_;
    std::string                    from_;
    std::string                    to_;
    std::string                    label_;
};

class DeleteCommand final : public core::Command {
public:
    DeleteCommand(std::shared_ptr<AssetDatabase> db, std::string path)
        : db_(std::move(db)), path_(std::move(path)), id_(new_trash_id()), label_("Delete " + leaf(path_)) {}
    [[nodiscard]] std::expected<void, core::Error> apply() override { return drop(db_->trash(path_, id_)); }
    [[nodiscard]] std::expected<void, core::Error> revert() override { return drop(db_->restore(path_, id_)); }
    [[nodiscard]] std::string_view label() const override { return label_; }

private:
    std::shared_ptr<AssetDatabase> db_;
    std::string                    path_;
    std::string                    id_;
    std::string                    label_;
};

class DuplicateCommand final : public core::Command {
public:
    DuplicateCommand(std::shared_ptr<AssetDatabase> db, std::string from, std::string to)
        : db_(std::move(db)), from_(std::move(from)), to_(std::move(to)), id_(new_trash_id()), label_("Duplicate " + leaf(from_)) {}
    [[nodiscard]] std::expected<void, core::Error> apply() override {
        if (!made_) { // the first time: copy with fresh GUIDs; a redo brings the same copy back
            auto r = db_->duplicate(from_, to_);
            if (!r) return std::unexpected(r.error());
            made_ = true;
            return {};
        }
        return drop(db_->restore(to_, id_));
    }
    [[nodiscard]] std::expected<void, core::Error> revert() override { return drop(db_->trash(to_, id_)); }
    [[nodiscard]] std::string_view label() const override { return label_; }

private:
    std::shared_ptr<AssetDatabase> db_;
    std::string                    from_;
    std::string                    to_;
    std::string                    id_;
    std::string                    label_;
    bool                           made_ = false;
};

} // namespace

std::string new_trash_id() {
    static std::atomic<std::uint64_t> counter{0};
    return "op" + guid_to_string(random_guid()).substr(0, 12) + "-" + std::to_string(counter.fetch_add(1));
}

std::unique_ptr<core::Command> make_move_command(std::shared_ptr<AssetDatabase> db, std::string from, std::string to) {
    return std::make_unique<MoveCommand>(std::move(db), std::move(from), std::move(to));
}

std::unique_ptr<core::Command> make_delete_command(std::shared_ptr<AssetDatabase> db, std::string path) {
    return std::make_unique<DeleteCommand>(std::move(db), std::move(path));
}

std::unique_ptr<core::Command> make_duplicate_command(std::shared_ptr<AssetDatabase> db, std::string from, std::string to) {
    return std::make_unique<DuplicateCommand>(std::move(db), std::move(from), std::move(to));
}

} // namespace engine::asset_db
