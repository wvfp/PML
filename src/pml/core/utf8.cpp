// ==========================================================================================================================================================================================================================================═
// UTF-8 Utility Functions — Implementation
// ==========================================================================================================================================================================================================================================═

#include "utf8.h"

namespace pml {
namespace utf8 {

uint32_t decode_next(const std::string& s, size_t& pos) noexcept {
    if (pos >= s.size()) return 0;

    uint8_t b0 = static_cast<uint8_t>(s[pos]);
    size_t start = pos;

    if (b0 < 0x80) {
        // 1-byte sequence (ASCII)
        pos += 1;
        return b0;
    }

    if (b0 < 0xC0) {
        // Unexpected continuation byte
        pos += 1;
        return 0xFFFD;
    }

    if (b0 < 0xE0) {
        // 2-byte sequence
        if (pos + 2 > s.size()) { pos = s.size(); return 0xFFFD; }
        uint8_t b1 = static_cast<uint8_t>(s[pos + 1]);
        if (!is_continuation(b1)) { pos += 1; return 0xFFFD; }
        pos += 2;
        return (static_cast<uint32_t>(b0 & 0x1F) << 6)
             | (static_cast<uint32_t>(b1 & 0x3F));
    }

    if (b0 < 0xF0) {
        // 3-byte sequence
        if (pos + 3 > s.size()) { pos = s.size(); return 0xFFFD; }
        uint8_t b1 = static_cast<uint8_t>(s[pos + 1]);
        uint8_t b2 = static_cast<uint8_t>(s[pos + 2]);
        if (!is_continuation(b1) || !is_continuation(b2)) { pos += 1; return 0xFFFD; }
        pos += 3;
        return (static_cast<uint32_t>(b0 & 0x0F) << 12)
             | (static_cast<uint32_t>(b1 & 0x3F) << 6)
             | (static_cast<uint32_t>(b2 & 0x3F));
    }

    if (b0 < 0xF8) {
        // 4-byte sequence
        if (pos + 4 > s.size()) { pos = s.size(); return 0xFFFD; }
        uint8_t b1 = static_cast<uint8_t>(s[pos + 1]);
        uint8_t b2 = static_cast<uint8_t>(s[pos + 2]);
        uint8_t b3 = static_cast<uint8_t>(s[pos + 3]);
        if (!is_continuation(b1) || !is_continuation(b2) || !is_continuation(b3)) { pos += 1; return 0xFFFD; }
        pos += 4;
        return (static_cast<uint32_t>(b0 & 0x07) << 18)
             | (static_cast<uint32_t>(b1 & 0x3F) << 12)
             | (static_cast<uint32_t>(b2 & 0x3F) << 6)
             | (static_cast<uint32_t>(b3 & 0x3F));
    }

    // 0xF8+ are invalid in UTF-8
    pos += 1;
    return 0xFFFD;
}

int encode(uint32_t cp, std::string& out) noexcept {
    if (cp > 0x10FFFF) return 0;

    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
        return 1;
    }

    if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        return 2;
    }

    if (cp < 0x10000) {
        // Surrogate half (U+D800–U+DFFF) are invalid
        if (cp >= 0xD800 && cp <= 0xDFFF) return 0;
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        return 3;
    }

    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    return 4;
}

bool is_whitespace(uint32_t cp) noexcept {
    return cp == 0x0009  // HT
        || cp == 0x000A  // LF
        || cp == 0x000B  // VT
        || cp == 0x000C  // FF
        || cp == 0x000D  // CR
        || cp == 0x0020  // SPACE
        || cp == 0x0085  // NEL
        || cp == 0x00A0  // NBSP
        || cp == 0x1680  // Ogham Space Mark
        || cp == 0x2000  // En Quad
        || cp == 0x2001  // Em Quad
        || cp == 0x2002  // En Space
        || cp == 0x2003  // Em Space
        || cp == 0x2004  // Three-Per-Em Space
        || cp == 0x2005  // Four-Per-Em Space
        || cp == 0x2006  // Six-Per-Em Space
        || cp == 0x2007  // Figure Space
        || cp == 0x2008  // Punctuation Space
        || cp == 0x2009  // Thin Space
        || cp == 0x200A  // Hair Space
        || cp == 0x2028  // Line Separator
        || cp == 0x2029  // Paragraph Separator
        || cp == 0x202F  // Narrow NBSP
        || cp == 0x205F  // Medium Mathematical Space
        || cp == 0x3000  // Ideographic Space
        || cp == 0xFEFF; // BOM / Zero Width NBSP
}

}  // namespace utf8
}  // namespace pml
