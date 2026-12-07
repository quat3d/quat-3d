#pragma once

// Undoable asset operations (ROADMAP E2.5, docs/design/asset-db.md §6): each is a
// core::Command for the editor's CommandStack (E1). Every apply() and revert()
// goes through AssetDatabase, so a file and its `.meta` move together and the
// index stays current; a failure leaves the project as it was.
//
//   move / rename   inverse = move back
//   delete          the asset goes to `.quat/trash/<id>/`; inverse = restore (the
//                   same GUIDs come back)
//   duplicate       the copy gets fresh GUIDs; undo trashes it, redo restores
//                   it (so the GUIDs of a redone duplicate are the first ones)
//
// The commands share the database; they hold no other state.

#include <memory>
#include <string>

#include "engine/asset_db/asset_database.hpp"
#include "engine/core/command_stack.hpp"

namespace engine::asset_db {

[[nodiscard]] std::unique_ptr<core::Command> make_move_command(std::shared_ptr<AssetDatabase> db, std::string from,
                                                               std::string to);
[[nodiscard]] std::unique_ptr<core::Command> make_delete_command(std::shared_ptr<AssetDatabase> db, std::string path);
[[nodiscard]] std::unique_ptr<core::Command> make_duplicate_command(std::shared_ptr<AssetDatabase> db, std::string from,
                                                                    std::string to);

// A token for AssetDatabase::trash that no other operation of this process uses.
[[nodiscard]] std::string new_trash_id();

} // namespace engine::asset_db
