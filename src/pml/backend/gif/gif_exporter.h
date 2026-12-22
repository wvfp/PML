#pragma once

// ==========================================================================================================================================================================================================================================═
// PML GIF Exporter
// ==========================================================================================================================================================================================================================================═
//
// Standalone animated GIF export using giflib.
// Takes RGBA frame data, composites onto white background, quantizes to 256
// colors per frame using giflib's built-in quantizer, and writes an animated
// GIF89a file with proper disposal mode and frame delays.
//
// No dependency on any PML backend or graphics code — pure utility.
// All failures are reported through Result<T> (PMLException), never exceptions.
// ==========================================================================================================================================================================================================================================═

#include "pml/core/error.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pml::backend::gif {

/// Incremental animated-GIF writer.
///
/// Frames are quantized and written one at a time, so callers never need to
/// keep every frame's RGBA pixels resident in memory.  Frames are composited
/// onto white and quantized exactly like export_gif().
class GifWriter {
public:
    GifWriter();
    ~GifWriter();

    GifWriter(const GifWriter&) = delete;
    GifWriter& operator=(const GifWriter&) = delete;
    GifWriter(GifWriter&&) noexcept;
    GifWriter& operator=(GifWriter&&) noexcept;

    /// Open a new GIF file for streaming output.
    /// @return A ready-to-use writer, or an error if the file cannot be
    ///         created or the initial headers cannot be written.
    [[nodiscard]] static Result<GifWriter> open(
        int width, int height, const std::string& path, double fps = 10.0);

    /// Append one RGBA frame (4 bytes/pixel, row-major, top-to-bottom).
    /// @param rgba  Frame pixel data.
    /// @param size  Size of the frame buffer in bytes (width * height * 4).
    [[nodiscard]] Result<void> add_frame(const uint8_t* rgba, size_t size);

    /// Finish and close the output file.  Safe to call once (and idempotent).
    [[nodiscard]] Result<void> finish();

private:
    struct Impl;
    explicit GifWriter(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

/// Export a sequence of RGBA frames as an animated GIF.
///
/// @param frames  Vector of frames; each frame is RGBA pixel data
///                (4 bytes/pixel, row-major, top-to-bottom).
/// @param width   Frame width in pixels.
/// @param height  Frame height in pixels.
/// @param path    Output file path.
/// @param fps     Frames per second (default: 10.0).
///
/// Each frame's RGBA data is composited onto a white background (matching
/// Python Pillow behavior), then quantized to a 256-color adaptive palette
/// per frame (matching Pillow ADAPTIVE).
///
/// Disposal mode is set to 2 (restore to background color).
///
/// @return Success or a PMLException describing the giflib/quantization failure.
[[nodiscard]] Result<void> export_gif(
    const std::vector<std::vector<uint8_t>>& frames,
    int width, int height,
    const std::string& path,
    double fps = 10.0);

} // namespace pml::backend::gif
