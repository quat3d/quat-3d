// Multithreaded KTX2 / Basis Universal encoding (#361). libktx runs the Basis
// encoder on a basisu::job_pool that it creates and destroys inside every
// ktxTexture2_CompressBasisEx call. basisu 1.16 (KTX-Software 4.4.2) set the
// pool's kill flag outside its mutex, so a worker that had just found the
// flag clear but had not yet blocked on the condition variable missed the
// shutdown notify, and the encode waited forever in the join. The `ktx`
// overlay port backports the upstream fix (basis_universal 2c67126, the flag
// set under the mutex). The stress test encodes many short images, each
// building and tearing down a pool, so a regression can hang it and the
// per-test watchdog names it. The window is a few instructions wide, so the
// test is a probabilistic guard (on Linux the unpatched pool hung about once
// per 80 000 such encodes; Windows hit it in ordinary cooks); the verbatim
// pool, outside libktx, hangs within a few thousand cycles.
//
// The encoded bytes must not depend on the thread count either. Basis split
// UASTC RDO into min(4, pool threads) jobs and, above 262 144 unique training
// vectors, its ETC1S codebooks into min(hardware threads, 8, pool threads)
// jobs, so machines with different core counts cooked different files. The
// overlay port's 0009 patch fixes both splits at 4 jobs (the bytes a 4-core
// machine already produced).

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/cook/gltf_cooker.hpp"

namespace {

namespace asset = engine::asset;
namespace cook = engine::cook;

// Smooth gradients with a ring, like real albedo; `seed` varies the content.
std::vector<std::byte> test_image(std::uint32_t size, std::uint32_t seed) {
    std::vector<std::byte> px(static_cast<std::size_t>(size) * size * 4);
    const float phase = static_cast<float>(seed) * 0.37F;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const float fx = static_cast<float>(x) / static_cast<float>(size);
            const float fy = static_cast<float>(y) / static_cast<float>(size);
            const float ring =
                0.5F + 0.5F * std::sin(10.0F * std::hypot(fx - 0.5F, fy - 0.5F) + phase);
            const std::uint8_t c[4] = {static_cast<std::uint8_t>(255.0F * fx),
                                       static_cast<std::uint8_t>(255.0F * fy),
                                       static_cast<std::uint8_t>(255.0F * ring), 255};
            std::memcpy(&px[(static_cast<std::size_t>(y) * size + x) * 4], c, 4);
        }
    }
    return px;
}

cook::TextureCookOptions options(cook::BasisCodec codec, std::uint32_t threads) {
    cook::TextureCookOptions o;
    o.color_codec = codec;
    o.normal_codec = codec;
    o.threads = threads;
    return o;
}

// Each encode creates a job pool, runs its jobs and destroys it right away:
// the shutdown race window opens once per encode. Several encodes at once,
// each with more pool threads than cores, keep workers being preempted
// around the wait, which is where the wakeup was lost.
TEST(Ktx2EncodeThreads, ShortMultithreadedEncodesAlwaysFinish) {
    constexpr std::uint32_t k_size = 8;
    constexpr int           k_encoders = 4;
    constexpr int           k_encodes_each = 1000;
    constexpr std::uint32_t k_pool_threads = 8;
    const std::vector<std::byte> img = test_image(k_size, 0);
    const auto encode = [&](int i) {
        const cook::BasisCodec codec =
            (i % 2 == 0) ? cook::BasisCodec::etc1s : cook::BasisCodec::uastc;
        return cook::encode_ktx2(img, k_size, k_size, asset::TextureRole::color,
                                 asset::TextureColorSpace::srgb, options(codec, k_pool_threads));
    };
    // libktx initialises the encoder behind an unguarded static flag; the
    // first encode runs alone (as the cooker's do).
    const auto first = encode(0);
    ASSERT_TRUE(first.has_value()) << first.error().message;

    std::atomic<int> failures{0};
    std::string      first_error;
    std::atomic_flag error_taken = ATOMIC_FLAG_INIT;
    std::vector<std::thread> encoders;
    encoders.reserve(k_encoders);
    for (int e = 0; e < k_encoders; ++e) {
        encoders.emplace_back([&] {
            for (int i = 0; i < k_encodes_each; ++i) {
                const auto out = encode(i);
                if (out.has_value() && !out->empty()) continue;
                failures.fetch_add(1);
                if (!out.has_value() && !error_taken.test_and_set()) first_error = out.error().message;
            }
        });
    }
    for (std::thread& t : encoders) t.join();
    EXPECT_EQ(failures.load(), 0) << first_error;
}

// Small textures: UASTC RDO is split into jobs at any size, so 64x64 covers
// it; ETC1S stays below the codebook split here.
TEST(Ktx2EncodeThreads, OutputDoesNotDependOnTheThreadCount) {
    constexpr std::uint32_t k_size = 64;
    for (const cook::BasisCodec codec : {cook::BasisCodec::etc1s, cook::BasisCodec::uastc}) {
        for (const asset::TextureRole role :
             {asset::TextureRole::color, asset::TextureRole::normal}) {
            const std::vector<std::byte> img = test_image(k_size, 7);
            const auto one = cook::encode_ktx2(img, k_size, k_size, role,
                                               asset::TextureColorSpace::srgb, options(codec, 1));
            ASSERT_TRUE(one.has_value()) << one.error().message;
            for (const std::uint32_t threads : {2U, 3U, 4U, 9U}) {
                const auto many =
                    cook::encode_ktx2(img, k_size, k_size, role, asset::TextureColorSpace::srgb,
                                      options(codec, threads));
                ASSERT_TRUE(many.has_value()) << many.error().message;
                EXPECT_EQ(*one, *many) << "codec " << static_cast<int>(codec) << ", role "
                                       << static_cast<int>(role) << ", " << threads
                                       << " threads";
            }
        }
    }
}

// Large ETC1S: noise at 2064x2064 (266 256 blocks, nearly all distinct) is just
// above the 262 144-vector threshold where Basis splits codebook creation.
// Unpatched, 2 and 8 threads gave different bytes on any machine with more
// than two cores. Two encodes of this size take about 25 s on 4 cores; no
// smaller image reaches the split.
TEST(Ktx2EncodeThreads, LargeEtc1sCodebooksDoNotDependOnTheThreadCount) {
    constexpr std::uint32_t k_size = 2064;
    std::vector<std::byte> img(static_cast<std::size_t>(k_size) * k_size * 4);
    std::uint32_t state = 12345;
    for (std::size_t i = 0; i < img.size(); ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        img[i] = (i % 4 == 3) ? std::byte{255} : static_cast<std::byte>(state >> 24);
    }
    const auto encode = [&](std::uint32_t threads) {
        cook::TextureCookOptions o = options(cook::BasisCodec::etc1s, threads);
        o.mipmaps = false;
        return cook::encode_ktx2(img, k_size, k_size, asset::TextureRole::color,
                                 asset::TextureColorSpace::srgb, o);
    };
    const auto two = encode(2);
    ASSERT_TRUE(two.has_value()) << two.error().message;
    const auto eight = encode(8);
    ASSERT_TRUE(eight.has_value()) << eight.error().message;
    EXPECT_TRUE(*two == *eight) << "2 and 8 encoder threads gave different ETC1S bytes";
}

} // namespace
