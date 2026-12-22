// ==========================================================================================================================================================================================================================================═
// Shader cache tests — bounded LRU eviction, source interning and explicit release
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/backend/backend.h"
#include "pml/backend/registry.h"

#ifdef PML_USE_SKIA

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

TEST(ShaderCache, ReusesCompiledHandleForIdenticalSource) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    const std::string src =
        "half4 main(float2 p) { return half4(1.0, 0.0, 0.0, 1.0); }";
    auto h1 = backend->compile_shader(src);
    ASSERT_TRUE(h1.has_value()) << h1.error().message;
    auto h2 = backend->compile_shader(src);
    ASSERT_TRUE(h2.has_value()) << h2.error().message;
    EXPECT_EQ(*h1, *h2);
}

TEST(ShaderCache, EvictsLeastRecentlyUsedWhenCapacityExceeded) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    auto first = backend->compile_shader(
        "half4 main(float2 p) { return half4(0.1, 0.0, 0.0, 1.0); }");
    ASSERT_TRUE(first.has_value()) << first.error().message;

    for (size_t i = 0; i < pml::kShaderCacheCapacity; ++i) {
        const std::string src =
            "half4 main(float2 p) { float v = " + std::to_string(i)
            + ".0 / 512.0; return half4(v, 0.0, 0.0, 1.0); }";
        auto h = backend->compile_shader(src);
        ASSERT_TRUE(h.has_value()) << "iteration " << i << ": " << h.error().message;
    }

    auto evicted = backend->get_shader_uniforms(*first);
    EXPECT_FALSE(evicted.has_value());
}

TEST(ShaderCache, TouchPreventsEviction) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    auto pinned = backend->compile_shader(
        "half4 main(float2 p) { return half4(0.2, 0.0, 0.0, 1.0); }");
    ASSERT_TRUE(pinned.has_value()) << pinned.error().message;

    uint64_t oldest_filler = 0;
    for (size_t i = 0; i + 1 < pml::kShaderCacheCapacity; ++i) {
        const std::string src =
            "half4 main(float2 p) { float v = " + std::to_string(i)
            + ".0 / 512.0; return half4(0.0, v, 0.0, 1.0); }";
        auto h = backend->compile_shader(src);
        ASSERT_TRUE(h.has_value()) << "iteration " << i << ": " << h.error().message;
        if (i == 0) oldest_filler = *h;
    }

    // Touch the oldest entry so the next insertion evicts another entry.
    ASSERT_TRUE(backend->get_shader_uniforms(*pinned).has_value());

    auto extra = backend->compile_shader(
        "half4 main(float2 p) { return half4(0.0, 0.0, 0.3, 1.0); }");
    ASSERT_TRUE(extra.has_value()) << extra.error().message;

    EXPECT_TRUE(backend->get_shader_uniforms(*pinned).has_value());
    EXPECT_FALSE(backend->get_shader_uniforms(oldest_filler).has_value());
}

TEST(ShaderCache, ReleaseInvalidatesHandleAndAllowsRecompile) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    const std::string src =
        "half4 main(float2 p) { return half4(0.4, 0.0, 0.0, 1.0); }";
    auto first = backend->compile_shader(src);
    ASSERT_TRUE(first.has_value()) << first.error().message;
    ASSERT_TRUE(backend->get_shader_uniforms(*first).has_value());

    backend->release_shader(*first);
    EXPECT_FALSE(backend->get_shader_uniforms(*first).has_value());

    auto second = backend->compile_shader(src);
    ASSERT_TRUE(second.has_value()) << second.error().message;
    EXPECT_NE(*first, *second);
    EXPECT_TRUE(backend->get_shader_uniforms(*second).has_value());
}

TEST(ShaderCache, ReleasePreshaderInvalidatesEval) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    auto base = backend->compile_shader(
        "uniform float u; half4 main(float2 p) { return half4(u, 0.0, 0.0, 1.0); }");
    ASSERT_TRUE(base.has_value()) << base.error().message;

    float value = 0.5f;
    std::vector<uint8_t> uniform_data(sizeof(float));
    std::memcpy(uniform_data.data(), &value, sizeof(float));
    auto baked = backend->create_shader_with_uniforms(*base, uniform_data);
    ASSERT_TRUE(baked.has_value()) << baked.error().message;

    auto sampled = backend->eval_shader(*baked, 0.0f, 0.0f);
    ASSERT_TRUE(sampled.has_value()) << sampled.error().message;

    backend->release_shader(*baked);
    EXPECT_FALSE(backend->eval_shader(*baked, 0.0f, 0.0f).has_value());
}

TEST(ShaderCache, InvalidSourceReturnsError) {
    auto backend = pml::BackendRegistry::instance().create("skia");
    ASSERT_NE(backend, nullptr);

    auto compiled = backend->compile_shader("half4 main(float2 p) { return ;");
    EXPECT_FALSE(compiled.has_value());
    if (!compiled.has_value()) {
        EXPECT_FALSE(compiled.error().message.empty());
    }
}

#endif  // PML_USE_SKIA
