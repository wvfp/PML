// ==========================================================================================================================================================================================================================================═
// PML GIF Exporter — giflib implementation
// ==========================================================================================================================================================================================================================================═

#include "gif_exporter.h"

#include <gif_lib.h>

// GifQuantizeBuffer is declared in getarg.h rather than gif_lib.h in giflib 5.2.x
extern "C" int GifQuantizeBuffer(unsigned int Width, unsigned int Height,
                      int *ColorMapSize, GifByteType *RedInput,
                      GifByteType *GreenInput, GifByteType *BlueInput,
                      GifByteType *OutputBuffer, GifColorType *OutputColorMap);

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pml::backend::gif {

namespace {

// ---- RAII wrapper for GifFileType ----------------------------------------------------------------------------------------

/// Calls EGifCloseFile on destruction (ignoring close errors during unwind).
struct GifCloser {
    void operator()(GifFileType* g) const noexcept
    {
        if (g) {
            int err = 0;
            EGifCloseFile(g, &err);
        }
    }
};

using GifHandle = std::unique_ptr<GifFileType, GifCloser>;

// ---- Error helpers --------------------------------------------------------------------------------------------------------------------─

PMLException gif_error(const std::string& context, int giflib_error)
{
    const char* msg = GifErrorString(giflib_error);
    return resource_error("GIF export: " + context + ": "
                          + (msg ? msg : "unknown error"));
}

PMLException gif_error(const std::string& context, GifFileType* gif)
{
    // gif->Error holds the last error code
    return gif_error(context, gif->Error);
}

} // anonymous namespace

// ==========================================================================================================================================================================================================================================═
// GifWriter — streaming implementation
// ==========================================================================================================================================================================================================================================═

struct GifWriter::Impl {
    int width{};
    int height{};
    int delay_cs{1};
    size_t pixel_count{};
    GifHandle gif;
    std::vector<GifByteType> red_plane;
    std::vector<GifByteType> green_plane;
    std::vector<GifByteType> blue_plane;
    std::vector<GifPixelType> quantized;
    std::vector<GifColorType> palette_storage;
    bool finished{false};

    Impl(int w, int h, double fps)
        : width(w), height(h), pixel_count(static_cast<size_t>(w) * static_cast<size_t>(h))
    {
        // Frame delay in centiseconds (giflib units)
        delay_cs = std::max(1, static_cast<int>(std::round(100.0 / fps)));

        red_plane.resize(pixel_count);
        green_plane.resize(pixel_count);
        blue_plane.resize(pixel_count);
        quantized.resize(pixel_count);
        palette_storage.resize(256);
    }

    static Result<std::unique_ptr<Impl>> open(
        int w, int h, const std::string& path, double fps)
    {
        if (w <= 0 || h <= 0) {
            return std::unexpected(resource_error("GIF export: invalid frame dimensions"));
        }

        int open_err = 0;
        GifFileType* raw_gif = EGifOpenFileName(path.c_str(), false, &open_err);
        if (!raw_gif) {
            return std::unexpected(gif_error("failed to open " + path, open_err));
        }

        auto impl = std::unique_ptr<Impl>(new Impl(w, h, fps));
        impl->gif.reset(raw_gif);

        // GIF89a header (required for animation + GCE)
        EGifSetGifVersion(impl->gif.get(), true);

        // Logical screen descriptor: no global color map; each frame provides
        // its own local color map.
        if (EGifPutScreenDesc(impl->gif.get(), w, h, 8, 0, nullptr) == GIF_ERROR) {
            return std::unexpected(gif_error("failed to write screen descriptor", impl->gif.get()));
        }
        return impl;
    }

    Result<void> add_frame(const uint8_t* rgba, size_t size)
    {
        if (finished) {
            return std::unexpected(resource_error("GIF export: writer already finished"));
        }
        const size_t expected_frame_size = pixel_count * 4;
        if (size != expected_frame_size) {
            return std::unexpected(resource_error(
                "GIF export: frame has size " + std::to_string(size)
                + ", expected " + std::to_string(expected_frame_size)));
        }
        if (!rgba) {
            return std::unexpected(resource_error("GIF export: null frame data"));
        }

        // 1. Composite RGBA onto white background & separate RGB planes
        for (size_t i = 0; i < pixel_count; ++i) {
            const size_t off = i * 4;
            const int r = rgba[off];
            const int g = rgba[off + 1];
            const int b = rgba[off + 2];
            const int a = rgba[off + 3];
            const int inv_a = 255 - a;

            red_plane[i]   = static_cast<GifByteType>((a * r + inv_a * 255) / 255);
            green_plane[i] = static_cast<GifByteType>((a * g + inv_a * 255) / 255);
            blue_plane[i]  = static_cast<GifByteType>((a * b + inv_a * 255) / 255);
        }

        // 2. Quantize to 256-color adaptive palette
        int color_count = 256;
        if (GifQuantizeBuffer(
                static_cast<unsigned>(width),
                static_cast<unsigned>(height),
                &color_count,
                red_plane.data(),
                green_plane.data(),
                blue_plane.data(),
                quantized.data(),
                palette_storage.data()) == GIF_ERROR) {
            return std::unexpected(resource_error("GIF export: quantization failed"));
        }

        // 3. Create local color map
        int map_size = 1;
        while (map_size < color_count && map_size < 256) {
            map_size <<= 1;
        }
        if (map_size < 2) {
            map_size = 2;
        }

        ColorMapObject* local_map = GifMakeMapObject(
            map_size, palette_storage.data());
        if (!local_map) {
            return std::unexpected(resource_error("GIF export: failed to create color map"));
        }

        // 4. Write Graphics Control Extension (GCE)
        {
            GraphicsControlBlock gcb{};
            gcb.DisposalMode = DISPOSE_BACKGROUND;
            gcb.UserInputFlag = false;
            gcb.DelayTime = delay_cs;
            gcb.TransparentColor = NO_TRANSPARENT_COLOR;

            GifByteType gce_ext[4];
            EGifGCBToExtension(&gcb, gce_ext);
            if (EGifPutExtension(gif.get(), GRAPHICS_EXT_FUNC_CODE,
                                 4, gce_ext) == GIF_ERROR) {
                auto err = gif_error("failed to write GCE extension", gif.get());
                GifFreeMapObject(local_map);
                return std::unexpected(std::move(err));
            }
        }

        // 5. Write image descriptor with local color map
        if (EGifPutImageDesc(gif.get(), 0, 0, width, height,
                             false, local_map) == GIF_ERROR) {
            auto err = gif_error("failed to write image descriptor", gif.get());
            GifFreeMapObject(local_map);
            return std::unexpected(std::move(err));
        }

        // 6. Write quantized pixel data
        if (EGifPutLine(gif.get(), quantized.data(),
                        static_cast<int>(pixel_count)) == GIF_ERROR) {
            auto err = gif_error("failed to write pixel data", gif.get());
            GifFreeMapObject(local_map);
            return std::unexpected(std::move(err));
        }

        GifFreeMapObject(local_map);
        return {};
    }

    Result<void> finish()
    {
        if (finished) return {};
        finished = true;

        int close_err = 0;
        if (EGifCloseFile(gif.release(), &close_err) == GIF_ERROR) {
            return std::unexpected(gif_error("failed to close GIF file", close_err));
        }
        return {};
    }
};

GifWriter::GifWriter() = default;

GifWriter::GifWriter(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

GifWriter::~GifWriter() = default;

GifWriter::GifWriter(GifWriter&&) noexcept = default;
GifWriter& GifWriter::operator=(GifWriter&&) noexcept = default;

Result<GifWriter> GifWriter::open(
    int width, int height, const std::string& path, double fps)
{
    auto impl = Impl::open(width, height, path, fps);
    if (!impl) {
        return std::unexpected(std::move(impl).error());
    }
    return GifWriter(std::move(*impl));
}

Result<void> GifWriter::add_frame(const uint8_t* rgba, size_t size)
{
    if (!impl_) {
        return std::unexpected(resource_error("GIF export: writer is not open"));
    }
    return impl_->add_frame(rgba, size);
}

Result<void> GifWriter::finish()
{
    if (!impl_) return {};
    return impl_->finish();
}

// ==========================================================================================================================================================================================================================================═
// export_gif
// ==========================================================================================================================================================================================================================================═

Result<void> export_gif(const std::vector<std::vector<uint8_t>>& frames,
                        int width, int height,
                        const std::string& path,
                        double fps)
{
    // ---- Preconditions --------------------------------------------------------------------------------------------------------
    if (frames.empty()) {
        return std::unexpected(resource_error("GIF export: no frames provided"));
    }

    const size_t expected_frame_size = static_cast<size_t>(width)
                                       * static_cast<size_t>(height) * 4;
    for (size_t i = 0; i < frames.size(); ++i) {
        if (frames[i].size() != expected_frame_size) {
            return std::unexpected(resource_error(
                "GIF export: frame " + std::to_string(i) + " has size "
                + std::to_string(frames[i].size()) + ", expected "
                + std::to_string(expected_frame_size)));
        }
    }

    auto writer_result = GifWriter::open(width, height, path, fps);
    if (!writer_result) {
        return std::unexpected(std::move(writer_result).error());
    }
    GifWriter& writer = *writer_result;
    for (const auto& frame : frames) {
        auto ar = writer.add_frame(frame.data(), frame.size());
        if (!ar) {
            return std::unexpected(std::move(ar).error());
        }
    }
    return writer.finish();
}

} // namespace pml::backend::gif
