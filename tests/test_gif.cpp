// ==========================================================================================================================================================================================================================================═
// GIF Exporter Tests — streaming GifWriter must match bulk export_gif output
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/backend/gif/gif_exporter.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(
        std::istreambuf_iterator<char>(in),
        std::istreambuf_iterator<char>());
}

std::vector<uint8_t> make_frame(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    std::vector<uint8_t> frame(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    for (size_t i = 0; i < frame.size(); i += 4) {
        frame[i + 0] = r;
        frame[i + 1] = g;
        frame[i + 2] = b;
        frame[i + 3] = a;
    }
    return frame;
}

}  // namespace

TEST(GifWriter, StreamingMatchesBulkExport) {
    constexpr int w = 8;
    constexpr int h = 6;
    const std::vector<std::vector<uint8_t>> frames = {
        make_frame(w, h, 255, 0, 0, 255),
        make_frame(w, h, 0, 255, 0, 128),
        make_frame(w, h, 0, 0, 255, 255),
    };

    const auto dir = std::filesystem::temp_directory_path();
    const auto bulk_path = dir / "pml_gif_bulk_test.gif";
    const auto stream_path = dir / "pml_gif_stream_test.gif";
    std::error_code ec;
    std::filesystem::remove(bulk_path, ec);
    std::filesystem::remove(stream_path, ec);

    auto bulk_result = pml::backend::gif::export_gif(frames, w, h, bulk_path.string(), 10.0);
    ASSERT_TRUE(bulk_result.has_value()) << bulk_result.error().message;

    auto writer_result =
        pml::backend::gif::GifWriter::open(w, h, stream_path.string(), 10.0);
    ASSERT_TRUE(writer_result.has_value()) << writer_result.error().message;
    for (const auto& frame : frames) {
        auto ar = writer_result->add_frame(frame.data(), frame.size());
        ASSERT_TRUE(ar.has_value()) << ar.error().message;
    }
    auto fr = writer_result->finish();
    ASSERT_TRUE(fr.has_value()) << fr.error().message;

    const auto bulk_bytes = read_file(bulk_path);
    const auto stream_bytes = read_file(stream_path);
    ASSERT_FALSE(bulk_bytes.empty());
    EXPECT_EQ(bulk_bytes, stream_bytes);

    std::filesystem::remove(bulk_path, ec);
    std::filesystem::remove(stream_path, ec);
}

TEST(GifWriter, RejectsWrongFrameSize) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "pml_gif_bad_size_test.gif";
    std::error_code ec;
    std::filesystem::remove(path, ec);

    auto writer = pml::backend::gif::GifWriter::open(4, 4, path.string(), 10.0);
    ASSERT_TRUE(writer.has_value()) << writer.error().message;
    std::vector<uint8_t> too_small(8, 0);
    auto r1 = writer->add_frame(too_small.data(), too_small.size());
    EXPECT_FALSE(r1.has_value());
    EXPECT_EQ(r1.error().code, pml::ErrorCode::ResourceError);
    EXPECT_NE(r1.error().message.find("GIF export"), std::string::npos);
    auto r2 = writer->add_frame(too_small.data(), too_small.size());
    EXPECT_FALSE(r2.has_value());

    std::filesystem::remove(path, ec);
}

TEST(GifWriter, OpenRejectsInvalidDimensions) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "pml_gif_bad_dims_test.gif";
    auto writer = pml::backend::gif::GifWriter::open(0, 4, path.string(), 10.0);
    ASSERT_FALSE(writer.has_value());
    EXPECT_EQ(writer.error().code, pml::ErrorCode::ResourceError);
    EXPECT_NE(writer.error().message.find("invalid frame dimensions"), std::string::npos);
}

TEST(GifWriter, ExportRejectsEmptyFrames) {
    auto r = pml::backend::gif::export_gif({}, 4, 4, "unused.gif", 10.0);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::ResourceError);
    EXPECT_NE(r.error().message.find("no frames provided"), std::string::npos);
}

TEST(GifWriter, ExportRejectsFrameSizeMismatch) {
    std::vector<std::vector<uint8_t>> frames = {make_frame(4, 4, 255, 0, 0, 255)};
    frames.push_back(std::vector<uint8_t>(8, 0));
    auto r = pml::backend::gif::export_gif(frames, 4, 4, "unused.gif", 10.0);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::ResourceError);
    EXPECT_NE(r.error().message.find("frame 1 has size"), std::string::npos);
}
