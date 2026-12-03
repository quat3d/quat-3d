// A glTF's external buffer and image files stay inside their confinement
// root (#363): the glTF's own folder by default, the project root when the
// caller passes it. `..` escapes, absolute URIs, symlinks pointing out and
// percent-encoded escapes are refused with the index and the URI in the
// message (file:// URIs are never opened); files inside load as before, and
// data: URIs are untouched.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <variant>

#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>
#include <gtest/gtest.h>

#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "scene/gltf/gltf_io.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace gd = engine::scene::gltf_detail;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// A glTF with one 4-byte buffer named by `uri` (and an image named by
// `image_uri` when given).
std::string gltf_with(const std::string& uri, const std::string& image_uri = "") {
    std::string out = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4,"uri":")" + uri +
                      R"("}])";
    if (!image_uri.empty()) out += R"(,"images":[{"uri":")" + image_uri + R"("}])";
    return out + "}";
}

class GltfExternalUri : public ::testing::Test {
protected:
    void SetUp() override {
        fs::create_directories(project.path() / "models" / "crate");
        fs::create_directories(project.path() / "shared");
        write(project.path() / "models" / "crate" / "crate.bin");
        write(project.path() / "models" / "crate" / "crate.png");
        write(project.path() / "shared" / "shared.bin");
        write(outside.path() / "secret.bin");
    }

    static void write(const fs::path& file) { std::ofstream(file, std::ios::binary) << "abcd"; }

    // Parses models/crate/crate.gltf holding `text`, confined to `uri_root`.
    std::expected<fastgltf::Asset, engine::core::Error> parse(const std::string& text,
                                                              const fs::path& uri_root = {}) {
        const fs::path dir = project.path() / "models" / "crate";
        std::ofstream(dir / "crate.gltf") << text;
        auto data = fastgltf::GltfDataBuffer::FromPath(dir / "crate.gltf");
        EXPECT_EQ(data.error(), fastgltf::Error::None);
        return gd::parse_gltf(data.get(), dir, nullptr, uri_root);
    }

    std::string outside_rel() const {
        // models/crate -> project -> its parent, where `outside` lives.
        return "../../../" + engine::core::path_to_generic_utf8(outside.path().filename()) +
               "/secret.bin";
    }

    quat::test::TempDir project{"gltf-uri"};
    quat::test::TempDir outside{"gltf-uri-out"};
};

TEST_F(GltfExternalUri, FilesNextToTheGltfLoad) {
    auto asset = parse(gltf_with("crate.bin", "crate.png"));
    ASSERT_OK(asset);
    const auto* buffer = std::get_if<fastgltf::sources::Array>(&asset->buffers[0].data);
    ASSERT_NE(buffer, nullptr);
    EXPECT_EQ(buffer->bytes.size(), 4U);
    EXPECT_NE(std::get_if<fastgltf::sources::Array>(&asset->images[0].data), nullptr);
    // data: URIs never touch the file system.
    EXPECT_OK(parse(gltf_with("data:application/octet-stream;base64,AAAAAA==")));
}

TEST_F(GltfExternalUri, EscapesAreRefused) {
    auto out = parse(gltf_with(outside_rel()));
    ASSERT_ERR(out);
    EXPECT_TRUE(contains(out.error().message, "glTF buffers[0] uri '" + outside_rel() + "'"))
        << out.error().message;
    EXPECT_TRUE(contains(out.error().message, "must lie inside")) << out.error().message;
    // Percent-encoded dots decode to the same escape.
    std::string encoded = outside_rel();
    encoded.replace(0, 2, "%2E%2E");
    EXPECT_ERR(parse(gltf_with(encoded)));
    // Absolute URIs, plain or file://.
    const std::string abs = engine::core::path_to_generic_utf8(outside.path() / "secret.bin");
    auto absolute = parse(gltf_with(abs));
    ASSERT_ERR(absolute);
    EXPECT_TRUE(contains(absolute.error().message, "absolute")) << absolute.error().message;
    // fastgltf 0.9 reads file:///<path> as a host, not a local path: such a
    // URI is never opened (it stays unloaded and fails where it is read).
    auto file_uri =
        parse(gltf_with("file://" + (abs.starts_with("/") ? "" : std::string("/")) + abs));
    if (file_uri) {
        EXPECT_EQ(std::get_if<fastgltf::sources::Array>(&file_uri->buffers[0].data), nullptr)
            << "a file:// URI outside the root was read";
    }
    // A drive-letter path (fastgltf reads "C:" as a URI scheme) on any OS.
    auto drive = parse(gltf_with("C:/outside/secret.bin"));
    ASSERT_ERR(drive);
    EXPECT_TRUE(contains(drive.error().message, "absolute")) << drive.error().message;
    // Images are confined the same way.
    auto image = parse(gltf_with("crate.bin", outside_rel()));
    ASSERT_ERR(image);
    EXPECT_TRUE(contains(image.error().message, "glTF images[0]")) << image.error().message;
    // A missing file inside the root names itself.
    auto missing = parse(gltf_with("nope.bin"));
    ASSERT_ERR(missing);
    EXPECT_TRUE(contains(missing.error().message, "no such file")) << missing.error().message;
}

TEST_F(GltfExternalUri, TheProjectRootWidensTheRootButNotPastIt) {
    // Shared files elsewhere in the project: refused by default (the glTF's
    // own folder), loaded when the project root is the confinement root.
    EXPECT_ERR(parse(gltf_with("../../shared/shared.bin")));
    EXPECT_OK(parse(gltf_with("../../shared/shared.bin"), project.path()));
    EXPECT_ERR(parse(gltf_with(outside_rel()), project.path()));
}

TEST_F(GltfExternalUri, TheEnclosingGameProjectIsTheDefaultRoot) {
    // Outside a project the default is the glTF's own folder, and the error
    // says so and how to widen it.
    auto narrow = parse(gltf_with("../../shared/shared.bin"));
    ASSERT_ERR(narrow);
    EXPECT_TRUE(contains(narrow.error().message, "own folder")) << narrow.error().message;
    EXPECT_TRUE(contains(narrow.error().message, "--asset-root")) << narrow.error().message;
    // Inside a game project (game.json above the glTF), the project is.
    std::ofstream(project.path() / "game.json") << "{}";
    EXPECT_OK(parse(gltf_with("../../shared/shared.bin")));
    auto out = parse(gltf_with(outside_rel()));
    ASSERT_ERR(out);
    EXPECT_TRUE(contains(out.error().message, "game.json")) << out.error().message;
}

// QUAT_GLTF: a model the operator names outside the project (a sample-models
// checkout) still loads its own sibling files: root_if_inside() gives no
// project root, so the default rule (its own folder) applies.
TEST_F(GltfExternalUri, AnOperatorModelOutsideTheProjectLoadsItsOwnFiles) {
    write(outside.path() / "model.bin");
    const fs::path gltf = outside.path() / "model.gltf";
    std::ofstream(gltf) << gltf_with("model.bin");
    const fs::path root = engine::core::root_if_inside(project.path(), gltf);
    EXPECT_TRUE(root.empty());
    auto data = fastgltf::GltfDataBuffer::FromPath(gltf);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    EXPECT_OK(gd::parse_gltf(data.get(), outside.path(), nullptr, root));
    // Inside the project it is the project root (siblings anywhere in it).
    EXPECT_EQ(engine::core::root_if_inside(project.path(),
                                           project.path() / "models" / "crate" / "crate.gltf"),
              project.path());
}

TEST_F(GltfExternalUri, SymlinksPointingOutAreRefused) {
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "models" / "crate" / "link", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    auto out = parse(gltf_with("link/secret.bin"), project.path());
    ASSERT_ERR(out);
    EXPECT_TRUE(contains(out.error().message, "escapes the project root")) << out.error().message;
}

// #385: `shared` is a real directory when the URI is confined and a symlink
// out of the project when the file is opened. The read walks from the root,
// so it is refused instead of loading the outside file.
struct SwapToOutside {
    fs::path dir;
    fs::path target;
    bool     done = false;
};

void swap_dir(void* user, std::size_t step) {
    auto& s = *static_cast<SwapToOutside*>(user);
    if (s.done || step != 0) return;
    s.done = true;
    std::error_code ec;
    fs::rename(s.dir, fs::path(s.dir) += "_old", ec);
    if (!ec) fs::create_directory_symlink(s.target, s.dir, ec);
}

TEST_F(GltfExternalUri, DirectorySwappedForALinkMidReadIsRefused) {
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(project.path() / "probe");
    std::ofstream(outside.path() / "shared.bin", std::ios::binary) << "SECR";

    SwapToOutside swap{project.path() / "shared", outside.path()};
    engine::core::detail::set_confine_step_hook(&swap_dir, &swap);
    auto out = parse(gltf_with("../../shared/shared.bin"), project.path());
    engine::core::detail::set_confine_step_hook(nullptr, nullptr);
    ASSERT_TRUE(swap.done);
    ASSERT_ERR(out);
}

TEST_F(GltfExternalUri, GltfFileItselfIsReadThroughTheRoot) {
    const fs::path dir = project.path() / "models" / "crate";
    std::ofstream(dir / "crate.gltf") << gltf_with("crate.bin");
    auto inside = gd::read_gltf_file(dir / "crate.gltf", project.path());
    ASSERT_OK(inside);
    EXPECT_OK(gd::parse_gltf(*inside, dir, nullptr, project.path()));

    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(project.path() / "probe");
    std::ofstream(outside.path() / "crate.gltf") << gltf_with("secret.bin");
    SwapToOutside swap{project.path() / "models", outside.path()};
    engine::core::detail::set_confine_step_hook(&swap_dir, &swap);
    auto swapped = gd::read_gltf_file(dir / "crate.gltf", project.path());
    engine::core::detail::set_confine_step_hook(nullptr, nullptr);
    ASSERT_TRUE(swap.done);
    EXPECT_ERR(swapped);
}

} // namespace
