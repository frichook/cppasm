#include "cppasm/core/mutf8.hpp"

namespace cppasm {

namespace {
void appendCodePointAsMutf8(std::vector<std::byte>& out, std::uint32_t cp) {
    if (cp == 0) {
        out.push_back(static_cast<std::byte>(0xC0));
        out.push_back(static_cast<std::byte>(0x80));
    } else if (cp <= 0x7Fu) {
        out.push_back(static_cast<std::byte>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<std::byte>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<std::byte>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<std::byte>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<std::byte>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<std::byte>(0x80u | (cp & 0x3Fu)));
    } else {
        // Supplementary plane -> UTF-16 surrogate pair, each encoded as 3-byte MUTF-8
        cp -= 0x10000u;
        std::uint32_t hi = 0xD800u + (cp >> 10);
        std::uint32_t lo = 0xDC00u + (cp & 0x3FFu);
        appendCodePointAsMutf8(out, hi);
        appendCodePointAsMutf8(out, lo);
    }
}

void appendCodePointAsUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}
} // namespace

std::vector<std::byte> Mutf8Codec::encode(std::string_view utf8) {
    // Fast-path check for pure ASCII without NUL
    bool pureAscii = true;
    for (unsigned char c : utf8) {
        if (c == 0 || c >= 0x80) {
            pureAscii = false;
            break;
        }
    }
    if (pureAscii) {
        std::vector<std::byte> out(utf8.size());
        for (size_t i = 0; i < utf8.size(); ++i) {
            out[i] = static_cast<std::byte>(utf8[i]);
        }
        return out;
    }

    std::vector<std::byte> out;
    out.reserve(utf8.size() + 8);
    size_t i = 0;
    while (i < utf8.size()) {
        unsigned char b0 = static_cast<unsigned char>(utf8[i]);
        if (b0 < 0x80) {
            appendCodePointAsMutf8(out, b0);
            ++i;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < utf8.size()) {
            unsigned char b1 = static_cast<unsigned char>(utf8[i + 1]);
            std::uint32_t cp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
            appendCodePointAsMutf8(out, cp);
            i += 2;
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < utf8.size()) {
            unsigned char b1 = static_cast<unsigned char>(utf8[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(utf8[i + 2]);
            std::uint32_t cp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
            appendCodePointAsMutf8(out, cp);
            i += 3;
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < utf8.size()) {
            unsigned char b1 = static_cast<unsigned char>(utf8[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(utf8[i + 2]);
            unsigned char b3 = static_cast<unsigned char>(utf8[i + 3]);
            std::uint32_t cp = ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) |
                               ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
            appendCodePointAsMutf8(out, cp);
            i += 4;
        } else {
            appendCodePointAsMutf8(out, b0);
            ++i;
        }
    }
    return out;
}

Result<std::string> Mutf8Codec::decode(std::span<const std::byte> mutf8) {
    bool pureAscii = true;
    for (std::byte b : mutf8) {
        auto v = static_cast<unsigned char>(b);
        if (v == 0 || v >= 0x80) {
            pureAscii = false;
            break;
        }
    }
    if (pureAscii) {
        std::string out(mutf8.size(), '\0');
        for (size_t i = 0; i < mutf8.size(); ++i) {
            out[i] = static_cast<char>(mutf8[i]);
        }
        return out;
    }

    std::string out;
    out.reserve(mutf8.size());
    size_t i = 0;
    while (i < mutf8.size()) {
        auto b0 = static_cast<unsigned char>(mutf8[i]);
        if (b0 == 0) {
            return Error{ErrorCode::InvalidMutf8, "Raw 0x00 byte is forbidden in MUTF-8"};
        }
        if (b0 < 0x80) {
            out.push_back(static_cast<char>(b0));
            ++i;
        } else if ((b0 & 0xE0u) == 0xC0u) {
            if (i + 1 >= mutf8.size()) return Error{ErrorCode::InvalidMutf8, "Truncated 2-byte MUTF-8"};
            auto b1 = static_cast<unsigned char>(mutf8[i + 1]);
            if ((b1 & 0xC0u) != 0x80u) return Error{ErrorCode::InvalidMutf8, "Invalid continuation byte"};
            std::uint32_t cp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
            appendCodePointAsUtf8(out, cp);
            i += 2;
        } else if ((b0 & 0xF0u) == 0xE0u) {
            if (i + 2 >= mutf8.size()) return Error{ErrorCode::InvalidMutf8, "Truncated 3-byte MUTF-8"};
            auto b1 = static_cast<unsigned char>(mutf8[i + 1]);
            auto b2 = static_cast<unsigned char>(mutf8[i + 2]);
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) {
                return Error{ErrorCode::InvalidMutf8, "Invalid continuation byte in 3-byte MUTF-8"};
            }
            std::uint32_t unit1 = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
            // Check for UTF-16 surrogate pair (6-byte MUTF-8)
            if (unit1 >= 0xD800u && unit1 <= 0xDBFFu && i + 5 < mutf8.size()) {
                auto b3 = static_cast<unsigned char>(mutf8[i + 3]);
                auto b4 = static_cast<unsigned char>(mutf8[i + 4]);
                auto b5 = static_cast<unsigned char>(mutf8[i + 5]);
                if ((b3 & 0xF0u) == 0xE0u && (b4 & 0xC0u) == 0x80u && (b5 & 0xC0u) == 0x80u) {
                    std::uint32_t unit2 = ((b3 & 0x0Fu) << 12) | ((b4 & 0x3Fu) << 6) | (b5 & 0x3Fu);
                    if (unit2 >= 0xDC00u && unit2 <= 0xDFFFu) {
                        std::uint32_t cp = 0x10000u + (((unit1 - 0xD800u) << 10) | (unit2 - 0xDC00u));
                        appendCodePointAsUtf8(out, cp);
                        i += 6;
                        continue;
                    }
                }
            }
            appendCodePointAsUtf8(out, unit1);
            i += 3;
        } else {
            return Error{ErrorCode::InvalidMutf8, "Invalid MUTF-8 leading byte"};
        }
    }
    return out;
}

} // namespace cppasm
