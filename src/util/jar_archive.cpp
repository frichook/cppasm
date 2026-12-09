#include "cppasm/util/jar_archive.hpp"
#include "cppasm/core/class_reader.hpp"
#include "cppasm/core/class_writer.hpp"
#include <array>
#include <cstring>
#include <fstream>

namespace cppasm {

namespace {

std::uint16_t readLE16(const std::byte* p) noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint8_t>(p[0])) |
           (static_cast<std::uint16_t>(static_cast<std::uint8_t>(p[1])) << 8);
}

std::uint32_t readLE32(const std::byte* p) noexcept {
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[0])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[3])) << 24);
}

void writeLE16(std::vector<std::byte>& out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
}

void writeLE32(std::vector<std::byte>& out, std::uint32_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 24) & 0xFF));
}

std::uint32_t crc32(std::span<const std::byte> data) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::byte b : data) {
        crc ^= static_cast<std::uint8_t>(b);
        for (int k = 0; k < 8; ++k) {
            crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

// RFC 1951 Inflate (Stored, Fixed Huffman, Dynamic Huffman)
struct BitStream {
    const std::uint8_t* data;
    size_t size;
    size_t bytePos{0};
    std::uint32_t bitBuf{0};
    int bitCount{0};

    bool ensure(int n) noexcept {
        while (bitCount < n) {
            if (bytePos >= size) return false;
            bitBuf |= static_cast<std::uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    Result<std::uint32_t> readBits(int n) noexcept {
        if (!ensure(n)) return Error{ErrorCode::ZipError, "Unexpected EOF in deflate stream"};
        std::uint32_t v = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return v;
    }

    void alignToByte() noexcept {
        int drop = bitCount & 7;
        bitBuf >>= drop;
        bitCount -= drop;
    }
};

struct HuffTable {
    static constexpr int MAX_BITS = 15;
    std::array<int, MAX_BITS + 1> counts{};
    std::array<int, MAX_BITS + 1> offsets{};
    std::vector<std::uint16_t> symbols{};

    Result<void> build(std::span<const int> lengths) {
        counts.fill(0);
        for (int len : lengths) {
            if (len < 0 || len > MAX_BITS) return Error{ErrorCode::ZipError, "Invalid Huffman code length"};
            if (len > 0) ++counts[len];
        }
        int total = 0;
        for (int b = 1; b <= MAX_BITS; ++b) {
            offsets[b] = total;
            total += counts[b];
        }
        symbols.assign(total, 0);
        auto nextIdx = offsets;
        for (size_t sym = 0; sym < lengths.size(); ++sym) {
            int len = lengths[sym];
            if (len > 0) {
                symbols[nextIdx[len]++] = static_cast<std::uint16_t>(sym);
            }
        }
        return Result<void>::ok();
    }

    Result<std::uint16_t> decode(BitStream& bs) const noexcept {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= MAX_BITS; ++len) {
            auto bit = bs.readBits(1);
            if (!bit) return bit.error();
            code |= static_cast<int>(bit.value());
            int count = counts[len];
            if (code - count < first) {
                return symbols[index + (code - first)];
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return Error{ErrorCode::ZipError, "Invalid Huffman code in deflate stream"};
    }
};

Result<std::vector<std::byte>> inflate(std::span<const std::byte> src, size_t expectedSize) {
    BitStream bs{reinterpret_cast<const std::uint8_t*>(src.data()), src.size()};
    std::vector<std::byte> out;
    out.reserve(expectedSize);

    static constexpr std::array<int, 29> lenBase{
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static constexpr std::array<int, 29> lenExtra{
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static constexpr std::array<int, 30> distBase{
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static constexpr std::array<int, 30> distExtra{
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static constexpr std::array<int, 19> clOrder{
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };

    bool bfinal = false;
    while (!bfinal) {
        auto bf = bs.readBits(1);
        auto bt = bs.readBits(2);
        if (!bf || !bt) return Error{ErrorCode::ZipError, "Truncated deflate block header"};
        bfinal = (bf.value() != 0);
        std::uint32_t btype = bt.value();

        if (btype == 0) {
            bs.alignToByte();
            if (bs.bytePos + 4 > bs.size) return Error{ErrorCode::ZipError, "Truncated stored block"};
            std::uint16_t len = static_cast<std::uint16_t>(bs.data[bs.bytePos]) |
                                (static_cast<std::uint16_t>(bs.data[bs.bytePos + 1]) << 8);
            bs.bytePos += 4;
            if (bs.bytePos + len > bs.size) return Error{ErrorCode::ZipError, "Truncated stored data"};
            for (std::uint16_t i = 0; i < len; ++i) {
                out.push_back(static_cast<std::byte>(bs.data[bs.bytePos++]));
            }
        } else if (btype == 1 || btype == 2) {
            HuffTable litTable, distTable;
            if (btype == 1) {
                std::vector<int> litLens(288);
                for (int i = 0; i <= 143; ++i) litLens[i] = 8;
                for (int i = 144; i <= 255; ++i) litLens[i] = 9;
                for (int i = 256; i <= 279; ++i) litLens[i] = 7;
                for (int i = 280; i <= 287; ++i) litLens[i] = 8;
                if (auto r = litTable.build(litLens); !r) return r.error();
                std::vector<int> distLens(32, 5);
                if (auto r = distTable.build(distLens); !r) return r.error();
            } else {
                auto hlitR = bs.readBits(5);
                auto hdistR = bs.readBits(5);
                auto hclenR = bs.readBits(4);
                if (!hlitR || !hdistR || !hclenR) return Error{ErrorCode::ZipError, "Truncated dynamic header"};
                int hlit = static_cast<int>(hlitR.value()) + 257;
                int hdist = static_cast<int>(hdistR.value()) + 1;
                int hclen = static_cast<int>(hclenR.value()) + 4;
                std::vector<int> clLens(19, 0);
                for (int i = 0; i < hclen; ++i) {
                    auto l = bs.readBits(3);
                    if (!l) return l.error();
                    clLens[clOrder[i]] = static_cast<int>(l.value());
                }
                HuffTable clTable;
                if (auto r = clTable.build(clLens); !r) return r.error();

                std::vector<int> allLens(hlit + hdist, 0);
                int idx = 0;
                while (idx < hlit + hdist) {
                    auto symR = clTable.decode(bs);
                    if (!symR) return symR.error();
                    int sym = symR.value();
                    if (sym < 16) {
                        allLens[idx++] = sym;
                    } else if (sym == 16) {
                        auto rep = bs.readBits(2);
                        if (!rep || idx == 0) return Error{ErrorCode::ZipError, "Bad repeat code"};
                        int cnt = 3 + static_cast<int>(rep.value());
                        int prev = allLens[idx - 1];
                        while (cnt-- > 0 && idx < hlit + hdist) allLens[idx++] = prev;
                    } else if (sym == 17) {
                        auto rep = bs.readBits(3);
                        if (!rep) return rep.error();
                        int cnt = 3 + static_cast<int>(rep.value());
                        while (cnt-- > 0 && idx < hlit + hdist) allLens[idx++] = 0;
                    } else {
                        auto rep = bs.readBits(7);
                        if (!rep) return rep.error();
                        int cnt = 11 + static_cast<int>(rep.value());
                        while (cnt-- > 0 && idx < hlit + hdist) allLens[idx++] = 0;
                    }
                }
                if (auto r = litTable.build(std::span<const int>(allLens.data(), hlit)); !r) return r.error();
                if (auto r = distTable.build(std::span<const int>(allLens.data() + hlit, hdist)); !r) return r.error();
            }

            while (true) {
                auto symR = litTable.decode(bs);
                if (!symR) return symR.error();
                int sym = symR.value();
                if (sym < 256) {
                    out.push_back(static_cast<std::byte>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    int li = sym - 257;
                    if (li < 0 || li >= 29) return Error{ErrorCode::ZipError, "Invalid length symbol"};
                    auto exL = bs.readBits(lenExtra[li]);
                    if (!exL) return exL.error();
                    int length = lenBase[li] + static_cast<int>(exL.value());

                    auto dSymR = distTable.decode(bs);
                    if (!dSymR) return dSymR.error();
                    int di = dSymR.value();
                    if (di < 0 || di >= 30) return Error{ErrorCode::ZipError, "Invalid distance symbol"};
                    auto exD = bs.readBits(distExtra[di]);
                    if (!exD) return exD.error();
                    size_t dist = static_cast<size_t>(distBase[di] + static_cast<int>(exD.value()));
                    if (dist == 0 || dist > out.size()) return Error{ErrorCode::ZipError, "Invalid back-reference distance"};
                    for (int k = 0; k < length; ++k) {
                        out.push_back(out[out.size() - dist]);
                    }
                }
            }
        } else {
            return Error{ErrorCode::ZipError, "Reserved deflate block type 3"};
        }
    }
    return out;
}

} // namespace

Result<JarFile> JarFile::open(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        return Error{ErrorCode::IoError, "Cannot open JAR file: " + path.string()};
    }
    auto fileSize = static_cast<size_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    std::vector<std::byte> buf(fileSize);
    if (fileSize > 0 && !ifs.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(fileSize))) {
        return Error{ErrorCode::IoError, "Failed reading JAR file"};
    }

    // Locate End of Central Directory (0x06054B50)
    size_t eocdPos = std::string::npos;
    size_t minSearch = (fileSize > 65557) ? (fileSize - 65557) : 0;
    for (size_t i = fileSize; i >= minSearch + 22; --i) {
        size_t pos = i - 22;
        if (readLE32(buf.data() + pos) == 0x06054B50u) {
            eocdPos = pos;
            break;
        }
        if (pos == 0) break;
    }
    if (eocdPos == std::string::npos) {
        return Error{ErrorCode::ZipError, "Missing ZIP End of Central Directory"};
    }

    std::uint16_t numEntries = readLE16(buf.data() + eocdPos + 10);
    std::uint32_t cdOffset = readLE32(buf.data() + eocdPos + 16);
    if (cdOffset >= fileSize) {
        return Error{ErrorCode::ZipError, "Invalid Central Directory offset"};
    }

    JarFile jar;
    jar.entries_.reserve(numEntries);
    size_t pos = cdOffset;
    for (std::uint16_t i = 0; i < numEntries; ++i) {
        if (pos + 46 > fileSize || readLE32(buf.data() + pos) != 0x02014B50u) {
            return Error{ErrorCode::ZipError, "Corrupt Central Directory entry"};
        }
        std::uint16_t method = readLE16(buf.data() + pos + 10);
        std::uint32_t expectedCrc = readLE32(buf.data() + pos + 16);
        std::uint32_t compSize = readLE32(buf.data() + pos + 20);
        std::uint32_t uncompSize = readLE32(buf.data() + pos + 24);
        std::uint16_t nameLen = readLE16(buf.data() + pos + 28);
        std::uint16_t extraLen = readLE16(buf.data() + pos + 30);
        std::uint16_t commentLen = readLE16(buf.data() + pos + 32);
        std::uint32_t lfhOffset = readLE32(buf.data() + pos + 42);

        if (pos + 46 + nameLen > fileSize) return Error{ErrorCode::ZipError, "Truncated CD filename"};
        std::string name(reinterpret_cast<const char*>(buf.data() + pos + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        if (lfhOffset + 30 > fileSize || readLE32(buf.data() + lfhOffset) != 0x04034B50u) {
            return Error{ErrorCode::ZipError, "Invalid Local File Header"};
        }
        std::uint16_t lfhNameLen = readLE16(buf.data() + lfhOffset + 26);
        std::uint16_t lfhExtraLen = readLE16(buf.data() + lfhOffset + 28);
        size_t dataPos = static_cast<size_t>(lfhOffset) + 30 + lfhNameLen + lfhExtraLen;
        if (dataPos + compSize > fileSize) {
            return Error{ErrorCode::ZipError, "Truncated ZIP entry payload"};
        }

        std::span<const std::byte> compSpan(buf.data() + dataPos, compSize);
        std::vector<std::byte> payload;
        if (method == 0) {
            payload.assign(compSpan.begin(), compSpan.end());
        } else if (method == 8) {
            auto inf = inflate(compSpan, uncompSize);
            if (!inf) return inf.error();
            payload = std::move(inf.value());
        } else {
            return Error{ErrorCode::ZipError, "Unsupported ZIP compression method: " + std::to_string(method)};
        }

        if (crc32(payload) != expectedCrc) {
            return Error{ErrorCode::ZipError, "CRC32 mismatch for entry: " + name};
        }

        jar.entries_.push_back(JarEntry{std::move(name), std::move(payload), 0});
    }

    return jar;
}

Result<void> JarFile::save(const std::filesystem::path& path) const {
    std::vector<std::byte> out;
    std::vector<std::byte> cd;

    for (const auto& entry : entries_) {
        std::uint32_t lfhOffset = static_cast<std::uint32_t>(out.size());
        std::uint32_t crc = crc32(entry.data);
        std::uint32_t sz = static_cast<std::uint32_t>(entry.data.size());
        std::uint16_t nameLen = static_cast<std::uint16_t>(entry.name.size());

        // Local File Header (STORE method = 0)
        writeLE32(out, 0x04034B50u);
        writeLE16(out, 20);      // version needed
        writeLE16(out, 0x0800u); // UTF-8 filename flag
        writeLE16(out, 0);       // STORE
        writeLE16(out, 0);       // mod time
        writeLE16(out, 0x5421u); // mod date
        writeLE32(out, crc);
        writeLE32(out, sz);
        writeLE32(out, sz);
        writeLE16(out, nameLen);
        writeLE16(out, 0);
        for (char c : entry.name) out.push_back(static_cast<std::byte>(c));
        out.insert(out.end(), entry.data.begin(), entry.data.end());

        // Central Directory Header
        writeLE32(cd, 0x02014B50u);
        writeLE16(cd, 20);
        writeLE16(cd, 20);
        writeLE16(cd, 0x0800u);
        writeLE16(cd, 0);
        writeLE16(cd, 0);
        writeLE16(cd, 0x5421u);
        writeLE32(cd, crc);
        writeLE32(cd, sz);
        writeLE32(cd, sz);
        writeLE16(cd, nameLen);
        writeLE16(cd, 0);
        writeLE16(cd, 0);
        writeLE16(cd, 0);
        writeLE16(cd, 0);
        writeLE32(cd, 0);
        writeLE32(cd, lfhOffset);
        for (char c : entry.name) cd.push_back(static_cast<std::byte>(c));
    }

    std::uint32_t cdOffset = static_cast<std::uint32_t>(out.size());
    std::uint32_t cdSize = static_cast<std::uint32_t>(cd.size());
    out.insert(out.end(), cd.begin(), cd.end());

    // End of Central Directory
    writeLE32(out, 0x06054B50u);
    writeLE16(out, 0);
    writeLE16(out, 0);
    writeLE16(out, static_cast<std::uint16_t>(entries_.size()));
    writeLE16(out, static_cast<std::uint16_t>(entries_.size()));
    writeLE32(out, cdSize);
    writeLE32(out, cdOffset);
    writeLE16(out, 0);

    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) {
        return Error{ErrorCode::IoError, "Cannot write JAR file: " + path.string()};
    }
    if (!out.empty() && !ofs.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()))) {
        return Error{ErrorCode::IoError, "Failed writing JAR file"};
    }
    return Result<void>::ok();
}

JarEntry* JarFile::findEntry(std::string_view name) noexcept {
    for (auto& e : entries_) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

void JarFile::putEntry(std::string name, std::vector<std::byte> data) {
    if (auto* existing = findEntry(name)) {
        existing->data = std::move(data);
        existing->compressionMethod = 0;
        return;
    }
    entries_.push_back(JarEntry{std::move(name), std::move(data), 0});
}

Result<size_t> JarFile::transformClasses(
    const std::filesystem::path& inputJar,
    const std::filesystem::path& outputJar,
    const std::function<void(ClassNode&)>& transformer,
    std::uint32_t writerFlags,
    const ITypeHierarchyProvider* hierarchy) {
    auto jarRes = JarFile::open(inputJar);
    if (!jarRes) return jarRes.error();
    JarFile jar = std::move(jarRes.value());

    size_t count = 0;
    for (auto& entry : jar.entries()) {
        if (entry.name.ends_with(".class")) {
            auto cr = ClassReader::parse(entry.data);
            if (!cr) return cr.error();
            ClassNode node;
            if (auto ar = cr.value().accept(node); !ar) return ar.error();
            transformer(node);
            ClassWriter cw(writerFlags, hierarchy);
            node.accept(cw);
            auto bytes = cw.toByteArray();
            if (!bytes) return bytes.error();
            entry.data = std::move(bytes.value());
            ++count;
        }
    }
    if (auto sr = jar.save(outputJar); !sr) return sr.error();
    return count;
}

} // namespace cppasm
