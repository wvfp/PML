#pragma once

// ==========================================================================================================================================================================================================================================═
// UTF-8 Utility Functions — lightweight codepoint-level operations
// ==========================================================================================================================================================================================================================================═

#include <cstdint>
#include <string>

namespace pml {
namespace utf8 {

/// Return true if `b` is a UTF-8 continuation byte (0x80–0xBF).
inline bool is_continuation(uint8_t b) noexcept {
    return (b & 0xC0) == 0x80;
}

/// Return the byte-length of a UTF-8 sequence from its lead byte.
/// Returns 0 for invalid lead bytes (0x80–0xBF or 0xFE–0xFF).
inline int seq_len(uint8_t lead) noexcept {
    if (lead < 0x80) return 1;
    if (lead < 0xC0) return 0;  // continuation byte as lead
    if (lead < 0xE0) return 2;
    if (lead < 0xF0) return 3;
    if (lead < 0xF8) return 4;
    return 0;  // 0xF8+ are invalid in UTF-8
}

/// Return true if `b` is an ASCII byte.
inline bool is_ascii(uint8_t b) noexcept { return b < 0x80; }

/// Count the number of Unicode codepoints in a UTF-8 encoded string.
inline size_t codepoint_count(const std::string& s) noexcept {
    size_t count = 0;
    for (size_t i = 0; i < s.size(); ++count) {
        auto len = seq_len(static_cast<uint8_t>(s[i]));
        if (len == 0) { ++i; continue; }  // invalid byte, skip
        i += len;
    }
    return count;
}

/// Convert a codepoint index to byte offset in a UTF-8 string.
/// Returns s.size() if cp_index is beyond the string.
inline size_t byte_offset(const std::string& s, size_t cp_index) noexcept {
    size_t cps = 0;
    for (size_t i = 0; i < s.size(); ++cps) {
        if (cps == cp_index) return i;
        auto len = seq_len(static_cast<uint8_t>(s[i]));
        if (len == 0) { ++i; continue; }
        i += len;
    }
    return s.size();
}

/// Decode the UTF-8 codepoint at position `pos` in `s`.
/// Advances `pos` past the decoded sequence.  Returns the codepoint,
/// or 0xFFFD (replacement character) on invalid UTF-8.
uint32_t decode_next(const std::string& s, size_t& pos) noexcept;

/// Encode a Unicode codepoint as UTF-8 and append to `out`.
/// Returns the number of bytes written (1-4), or 0 for invalid codepoint.
int encode(uint32_t cp, std::string& out) noexcept;

/// Return true if `cp` is a Unicode whitespace codepoint.
bool is_whitespace(uint32_t cp) noexcept;

/// Return true if the string starts with a UTF-8 BOM (U+FEFF).
/// BOM at the start of a string is common for UTF-8 files saved by Windows editors.
inline bool has_bom(const std::string& s) noexcept {
    return s.size() >= 3
        && static_cast<uint8_t>(s[0]) == 0xEF
        && static_cast<uint8_t>(s[1]) == 0xBB
        && static_cast<uint8_t>(s[2]) == 0xBF;
}

}  // namespace utf8
}  // namespace pml
