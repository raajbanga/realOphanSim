#include "io/image_io.hpp"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace ophan {

namespace {

void putU32le(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void putU64le(std::vector<uint8_t>& b, uint64_t v) {
    for (int i = 0; i < 8; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void putF32le(std::vector<uint8_t>& b, float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    putU32le(b, u);
}
void putStr(std::vector<uint8_t>& b, const char* s) {
    while (*s) b.push_back(static_cast<uint8_t>(*s++));
    b.push_back(0);
}
void attrHeader(std::vector<uint8_t>& b, const char* name, const char* type, uint32_t size) {
    putStr(b, name);
    putStr(b, type);
    putU32le(b, size);
}

void putU32be(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 3; i >= 0; --i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void pngChunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    putU32be(out, static_cast<uint32_t>(data.size()));
    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    uLong crc = crc32(0L, out.data() + start, static_cast<uInt>(out.size() - start));
    putU32be(out, static_cast<uint32_t>(crc));
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

}  // namespace

bool writeExrRgb(const std::string& path, int w, int h, const std::vector<float>& rgb) {
    std::vector<uint8_t> b;
    putU32le(b, 20000630);  // magic
    putU32le(b, 2);         // version 2, scanline, single part

    const char* chans[3] = {"B", "G", "R"};  // channels must be sorted by name
    attrHeader(b, "channels", "chlist", 3 * (2 + 16) + 1);
    for (const char* c : chans) {
        putStr(b, c);
        putU32le(b, 2);  // FLOAT
        b.push_back(0);  // pLinear
        b.push_back(0);
        b.push_back(0);
        b.push_back(0);
        putU32le(b, 1);  // xSampling
        putU32le(b, 1);  // ySampling
    }
    b.push_back(0);
    attrHeader(b, "compression", "compression", 1);
    b.push_back(0);  // NO_COMPRESSION
    for (const char* win : {"dataWindow", "displayWindow"}) {
        attrHeader(b, win, "box2i", 16);
        putU32le(b, 0);
        putU32le(b, 0);
        putU32le(b, static_cast<uint32_t>(w - 1));
        putU32le(b, static_cast<uint32_t>(h - 1));
    }
    attrHeader(b, "lineOrder", "lineOrder", 1);
    b.push_back(0);  // INCREASING_Y
    attrHeader(b, "pixelAspectRatio", "float", 4);
    putF32le(b, 1.0f);
    attrHeader(b, "screenWindowCenter", "v2f", 8);
    putF32le(b, 0.0f);
    putF32le(b, 0.0f);
    attrHeader(b, "screenWindowWidth", "float", 4);
    putF32le(b, 1.0f);
    b.push_back(0);  // end of header

    const uint64_t lineBytes = static_cast<uint64_t>(w) * 3 * 4;
    const uint64_t tableStart = b.size();
    const uint64_t firstLine = tableStart + static_cast<uint64_t>(h) * 8;
    for (int y = 0; y < h; ++y) putU64le(b, firstLine + static_cast<uint64_t>(y) * (8 + lineBytes));
    for (int y = 0; y < h; ++y) {
        putU32le(b, static_cast<uint32_t>(y));
        putU32le(b, static_cast<uint32_t>(lineBytes));
        for (int c : {2, 1, 0})  // B, G, R
            for (int x = 0; x < w; ++x) putF32le(b, rgb[(static_cast<size_t>(y) * w + x) * 3 + c]);
    }
    return writeFile(path, b);
}

bool writePng16Rgb(const std::string& path, int w, int h, const std::vector<float>& rgb) {
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(h) * (1 + static_cast<size_t>(w) * 6));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);  // filter: none
        for (int x = 0; x < w * 3; ++x) {
            float v = std::clamp(rgb[static_cast<size_t>(y) * w * 3 + x], 0.0f, 1.0f);
            auto s = static_cast<uint16_t>(std::lround(v * 65535.0f));
            raw.push_back(static_cast<uint8_t>(s >> 8));
            raw.push_back(static_cast<uint8_t>(s & 0xff));
        }
    }
    uLongf zlen = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> z(zlen);
    if (compress2(z.data(), &zlen, raw.data(), static_cast<uLong>(raw.size()), 6) != Z_OK) return false;
    z.resize(zlen);

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    std::vector<uint8_t> ihdr;
    putU32be(ihdr, static_cast<uint32_t>(w));
    putU32be(ihdr, static_cast<uint32_t>(h));
    ihdr.insert(ihdr.end(), {16, 2, 0, 0, 0});  // 16-bit, truecolor, deflate, adaptive filter, no interlace
    pngChunk(out, "IHDR", ihdr);
    pngChunk(out, "sRGB", {0});  // perceptual rendering intent
    pngChunk(out, "IDAT", z);
    pngChunk(out, "IEND", {});
    return writeFile(path, out);
}

float srgbEncode(float l) {
    l = std::max(0.0f, l);
    return l <= 0.0031308f ? 12.92f * l : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
}

}  // namespace ophan
