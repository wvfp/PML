// ==========================================================================================================================================================================================================================================═
// Render backend capability negotiation tests
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/backend/backend.h"
#include "pml/backend/registry.h"
#include "pml/evaluator/backend_builtins.h"
#include "pml/graphics/canvas.h"
#include "pml/graphics/render.h"
#include "test_helpers.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace pml;

namespace {

// MSVC skips null_backend.obj from the static library unless a symbol from it
// is referenced; force it in so "null" is registered for these tests.
const bool kNullBackendLinked = (force_link_null_backend(), true);

struct MockSurface final : Surface {
    using Surface::Surface;
};

class MockBackend final : public RenderBackend {
public:
    MockBackend(std::string name, BackendCap caps)
        : name_(std::move(name)), caps_(caps) {}

    BackendInfo info() const override {
        return BackendInfo{name_, "test backend", caps_};
    }

    std::unique_ptr<Surface> create_surface(int w, int h, uint32_t) override {
        return std::make_unique<MockSurface>(w, h);
    }

    Result<void> draw(Surface&, const GraphicObject&) override { return {}; }
    Result<void> save_image(Surface&, const std::string&, const std::string&) override {
        return {};
    }
    Result<void> save_animation(const std::vector<Surface*>&, const std::string&,
                                const std::string&, int) override {
        return {};
    }
    Result<std::unique_ptr<Surface>> load_image(const std::string&) override {
        return std::make_unique<MockSurface>(16, 16);
    }
    Result<void> composite(Surface&, Surface&, int, int) override { return {}; }
    Result<void> composite_with_blend(Surface&, Surface&, int, int,
                                      BlendMode, float) override {
        return {};
    }
    Result<void> apply_mask(Surface&, Surface&) override { return {}; }
    Result<std::unique_ptr<Surface>> draw_to_new_surface(
        const GraphicObject&, int w, int h, uint32_t bg) override {
        return create_surface(w, h, bg);
    }
    bool supports_blend_mode() const noexcept override { return true; }
    bool supports_layer_compositing() const noexcept override { return true; }
    Result<uint64_t> compile_shader(const std::string&) override { return 1; }

    Result<void> apply_color_matrix(Surface&, const std::array<float, 20>&) override {
        return {};
    }
    Result<void> apply_blur(Surface&, float, float, BlurType) override { return {}; }
    Result<void> apply_convolution(Surface&, const ConvolutionKernel&) override {
        return {};
    }
    Result<void> apply_color_table(Surface&,
        const std::array<uint8_t, 256>&,
        const std::array<uint8_t, 256>&,
        const std::array<uint8_t, 256>&,
        const std::array<uint8_t, 256>&) override { return {}; }
    Result<void> apply_offset(Surface&, float, float) override { return {}; }
    Result<void> apply_drop_shadow(Surface&, float, float, float, float,
                                   uint32_t) override { return {}; }
    Result<void> apply_inner_shadow(Surface&, float, float, float, uint32_t) override {
        return {};
    }
    Result<void> apply_outer_glow(Surface&, float, uint32_t) override { return {}; }
    Result<void> apply_inner_glow(Surface&, float, uint32_t) override { return {}; }
    Result<void> apply_bevel_emboss(Surface&, float, float, float, uint32_t,
                                    uint32_t) override { return {}; }

private:
    std::string name_;
    BackendCap caps_;
};

BackendFactory factory_for(std::string name, BackendCap caps) {
    return [name = std::move(name), caps]() -> std::unique_ptr<RenderBackend> {
        return std::make_unique<MockBackend>(name, caps);
    };
}

class ActiveBackendGuard {
public:
    ActiveBackendGuard()
        : previous_(BackendRegistry::instance().active().info().name) {}
    ~ActiveBackendGuard() {
        BackendRegistry::instance().set_active(previous_);
    }
    ActiveBackendGuard(const ActiveBackendGuard&) = delete;
    ActiveBackendGuard& operator=(const ActiveBackendGuard&) = delete;

private:
    std::string previous_;
};

}  // namespace

TEST(BackendCapabilities, DescriptorTableCoversAllBits) {
    EXPECT_EQ(kBackendCapabilities.size(), 10u);

    BackendCap all = static_cast<BackendCap>(0);
    for (size_t i = 0; i < kBackendCapabilities.size(); ++i) {
        const auto& desc = kBackendCapabilities[i];
        EXPECT_FALSE(desc.name.empty());
        EXPECT_EQ(capability_name(desc.flag), desc.name);
        auto parsed = capability_from_name(desc.name);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, desc.flag);
        EXPECT_FALSE(has_capability(all, desc.flag));
        all |= desc.flag;
        for (size_t j = i + 1; j < kBackendCapabilities.size(); ++j) {
            EXPECT_NE(desc.name, kBackendCapabilities[j].name);
        }
    }
    EXPECT_EQ(static_cast<uint16_t>(all), static_cast<uint16_t>(0xFFFFu) >> 6);
    EXPECT_FALSE(capability_from_name("nonexistent").has_value());

    EXPECT_TRUE(has_all_capabilities(
        BackendCap::RasterCPU | BackendCap::GPUAccel, BackendCap::RasterCPU));
    EXPECT_FALSE(has_all_capabilities(
        BackendCap::RasterCPU | BackendCap::GPUAccel, BackendCap::Tilemap));
    EXPECT_EQ(missing_capabilities_message(
                  BackendCap::RasterCPU | BackendCap::GPUAccel,
                  BackendCap::GPUAccel | BackendCap::Tilemap | BackendCap::RenderChannels),
              "tilemap, render-channels");

    // High bits must survive scoring (regression for uint8 truncation).
    EXPECT_EQ(capability_score(BackendCap::Tilemap), 1);
    EXPECT_EQ(capability_score(BackendCap::Tilemap | BackendCap::RenderChannels), 2);
    EXPECT_EQ(capability_score(BackendCap::Tilemap | BackendCap::RenderChannels), 2);
}

TEST(BackendRegistry, CreateBestCountsHighCapabilityBits) {
    BackendRegistry registry;
    registry.add("low", "low", BackendCap::RasterCPU,
                 factory_for("low", BackendCap::RasterCPU));
    registry.add("high-bits", "high", BackendCap::Tilemap | BackendCap::RenderChannels,
                 factory_for("high-bits", BackendCap::Tilemap | BackendCap::RenderChannels));

    auto best = registry.create_best();
    ASSERT_NE(best, nullptr);
    EXPECT_EQ(best->info().name, "high-bits");
}

TEST(BackendRegistry, CreateBestPrefersMoreCapabilitiesOverHigherBits) {
    BackendRegistry registry;
    registry.add("high-bit-pair", "pair",
                 BackendCap::Tilemap | BackendCap::RenderChannels,
                 factory_for("high-bit-pair",
                             BackendCap::Tilemap | BackendCap::RenderChannels));
    registry.add("many-low", "many",
                 BackendCap::RasterCPU | BackendCap::GPUAccel |
                     BackendCap::Shaders | BackendCap::VectorOutput,
                 factory_for("many-low",
                             BackendCap::RasterCPU | BackendCap::GPUAccel |
                                 BackendCap::Shaders | BackendCap::VectorOutput));

    auto best = registry.create_best();
    ASSERT_NE(best, nullptr);
    EXPECT_EQ(best->info().name, "many-low");
}

TEST(BackendRegistry, RequiredCapabilitiesFilterAndReportMissing) {
    BackendRegistry registry;
    registry.add("low", "low", BackendCap::RasterCPU,
                 factory_for("low", BackendCap::RasterCPU));
    registry.add("channels", "channels", BackendCap::RenderChannels,
                 factory_for("channels", BackendCap::RenderChannels));

    EXPECT_EQ(registry.create_best(BackendCap::AnimationGIF), nullptr);
    EXPECT_FALSE(registry.find_best(BackendCap::AnimationGIF).has_value());

    auto channels = registry.create_best(BackendCap::RenderChannels);
    ASSERT_NE(channels, nullptr);
    EXPECT_EQ(channels->info().name, "channels");

    auto best = registry.create_best(BackendCap::RasterCPU);
    ASSERT_NE(best, nullptr);
    EXPECT_EQ(best->info().name, "low");
}

TEST(BackendRegistry, NegotiateChecksActiveCapabilities) {
    ActiveBackendGuard guard;
    auto& registry = BackendRegistry::instance();
    ASSERT_TRUE(registry.set_active("null"));

    auto ok = registry.negotiate(BackendCap::RasterCPU, "render");
    ASSERT_TRUE(ok.has_value());
    EXPECT_EQ((*ok)->info().name, "null");

    auto missing = registry.negotiate(BackendCap::AnimationGIF, "render (animation)");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, ErrorCode::GeneralError);
    EXPECT_NE(missing.error().message.find("animation-gif"), std::string::npos);
    EXPECT_NE(missing.error().message.find("null"), std::string::npos);
}

TEST(BackendRegistry, RegisteredCapabilitiesMatchBackendInfo) {
    auto backend = BackendRegistry::instance().create("skia");
    if (!backend) {
        GTEST_SKIP() << "skia backend not built";
    }

    const auto info = backend->info();
    bool found = false;
    for (const auto& entry : BackendRegistry::instance().available()) {
        if (entry.name == "skia") {
            found = true;
            EXPECT_EQ(entry.capabilities, info.capabilities);
        }
    }
    ASSERT_TRUE(found);

    EXPECT_TRUE(has_capability(info.capabilities, BackendCap::LoadImage));
    EXPECT_TRUE(has_capability(info.capabilities, BackendCap::Tilemap));
    EXPECT_TRUE(has_capability(info.capabilities, BackendCap::RenderChannels));
    EXPECT_TRUE(has_capability(info.capabilities, BackendCap::AnimationGIF));
}

TEST(BackendBuiltins, CapabilitiesAndSupportsQueryReflectBackendInfo) {
    ActiveBackendGuard guard;
    auto& registry = BackendRegistry::instance();
    ASSERT_TRUE(registry.set_active("null"));

    auto env = test::make_env();
    register_backend_builtins(env);

    auto caps = test::eval("(backend-capabilities)", env);
    ASSERT_TRUE(caps.has_value()) << caps.error().message;
    const auto* caps_list = caps->as_list();
    ASSERT_NE(caps_list, nullptr);
    ASSERT_EQ((*caps_list)->elements.size(), 1u);
    ASSERT_NE((*caps_list)->elements[0].as_symbol(), nullptr);
    EXPECT_EQ((*caps_list)->elements[0].as_symbol()->name, "raster-cpu");

    auto supports_raster = test::eval("(backend-supports? 'raster-cpu)", env);
    ASSERT_TRUE(supports_raster.has_value()) << supports_raster.error().message;
    EXPECT_FALSE(supports_raster->is_nil());
    EXPECT_TRUE(supports_raster->bool_val());

    auto supports_gif = test::eval("(backend-supports? 'animation-gif)", env);
    ASSERT_TRUE(supports_gif.has_value()) << supports_gif.error().message;
    EXPECT_FALSE(supports_gif->bool_val());

    auto unknown = test::eval("(backend-supports? 'bogus-cap)", env);
    ASSERT_FALSE(unknown.has_value());
    EXPECT_NE(unknown.error().message.find("unknown capability"), std::string::npos);

    if (registry.set_active("skia")) {
        auto all_caps = test::eval("(backend-capabilities)", env);
        ASSERT_TRUE(all_caps.has_value()) << all_caps.error().message;
        const auto* list = all_caps->as_list();
        ASSERT_NE(list, nullptr);
        EXPECT_EQ((*list)->elements.size(), kBackendCapabilities.size());

        auto gif = test::eval("(backend-supports? 'animation-gif)", env);
        ASSERT_TRUE(gif.has_value()) << gif.error().message;
        EXPECT_TRUE(gif->bool_val());

        auto tilemap = test::eval("(backend-supports? 'tilemap)", env);
        ASSERT_TRUE(tilemap.has_value()) << tilemap.error().message;
        EXPECT_TRUE(tilemap->bool_val());
    }
}

TEST(RenderBackendNegotiation, AnimationRenderRejectsBackendWithoutGifCapability) {
    ActiveBackendGuard guard;
    ASSERT_TRUE(BackendRegistry::instance().set_active("null"));

    auto canvas = std::make_shared<Canvas>(16, 16, "transparent");
    auto result = render("build/test_backend_anim.gif", "GIF", canvas, 30, 0.0);
    ASSERT_FALSE(result.has_value());
    EXPECT_NE(result.error().message.find("animation-gif"), std::string::npos);
    EXPECT_NE(result.error().message.find("null"), std::string::npos);
}

TEST(RenderBackendNegotiation, StaticRenderAcceptsRasterBackend) {
    ActiveBackendGuard guard;
    ASSERT_TRUE(BackendRegistry::instance().set_active("null"));

    auto canvas = std::make_shared<Canvas>(16, 16, "transparent");
    auto result = render("test_backend_static.png", "PNG", canvas);
    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_FALSE(result->empty());
}
