#include "Simulator.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <cstdlib>

#if defined(__has_include)
#if __has_include("stb_image.h")
#define KRYON_HAS_STB_IMAGE 1
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#endif
#endif

namespace {
constexpr float KRYON_PI = 3.14159265358979323846f;

std::array<uint8_t, 5> glyph(char c) {
    static const std::array<std::array<uint8_t, 5>, 36> alnum{{
        {{0x7E,0x11,0x11,0x11,0x7E}}, // A
        {{0x7F,0x49,0x49,0x49,0x36}}, // B
        {{0x3E,0x41,0x41,0x41,0x22}}, // C
        {{0x7F,0x41,0x41,0x22,0x1C}}, // D
        {{0x7F,0x49,0x49,0x49,0x41}}, // E
        {{0x7F,0x09,0x09,0x09,0x01}}, // F
        {{0x3E,0x41,0x49,0x49,0x7A}}, // G
        {{0x7F,0x08,0x08,0x08,0x7F}}, // H
        {{0x00,0x41,0x7F,0x41,0x00}}, // I
        {{0x20,0x40,0x41,0x3F,0x01}}, // J
        {{0x7F,0x08,0x14,0x22,0x41}}, // K
        {{0x7F,0x40,0x40,0x40,0x40}}, // L
        {{0x7F,0x02,0x0C,0x02,0x7F}}, // M
        {{0x7F,0x04,0x08,0x10,0x7F}}, // N
        {{0x3E,0x41,0x41,0x41,0x3E}}, // O
        {{0x7F,0x09,0x09,0x09,0x06}}, // P
        {{0x3E,0x41,0x51,0x21,0x5E}}, // Q
        {{0x7F,0x09,0x19,0x29,0x46}}, // R
        {{0x46,0x49,0x49,0x49,0x31}}, // S
        {{0x01,0x01,0x7F,0x01,0x01}}, // T
        {{0x3F,0x40,0x40,0x40,0x3F}}, // U
        {{0x1F,0x20,0x40,0x20,0x1F}}, // V
        {{0x3F,0x40,0x38,0x40,0x3F}}, // W
        {{0x63,0x14,0x08,0x14,0x63}}, // X
        {{0x07,0x08,0x70,0x08,0x07}}, // Y
        {{0x61,0x51,0x49,0x45,0x43}}, // Z
        {{0x3E,0x51,0x49,0x45,0x3E}}, // 0
        {{0x00,0x42,0x7F,0x40,0x00}}, // 1
        {{0x62,0x51,0x49,0x49,0x46}}, // 2
        {{0x22,0x41,0x49,0x49,0x36}}, // 3
        {{0x18,0x14,0x12,0x7F,0x10}}, // 4
        {{0x2F,0x49,0x49,0x49,0x31}}, // 5
        {{0x3E,0x49,0x49,0x49,0x32}}, // 6
        {{0x01,0x71,0x09,0x05,0x03}}, // 7
        {{0x36,0x49,0x49,0x49,0x36}}, // 8
        {{0x26,0x49,0x49,0x49,0x3E}}  // 9
    }};
    static const std::array<std::array<uint8_t, 5>, 26> lower{{
        {{0x20,0x54,0x54,0x54,0x78}}, // a
        {{0x7F,0x48,0x44,0x44,0x38}}, // b
        {{0x38,0x44,0x44,0x44,0x20}}, // c
        {{0x38,0x44,0x44,0x48,0x7F}}, // d
        {{0x38,0x54,0x54,0x54,0x18}}, // e
        {{0x08,0x7E,0x09,0x01,0x02}}, // f
        {{0x0C,0x52,0x52,0x52,0x3E}}, // g
        {{0x7F,0x08,0x04,0x04,0x78}}, // h
        {{0x00,0x44,0x7D,0x40,0x00}}, // i
        {{0x20,0x40,0x44,0x3D,0x00}}, // j
        {{0x7F,0x10,0x28,0x44,0x00}}, // k
        {{0x00,0x41,0x7F,0x40,0x00}}, // l
        {{0x7C,0x04,0x18,0x04,0x78}}, // m
        {{0x7C,0x08,0x04,0x04,0x78}}, // n
        {{0x38,0x44,0x44,0x44,0x38}}, // o
        {{0x7C,0x14,0x14,0x14,0x08}}, // p
        {{0x08,0x14,0x14,0x18,0x7C}}, // q
        {{0x7C,0x08,0x04,0x04,0x08}}, // r
        {{0x48,0x54,0x54,0x54,0x20}}, // s
        {{0x04,0x3F,0x44,0x40,0x20}}, // t
        {{0x3C,0x40,0x40,0x20,0x7C}}, // u
        {{0x1C,0x20,0x40,0x20,0x1C}}, // v
        {{0x3C,0x40,0x30,0x40,0x3C}}, // w
        {{0x44,0x28,0x10,0x28,0x44}}, // x
        {{0x0C,0x50,0x50,0x50,0x3C}}, // y
        {{0x44,0x64,0x54,0x4C,0x44}}  // z
    }};
    if (c >= 'A' && c <= 'Z') return alnum[static_cast<size_t>(c - 'A')];
    if (c >= 'a' && c <= 'z') return lower[static_cast<size_t>(c - 'a')];
    if (c >= '0' && c <= '9') return alnum[26u + static_cast<size_t>(c - '0')];
    switch (c) {
        case ' ':  return {{0x00,0x00,0x00,0x00,0x00}};
        case '!':  return {{0x00,0x00,0x5F,0x00,0x00}};
        case '"':  return {{0x00,0x07,0x00,0x07,0x00}};
        case '#':  return {{0x14,0x7F,0x14,0x7F,0x14}};
        case '$':  return {{0x24,0x2A,0x7F,0x2A,0x12}};
        case '%':  return {{0x23,0x13,0x08,0x64,0x62}};
        case '&':  return {{0x36,0x49,0x55,0x22,0x50}};
        case '\'': return {{0x00,0x05,0x03,0x00,0x00}};
        case '(':  return {{0x00,0x1C,0x22,0x41,0x00}};
        case ')':  return {{0x00,0x41,0x22,0x1C,0x00}};
        case '*':  return {{0x14,0x08,0x3E,0x08,0x14}};
        case '+':  return {{0x08,0x08,0x3E,0x08,0x08}};
        case ',':  return {{0x00,0x50,0x30,0x00,0x00}};
        case '-':  return {{0x08,0x08,0x08,0x08,0x08}};
        case '.':  return {{0x00,0x60,0x60,0x00,0x00}};
        case '/':  return {{0x20,0x10,0x08,0x04,0x02}};
        case ':':  return {{0x00,0x36,0x36,0x00,0x00}};
        case ';':  return {{0x00,0x56,0x36,0x00,0x00}};
        case '<':  return {{0x08,0x14,0x22,0x41,0x00}};
        case '=':  return {{0x14,0x14,0x14,0x14,0x14}};
        case '>':  return {{0x00,0x41,0x22,0x14,0x08}};
        case '?':  return {{0x02,0x01,0x51,0x09,0x06}};
        case '@':  return {{0x32,0x49,0x79,0x41,0x3E}};
        case '[':  return {{0x00,0x7F,0x41,0x41,0x00}};
        case '\\': return {{0x02,0x04,0x08,0x10,0x20}};
        case ']':  return {{0x00,0x41,0x41,0x7F,0x00}};
        case '^':  return {{0x04,0x02,0x01,0x02,0x04}};
        case '_':  return {{0x40,0x40,0x40,0x40,0x40}};
        case '`':  return {{0x00,0x01,0x02,0x04,0x00}};
        case '{':  return {{0x00,0x08,0x36,0x41,0x00}};
        case '|':  return {{0x00,0x00,0x7F,0x00,0x00}};
        case '}':  return {{0x00,0x41,0x36,0x08,0x00}};
        case '~':  return {{0x08,0x04,0x08,0x10,0x08}};
        default:   return {{0x7F,0x41,0x5D,0x41,0x7F}};
    }
}

inline void hSpan(std::vector<uint32_t>& buf, int bw, int bh, int x0, int x1, int y, uint32_t argb) {
    if (y < 0 || y >= bh) return;
    if (x0 > x1) std::swap(x0, x1);
    x0 = std::max(0, x0);
    x1 = std::min(bw - 1, x1);
    if (x0 > x1) return;
    uint32_t* row = buf.data() + static_cast<size_t>(y) * bw;
    for (int x = x0; x <= x1; ++x) row[x] = argb;
}

inline void fbBlendPixel(std::vector<uint32_t>& buf, int bw, int bh, int x, int y,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0 || x < 0 || y < 0 || x >= bw || y >= bh) return;
    size_t idx = static_cast<size_t>(y) * bw + x;
    if (a == 255) {
        buf[idx] = 0xFF000000u | (static_cast<uint32_t>(r) << 16)
                               | (static_cast<uint32_t>(g) << 8)
                               | static_cast<uint32_t>(b);
        return;
    }
    uint32_t bg = buf[idx];
    uint32_t br = (bg >> 16) & 0xFFu;
    uint32_t bgc = (bg >> 8) & 0xFFu;
    uint32_t bb = bg & 0xFFu;
    uint32_t inv = 255u - a;
    uint32_t rr = (r * a + br * inv + 127u) / 255u;
    uint32_t gg = (g * a + bgc * inv + 127u) / 255u;
    uint32_t bbc = (b * a + bb * inv + 127u) / 255u;
    buf[idx] = 0xFF000000u | (rr << 16) | (gg << 8) | bbc;
}

inline void drawCircleQuadrant(std::vector<uint32_t>& buf, int bw, int bh,
                               int cx, int cy, int r, int cornerMask, uint32_t argb) {
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 * r;
    int x = 0;
    int y = r;
    while (x < y) {
        if (f >= 0) {
            --y;
            ddF_y += 2;
            f += ddF_y;
        }
        ++x;
        ddF_x += 2;
        f += ddF_x;
        if (cornerMask & 0x4) { fbSetPixel(buf, bw, bh, cx + x, cy + y, argb); fbSetPixel(buf, bw, bh, cx + y, cy + x, argb); }
        if (cornerMask & 0x2) { fbSetPixel(buf, bw, bh, cx + x, cy - y, argb); fbSetPixel(buf, bw, bh, cx + y, cy - x, argb); }
        if (cornerMask & 0x8) { fbSetPixel(buf, bw, bh, cx - y, cy + x, argb); fbSetPixel(buf, bw, bh, cx - x, cy + y, argb); }
        if (cornerMask & 0x1) { fbSetPixel(buf, bw, bh, cx - y, cy - x, argb); fbSetPixel(buf, bw, bh, cx - x, cy - y, argb); }
    }
}

struct Vec3 {
    float x, y, z;
};

inline Vec3 vSub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 vCross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float vDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 vNorm(const Vec3& v) {
    float len = std::sqrt(vDot(v, v));
    if (len < 1e-6f) return {0.0f, 0.0f, 1.0f};
    return {v.x / len, v.y / len, v.z / len};
}

struct ProjVert {
    float sx = 0.0f;
    float sy = 0.0f;
    float vz = 0.0f;
    bool valid = false;
};

ProjVert projectPoint(const Render3DState& st, const Vec3& p) {
    Vec3 eye{st.camX, st.camY, st.camZ};
    Vec3 tgt{st.tgtX, st.tgtY, st.tgtZ};
    Vec3 fwd = vNorm(vSub(tgt, eye));
    Vec3 worldUp{0.0f, 1.0f, 0.0f};
    if (std::fabs(vDot(fwd, worldUp)) > 0.999f) worldUp = {0.0f, 0.0f, 1.0f};
    Vec3 right = vNorm(vCross(worldUp, fwd));
    Vec3 up = vCross(fwd, right);

    Vec3 d = vSub(p, eye);
    float vx = vDot(d, right);
    float vy = vDot(d, up);
    float vz = vDot(d, fwd);

    ProjVert out;
    if (vz <= 0.05f) return out;
    float tanHalf = std::tan((st.fov * 0.5f) * KRYON_PI / 180.0f);
    if (tanHalf < 1e-4f) tanHalf = 1e-4f;
    float fy = 1.0f / tanHalf;
    float fx = fy * (static_cast<float>(std::max(1, st.vpH)) / static_cast<float>(std::max(1, st.vpW)));

    float ndcX = (vx * fx) / vz;
    float ndcY = (vy * fy) / vz;
    out.sx = static_cast<float>(st.vpX) + (ndcX * 0.5f + 0.5f) * static_cast<float>(st.vpW);
    out.sy = static_cast<float>(st.vpY) + (-ndcY * 0.5f + 0.5f) * static_cast<float>(st.vpH);
    out.vz = vz;
    out.valid = true;
    return out;
}

uint32_t shadeAndFogColor(const Render3DState& st, uint32_t baseArgb, float intensity, float avgDepth) {
    uint8_t r = static_cast<uint8_t>((baseArgb >> 16) & 0xFFu);
    uint8_t g = static_cast<uint8_t>((baseArgb >> 8) & 0xFFu);
    uint8_t b = static_cast<uint8_t>(baseArgb & 0xFFu);

    float rf = r * intensity;
    float gf = g * intensity;
    float bf = b * intensity;

    if (st.fogEnabled && st.fogFar > st.fogNear) {
        float t = std::clamp((avgDepth - st.fogNear) / (st.fogFar - st.fogNear), 0.0f, 1.0f);
        float fr = static_cast<float>((st.fogColor >> 16) & 0xFFu);
        float fg = static_cast<float>((st.fogColor >> 8) & 0xFFu);
        float fb = static_cast<float>(st.fogColor & 0xFFu);
        rf = rf * (1.0f - t) + fr * t;
        gf = gf * (1.0f - t) + fg * t;
        bf = bf * (1.0f - t) + fb * t;
    }

    uint8_t rr = static_cast<uint8_t>(std::clamp(rf, 0.0f, 255.0f));
    uint8_t gg = static_cast<uint8_t>(std::clamp(gf, 0.0f, 255.0f));
    uint8_t bb = static_cast<uint8_t>(std::clamp(bf, 0.0f, 255.0f));
    return 0xFF000000u | (static_cast<uint32_t>(rr) << 16) | (static_cast<uint32_t>(gg) << 8) | bb;
}

void rasterTriangleZ(Simulator& sim, const ProjVert& p0, const ProjVert& p1, const ProjVert& p2, uint32_t argb) {
    int bw = sim.logicalWidth;
    int bh = sim.logicalHeight;
    if (sim.frameBuffer3D.size() != static_cast<size_t>(bw) * bh) return;
    if (sim.zBuffer.size() != static_cast<size_t>(bw) * bh) return;

    int minX = std::max(sim.r3d.vpX, static_cast<int>(std::floor(std::min({p0.sx, p1.sx, p2.sx}))));
    int maxX = std::min(sim.r3d.vpX + sim.r3d.vpW - 1, static_cast<int>(std::ceil(std::max({p0.sx, p1.sx, p2.sx}))));
    int minY = std::max(sim.r3d.vpY, static_cast<int>(std::floor(std::min({p0.sy, p1.sy, p2.sy}))));
    int maxY = std::min(sim.r3d.vpY + sim.r3d.vpH - 1, static_cast<int>(std::ceil(std::max({p0.sy, p1.sy, p2.sy}))));

    minX = std::max(0, minX);
    maxX = std::min(bw - 1, maxX);
    minY = std::max(0, minY);
    maxY = std::min(bh - 1, maxY);
    if (minX > maxX || minY > maxY) return;

    auto edge = [](float ax, float ay, float bx, float by, float cx, float cy) {
        return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    };
    float area = edge(p0.sx, p0.sy, p1.sx, p1.sy, p2.sx, p2.sy);
    if (std::fabs(area) < 1e-4f) return;

    for (int y = minY; y <= maxY; ++y) {
        float py = static_cast<float>(y) + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            float px = static_cast<float>(x) + 0.5f;
            float w0 = edge(p1.sx, p1.sy, p2.sx, p2.sy, px, py);
            float w1 = edge(p2.sx, p2.sy, p0.sx, p0.sy, px, py);
            float w2 = edge(p0.sx, p0.sy, p1.sx, p1.sy, px, py);
            bool inside = (area > 0.0f) ? (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f)
                                        : (w0 <= 0.0f && w1 <= 0.0f && w2 <= 0.0f);
            if (!inside) continue;
            float b0 = w0 / area;
            float b1 = w1 / area;
            float b2 = w2 / area;
            float z = b0 * p0.vz + b1 * p1.vz + b2 * p2.vz;
            size_t idx = static_cast<size_t>(y) * bw + x;
            if (z < sim.zBuffer[idx]) {
                sim.zBuffer[idx] = z;
                sim.frameBuffer3D[idx] = argb;
            }
        }
    }
}

Vec3 rotateXYZ(Vec3 v, float rx, float ry, float rz) {
    float cx = std::cos(rx), sx = std::sin(rx);
    float y1 = v.y * cx - v.z * sx;
    float z1 = v.y * sx + v.z * cx;
    v.y = y1; v.z = z1;

    float cy = std::cos(ry), sy = std::sin(ry);
    float x2 = v.x * cy + v.z * sy;
    float z2 = -v.x * sy + v.z * cy;
    v.x = x2; v.z = z2;

    float cz = std::cos(rz), sz = std::sin(rz);
    float x3 = v.x * cz - v.y * sz;
    float y3 = v.x * sz + v.y * cz;
    v.x = x3; v.y = y3;
    return v;
}

uint16_t readU16BE(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
uint32_t readU32BE(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
uint16_t readU16LE(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
int32_t readI32LE(const uint8_t* p) {
    uint32_t u = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                 (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
    int32_t v = 0;
    std::memcpy(&v, &u, sizeof(v));
    return v;
}

struct InfBitReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t bytePos = 0;
    uint32_t bitBuf = 0;
    int bitCount = 0;

    bool ensure(int n) {
        while (bitCount < n) {
            if (bytePos >= size) return false;
            bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }
    int readBits(int n, bool& ok) {
        if (n == 0) return 0;
        if (!ensure(n)) { ok = false; return 0; }
        int val = static_cast<int>(bitBuf & ((1u << n) - 1u));
        bitBuf >>= n;
        bitCount -= n;
        return val;
    }
    void alignByte() {
        int drop = bitCount & 7;
        bitBuf >>= drop;
        bitCount -= drop;
    }
    bool readBytes(uint8_t* dst, size_t n) {
        alignByte();
        while (n > 0 && bitCount >= 8) {
            *dst++ = static_cast<uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
            --n;
        }
        if (bytePos + n > size) return false;
        if (n > 0) {
            std::memcpy(dst, data + bytePos, n);
            bytePos += n;
        }
        return true;
    }
};

struct HuffTree {
    static constexpr int MAXBITS = 15;
    std::array<int, MAXBITS + 1> count{};
    std::array<int, 320> symbol{};
};

bool buildHuffTree(HuffTree& t, const int* lengths, int numSyms) {
    t.count.fill(0);
    for (int i = 0; i < numSyms; ++i) {
        if (lengths[i] < 0 || lengths[i] > HuffTree::MAXBITS) return false;
        t.count[static_cast<size_t>(lengths[i])]++;
    }
    if (t.count[0] == numSyms) return true;
    std::array<int, HuffTree::MAXBITS + 1> offs{};
    for (int len = 1; len < HuffTree::MAXBITS; ++len) {
        offs[static_cast<size_t>(len + 1)] = offs[static_cast<size_t>(len)] + t.count[static_cast<size_t>(len)];
    }
    for (int i = 0; i < numSyms; ++i) {
        if (lengths[i] != 0) {
            t.symbol[static_cast<size_t>(offs[static_cast<size_t>(lengths[i])]++)] = i;
        }
    }
    return true;
}

int decodeHuffSym(InfBitReader& br, const HuffTree& t, bool& ok) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= HuffTree::MAXBITS; ++len) {
        code |= br.readBits(1, ok);
        if (!ok) return -1;
        int cnt = t.count[static_cast<size_t>(len)];
        if (code - cnt < first) {
            return t.symbol[static_cast<size_t>(index + (code - first))];
        }
        index += cnt;
        first += cnt;
        first <<= 1;
        code <<= 1;
    }
    ok = false;
    return -1;
}

bool inflateZlib(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out, size_t maxOut) {
    if (srcLen < 6) return false;
    uint8_t cmf = src[0], flg = src[1];
    if ((cmf & 0x0F) != 8) return false;
    if (((static_cast<uint16_t>(cmf) << 8) | flg) % 31 != 0) return false;
    if (flg & 0x20) return false;

    static const int lenBase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int lenExtra[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const int distBase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const int distExtra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const int clOrder[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

    InfBitReader br;
    br.data = src + 2;
    br.size = srcLen - 2;
    bool ok = true;
    int bfinal = 0;

    do {
        bfinal = br.readBits(1, ok);
        int btype = br.readBits(2, ok);
        if (!ok) return false;

        if (btype == 0) {
            uint8_t hdr[4]{};
            if (!br.readBytes(hdr, 4)) return false;
            uint16_t len = static_cast<uint16_t>(hdr[0] | (hdr[1] << 8));
            uint16_t nlen = static_cast<uint16_t>(hdr[2] | (hdr[3] << 8));
            if (static_cast<uint16_t>(~len) != nlen) return false;
            if (out.size() + len > maxOut) return false;
            size_t oldSz = out.size();
            out.resize(oldSz + len);
            if (!br.readBytes(out.data() + oldSz, len)) return false;
        } else if (btype == 1 || btype == 2) {
            HuffTree litTree{}, distTree{};
            if (btype == 1) {
                std::array<int, 288> ll{};
                for (int i = 0; i <= 143; ++i) ll[static_cast<size_t>(i)] = 8;
                for (int i = 144; i <= 255; ++i) ll[static_cast<size_t>(i)] = 9;
                for (int i = 256; i <= 279; ++i) ll[static_cast<size_t>(i)] = 7;
                for (int i = 280; i <= 287; ++i) ll[static_cast<size_t>(i)] = 8;
                std::array<int, 32> dl{};
                dl.fill(5);
                buildHuffTree(litTree, ll.data(), 288);
                buildHuffTree(distTree, dl.data(), 32);
            } else {
                int hlit = br.readBits(5, ok) + 257;
                int hdist = br.readBits(5, ok) + 1;
                int hclen = br.readBits(4, ok) + 4;
                if (!ok || hlit > 286 || hdist > 30) return false;
                std::array<int, 19> clLens{};
                for (int i = 0; i < hclen; ++i) {
                    clLens[static_cast<size_t>(clOrder[i])] = br.readBits(3, ok);
                }
                if (!ok) return false;
                HuffTree clTree{};
                if (!buildHuffTree(clTree, clLens.data(), 19)) return false;

                std::vector<int> lens(static_cast<size_t>(hlit + hdist), 0);
                int idx = 0;
                while (idx < hlit + hdist) {
                    int sym = decodeHuffSym(br, clTree, ok);
                    if (!ok || sym < 0) return false;
                    if (sym < 16) {
                        lens[static_cast<size_t>(idx++)] = sym;
                    } else {
                        int rep = 0, val = 0;
                        if (sym == 16) {
                            if (idx == 0) return false;
                            val = lens[static_cast<size_t>(idx - 1)];
                            rep = 3 + br.readBits(2, ok);
                        } else if (sym == 17) {
                            rep = 3 + br.readBits(3, ok);
                        } else {
                            rep = 11 + br.readBits(7, ok);
                        }
                        if (!ok || idx + rep > hlit + hdist) return false;
                        while (rep-- > 0) lens[static_cast<size_t>(idx++)] = val;
                    }
                }
                if (!buildHuffTree(litTree, lens.data(), hlit)) return false;
                if (!buildHuffTree(distTree, lens.data() + hlit, hdist)) return false;
            }

            while (true) {
                int sym = decodeHuffSym(br, litTree, ok);
                if (!ok || sym < 0) return false;
                if (sym < 256) {
                    if (out.size() >= maxOut) return false;
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    int li = sym - 257;
                    if (li < 0 || li >= 29) return false;
                    int length = lenBase[li] + br.readBits(lenExtra[li], ok);
                    int dsym = decodeHuffSym(br, distTree, ok);
                    if (!ok || dsym < 0 || dsym >= 30) return false;
                    int dist = distBase[dsym] + br.readBits(distExtra[dsym], ok);
                    if (!ok || dist <= 0 || static_cast<size_t>(dist) > out.size()) return false;
                    if (out.size() + static_cast<size_t>(length) > maxOut) return false;
                    for (int k = 0; k < length; ++k) {
                        out.push_back(out[out.size() - static_cast<size_t>(dist)]);
                    }
                }
            }
        } else {
            return false;
        }
    } while (!bfinal);
    return true;
}

inline uint8_t paethPred(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}
} // namespace

uint32_t decodeKryonColor(uint32_t c) {
    uint8_t r = 0, g = 0, b = 0;
    if (c <= 0xFFFFu) {
        uint8_t r5 = static_cast<uint8_t>((c >> 11) & 0x1Fu);
        uint8_t g6 = static_cast<uint8_t>((c >> 5) & 0x3Fu);
        uint8_t b5 = static_cast<uint8_t>(c & 0x1Fu);
        r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
        g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
        b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
    } else {
        r = static_cast<uint8_t>((c >> 16) & 0xFFu);
        g = static_cast<uint8_t>((c >> 8) & 0xFFu);
        b = static_cast<uint8_t>(c & 0xFFu);
    }
    return 0xFF000000u | (static_cast<uint32_t>(r) << 16)
                       | (static_cast<uint32_t>(g) << 8)
                       | static_cast<uint32_t>(b);
}

void drawBitmapText(SDL_Renderer* renderer, const DrawText& t, float sx, float sy, bool scalePos) {
    SDL_SetRenderDrawColor(renderer, t.color.r, t.color.g, t.color.b, t.color.a);
    int px = std::max(1, static_cast<int>(t.scale * sx));
    int py = std::max(1, static_cast<int>(t.scale * sy));
    int cursorX = scalePos ? static_cast<int>(t.x * sx) : t.x;
    int cursorY = scalePos ? static_cast<int>(t.y * sy) : t.y;
    const int originX = cursorX;
    for (char ch : t.value) {
        if (ch == '\n') {
            cursorX = originX;
            cursorY += 8 * py;
            continue;
        }
        auto bits = glyph(ch);
        for (int col = 0; col < 5; ++col) {
            for (int row = 0; row < 7; ++row) {
                if (bits[static_cast<size_t>(col)] & (1u << row)) {
                    SDL_Rect r{cursorX + col * px, cursorY + row * py, px, py};
                    SDL_RenderFillRect(renderer, &r);
                }
            }
        }
        cursorX += 6 * px;
    }
}

void fbSetPixel(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, uint32_t argb) {
    if (x < 0 || y < 0 || x >= bw || y >= bh) return;
    buf[static_cast<size_t>(y) * bw + x] = argb;
}

void fbFill(std::vector<uint32_t>& buf, int bw, int bh, uint32_t argb) {
    if (buf.size() < static_cast<size_t>(bw) * bh) return;
    std::fill(buf.begin(), buf.begin() + static_cast<size_t>(bw) * bh, argb);
}

void fbDrawLine(std::vector<uint32_t>& buf, int bw, int bh, int x0, int y0, int x1, int y1, uint32_t argb) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        fbSetPixel(buf, bw, bh, x0, y0, argb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void fbDrawRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    hSpan(buf, bw, bh, x, x + w - 1, y, argb);
    hSpan(buf, bw, bh, x, x + w - 1, y + h - 1, argb);
    fbDrawLine(buf, bw, bh, x, y, x, y + h - 1, argb);
    fbDrawLine(buf, bw, bh, x + w - 1, y, x + w - 1, y + h - 1, argb);
}

void fbFillRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    int y0 = std::max(0, y);
    int y1 = std::min(bh - 1, y + h - 1);
    for (int py = y0; py <= y1; ++py) {
        hSpan(buf, bw, bh, x, x + w - 1, py, argb);
    }
}

void fbDrawRoundRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, int r, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    int maxR = std::min(w, h) / 2;
    r = std::clamp(r, 0, maxR);
    if (r == 0) { fbDrawRect(buf, bw, bh, x, y, w, h, argb); return; }

    hSpan(buf, bw, bh, x + r, x + w - r - 1, y, argb);
    hSpan(buf, bw, bh, x + r, x + w - r - 1, y + h - 1, argb);
    fbDrawLine(buf, bw, bh, x, y + r, x, y + h - r - 1, argb);
    fbDrawLine(buf, bw, bh, x + w - 1, y + r, x + w - 1, y + h - r - 1, argb);

    drawCircleQuadrant(buf, bw, bh, x + r, y + r, r, 0x1, argb);
    drawCircleQuadrant(buf, bw, bh, x + w - r - 1, y + r, r, 0x2, argb);
    drawCircleQuadrant(buf, bw, bh, x + w - r - 1, y + h - r - 1, r, 0x4, argb);
    drawCircleQuadrant(buf, bw, bh, x + r, y + h - r - 1, r, 0x8, argb);
}

void fbFillRoundRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, int r, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    int maxR = std::min(w, h) / 2;
    r = std::clamp(r, 0, maxR);
    if (r == 0) { fbFillRect(buf, bw, bh, x, y, w, h, argb); return; }

    fbFillRect(buf, bw, bh, x, y + r, w, h - 2 * r, argb);
    int f = 1 - r, ddF_x = 1, ddF_y = -2 * r, cx = 0, cy = r;
    hSpan(buf, bw, bh, x + r, x + w - r - 1, y, argb);
    hSpan(buf, bw, bh, x + r, x + w - r - 1, y + h - 1, argb);

    while (cx < cy) {
        if (f >= 0) {
            --cy;
            ddF_y += 2;
            f += ddF_y;
        }
        ++cx;
        ddF_x += 2;
        f += ddF_x;
        hSpan(buf, bw, bh, x + r - cx, x + w - r - 1 + cx, y + r - cy, argb);
        hSpan(buf, bw, bh, x + r - cy, x + w - r - 1 + cy, y + r - cx, argb);
        hSpan(buf, bw, bh, x + r - cx, x + w - r - 1 + cx, y + h - r - 1 + cy, argb);
        hSpan(buf, bw, bh, x + r - cy, x + w - r - 1 + cy, y + h - r - 1 + cx, argb);
    }
}

void fbDrawCircle(std::vector<uint32_t>& buf, int bw, int bh, int cx, int cy, int r, uint32_t argb) {
    if (r < 0) return;
    if (r == 0) { fbSetPixel(buf, bw, bh, cx, cy, argb); return; }
    int f = 1 - r, ddF_x = 1, ddF_y = -2 * r, x = 0, y = r;
    fbSetPixel(buf, bw, bh, cx, cy + r, argb);
    fbSetPixel(buf, bw, bh, cx, cy - r, argb);
    fbSetPixel(buf, bw, bh, cx + r, cy, argb);
    fbSetPixel(buf, bw, bh, cx - r, cy, argb);
    while (x < y) {
        if (f >= 0) { --y; ddF_y += 2; f += ddF_y; }
        ++x; ddF_x += 2; f += ddF_x;
        fbSetPixel(buf, bw, bh, cx + x, cy + y, argb);
        fbSetPixel(buf, bw, bh, cx - x, cy + y, argb);
        fbSetPixel(buf, bw, bh, cx + x, cy - y, argb);
        fbSetPixel(buf, bw, bh, cx - x, cy - y, argb);
        fbSetPixel(buf, bw, bh, cx + y, cy + x, argb);
        fbSetPixel(buf, bw, bh, cx - y, cy + x, argb);
        fbSetPixel(buf, bw, bh, cx + y, cy - x, argb);
        fbSetPixel(buf, bw, bh, cx - y, cy - x, argb);
    }
}

void fbFillCircle(std::vector<uint32_t>& buf, int bw, int bh, int cx, int cy, int r, uint32_t argb) {
    if (r < 0) return;
    hSpan(buf, bw, bh, cx - r, cx + r, cy, argb);
    int f = 1 - r, ddF_x = 1, ddF_y = -2 * r, x = 0, y = r;
    while (x < y) {
        if (f >= 0) { --y; ddF_y += 2; f += ddF_y; }
        ++x; ddF_x += 2; f += ddF_x;
        hSpan(buf, bw, bh, cx - x, cx + x, cy + y, argb);
        hSpan(buf, bw, bh, cx - x, cx + x, cy - y, argb);
        hSpan(buf, bw, bh, cx - y, cx + y, cy + x, argb);
        hSpan(buf, bw, bh, cx - y, cx + y, cy - x, argb);
    }
}

void fbDrawTriangle(std::vector<uint32_t>& buf, int bw, int bh,
                    int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb) {
    fbDrawLine(buf, bw, bh, x0, y0, x1, y1, argb);
    fbDrawLine(buf, bw, bh, x1, y1, x2, y2, argb);
    fbDrawLine(buf, bw, bh, x2, y2, x0, y0, argb);
}

void fbFillTriangle(std::vector<uint32_t>& buf, int bw, int bh,
                    int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb) {
    if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }
    if (y1 > y2) { std::swap(y1, y2); std::swap(x1, x2); }
    if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }
    if (y0 == y2) {
        int a = std::min({x0, x1, x2}), b = std::max({x0, x1, x2});
        hSpan(buf, bw, bh, a, b, y0, argb);
        return;
    }
    int dx01 = x1 - x0, dy01 = y1 - y0;
    int dx02 = x2 - x0, dy02 = y2 - y0;
    int dx12 = x2 - x1, dy12 = y2 - y1;
    int sa = 0, sb = 0;
    int last = (y1 == y2) ? y1 : y1 - 1;
    for (int y = y0; y <= last; ++y) {
        int a = x0 + (dy01 != 0 ? sa / dy01 : 0);
        int b = x0 + sb / dy02;
        sa += dx01;
        sb += dx02;
        hSpan(buf, bw, bh, a, b, y, argb);
    }
    sa = dx12 * (last + 1 - y1);
    sb = dx02 * (last + 1 - y0);
    for (int y = last + 1; y <= y2; ++y) {
        int a = x1 + (dy12 != 0 ? sa / dy12 : 0);
        int b = x0 + sb / dy02;
        sa += dx12;
        sb += dx02;
        hSpan(buf, bw, bh, a, b, y, argb);
    }
}

namespace {
void glyphSpan(char c, const std::array<uint8_t, 5>& bits, int& firstCol, int& lastCol) {
    if (c >= '0' && c <= '9') {
        firstCol = 0;
        lastCol = 4;
        return;
    }
    firstCol = 5;
    lastCol = -1;
    for (int i = 0; i < 5; ++i) {
        if (bits[static_cast<size_t>(i)] != 0) {
            if (i < firstCol) firstCol = i;
            lastCol = i;
        }
    }
    if (lastCol < firstCol) {
        firstCol = 0;
        lastCol = 1;
    }
}

int charAdvancePx(char c, int scale) {
    if (c == ' ') {
        if (scale <= 1) return 3;
        if (scale == 2) return 5;
        return 3 * (scale - 1);
    }
    auto bits = glyph(c);
    int firstCol = 0, lastCol = 4;
    glyphSpan(c, bits, firstCol, lastCol);
    int span = lastCol - firstCol + 1;
    if (scale <= 1) return span + 1;
    if (scale == 2) {
        static const int w2[6] = {0, 4, 6, 6, 8, 10};
        return w2[std::clamp(span, 1, 5)];
    }
    int px = scale - 1;
    return (span + 1) * px;
}
} // namespace

int fbTextHeight(int scale) {
    scale = std::max(1, scale);
    if (scale == 1) return 8;
    if (scale == 2) return 14;
    return 8 * (scale - 1);
}

int fbTextWidth(const std::string& text, int scale) {
    scale = std::max(1, scale);
    int cur = 0, best = 0;
    for (char ch : text) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            best = std::max(best, cur);
            cur = 0;
            continue;
        }
        cur += charAdvancePx(ch, scale);
    }
    return std::max(best, cur);
}

void fbDrawString(std::vector<uint32_t>& buf, int bw, int bh,
                  const std::string& text, int x, int y, int scale,
                  uint32_t fg, uint32_t bg, bool useBg) {
    scale = std::max(1, scale);
    const int lineH = fbTextHeight(scale);
    int cx = x;
    int cy = y;

    static const int rowMap2[12] = {0, 0, 1, 1, 2, 3, 3, 4, 5, 5, 6, 6};
    static const int colMap2_1[2] = {0, 0};
    static const int colMap2_2[4] = {0, 0, 1, 1};
    static const int colMap2_3[4] = {0, 1, 1, 2};
    static const int colMap2_4[6] = {0, 0, 1, 2, 3, 3};
    static const int colMap2_5[8] = {0, 0, 1, 2, 2, 3, 4, 4};

    for (char ch : text) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            cx = x;
            cy += lineH;
            continue;
        }
        int adv = charAdvancePx(ch, scale);
        if (useBg) {
            fbFillRect(buf, bw, bh, cx, cy, adv, lineH, bg);
        }
        if (ch == ' ') {
            cx += adv;
            continue;
        }

        auto bits = glyph(ch);
        int firstCol = 0, lastCol = 4;
        glyphSpan(ch, bits, firstCol, lastCol);
        int span = lastCol - firstCol + 1;

        if (scale == 1) {
            for (int col = firstCol; col <= lastCol; ++col) {
                uint8_t line = bits[static_cast<size_t>(col)];
                for (int row = 0; row < 7; ++row) {
                    if (line & (1u << row)) {
                        fbSetPixel(buf, bw, bh, cx + (col - firstCol), cy + row, fg);
                    }
                }
            }
        } else if (scale == 2) {
            const int* cm = colMap2_5;
            int outW = 8;
            if (span == 1)      { cm = colMap2_1; outW = 2; }
            else if (span == 2) { cm = colMap2_2; outW = 4; }
            else if (span == 3) { cm = colMap2_3; outW = 4; }
            else if (span == 4) { cm = colMap2_4; outW = 6; }

            for (int ox = 0; ox < outW; ++ox) {
                uint8_t line = bits[static_cast<size_t>(firstCol + cm[ox])];
                for (int oy = 0; oy < 12; ++oy) {
                    if (line & (1u << rowMap2[oy])) {
                        fbSetPixel(buf, bw, bh, cx + ox, cy + oy, fg);
                    }
                }
            }
        } else {
            int px = scale - 1;
            for (int col = firstCol; col <= lastCol; ++col) {
                uint8_t line = bits[static_cast<size_t>(col)];
                for (int row = 0; row < 7; ++row) {
                    if (line & (1u << row)) {
                        fbFillRect(buf, bw, bh, cx + (col - firstCol) * px, cy + row * px, px, px, fg);
                    }
                }
            }
        }
        cx += adv;
    }
}

void fbBlitSprite(std::vector<uint32_t>& dst, int dw, int dh,
                  const std::vector<uint32_t>& src, int sw, int sh,
                  int dx, int dy, bool hasTransparent, uint32_t transparentArgb) {
    if (sw <= 0 || sh <= 0 || src.size() < static_cast<size_t>(sw) * sh) return;
    for (int sy = 0; sy < sh; ++sy) {
        int ty = dy + sy;
        if (ty < 0 || ty >= dh) continue;
        for (int sx = 0; sx < sw; ++sx) {
            int tx = dx + sx;
            if (tx < 0 || tx >= dw) continue;
            uint32_t c = src[static_cast<size_t>(sy) * sw + sx];
            if (hasTransparent && c == transparentArgb) continue;
            dst[static_cast<size_t>(ty) * dw + tx] = c;
        }
    }
}

bool fbDrawBMPFile(std::vector<uint32_t>& dst, int dw, int dh,
                   const std::string& hostPath, int x, int y, std::string& errOut) {
    std::ifstream f(hostPath, std::ios::binary);
    if (!f) { errOut = "Cannot open BMP file"; return false; }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 54 || data[0] != 'B' || data[1] != 'M') {
        errOut = "Invalid BMP header";
        return false;
    }
    uint32_t pixelOffset = static_cast<uint32_t>(readI32LE(&data[10]));
    int32_t width = readI32LE(&data[18]);
    int32_t heightSigned = readI32LE(&data[22]);
    uint16_t bpp = readU16LE(&data[28]);
    uint32_t compression = static_cast<uint32_t>(readI32LE(&data[30]));

    if (width <= 0 || heightSigned == 0 || (bpp != 24 && bpp != 32) || compression != 0) {
        errOut = "Unsupported BMP format (supports uncompressed 24/32-bit BMP)";
        return false;
    }

    bool topDown = heightSigned < 0;
    int height = std::abs(heightSigned);
    size_t rowBytes = ((static_cast<size_t>(width) * bpp + 31) / 32) * 4;
    if (pixelOffset + rowBytes * static_cast<size_t>(height) > data.size()) {
        errOut = "Truncated BMP pixel data";
        return false;
    }

    for (int row = 0; row < height; ++row) {
        int srcRow = topDown ? row : (height - 1 - row);
        const uint8_t* p = &data[pixelOffset + static_cast<size_t>(srcRow) * rowBytes];
        for (int col = 0; col < width; ++col) {
            size_t off = static_cast<size_t>(col) * (bpp / 8);
            uint8_t b = p[off + 0];
            uint8_t g = p[off + 1];
            uint8_t r = p[off + 2];
            uint8_t a = (bpp == 32) ? p[off + 3] : 255;
            fbBlendPixel(dst, dw, dh, x + col, y + row, r, g, b, a);
        }
    }
    return true;
}

bool fbDrawPNGFile(std::vector<uint32_t>& dst, int dw, int dh,
                   const std::string& hostPath, int x, int y, int downscale, std::string& errOut) {
    std::ifstream f(hostPath, std::ios::binary);
    if (!f) { errOut = "Cannot open PNG file"; return false; }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (data.size() < 33 || std::memcmp(data.data(), sig, 8) != 0) {
        errOut = "Invalid PNG header";
        return false;
    }

    int width = 0, height = 0;
    uint8_t bitDepth = 8, colorType = 2, interlace = 0;
    bool gotIHDR = false;
    std::vector<uint8_t> plte, trns, idat;

    size_t pos = 8;
    while (pos + 12 <= data.size()) {
        uint32_t len = readU32BE(&data[pos]);
        const char* type = reinterpret_cast<const char*>(&data[pos + 4]);
        if (pos + 12 + static_cast<size_t>(len) > data.size()) break;
        const uint8_t* payload = &data[pos + 8];

        if (std::memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            width = static_cast<int>(readU32BE(payload));
            height = static_cast<int>(readU32BE(payload + 4));
            bitDepth = payload[8];
            colorType = payload[9];
            interlace = payload[12];
            gotIHDR = true;
        } else if (std::memcmp(type, "PLTE", 4) == 0) {
            plte.assign(payload, payload + len);
        } else if (std::memcmp(type, "tRNS", 4) == 0) {
            trns.assign(payload, payload + len);
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), payload, payload + len);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + static_cast<size_t>(len);
    }

    if (!gotIHDR || width <= 0 || height <= 0 || interlace != 0) {
        errOut = "Unsupported PNG parameters (interlaced/invalid)";
        return false;
    }
    int channels = (colorType == 0) ? 1 : (colorType == 2 ? 3 : (colorType == 3 ? 1 : (colorType == 4 ? 2 : (colorType == 6 ? 4 : 0))));
    if (channels == 0 || (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8 && bitDepth != 16)) {
        errOut = "Unsupported PNG color type or bit depth";
        return false;
    }

    size_t rowBytes = (static_cast<size_t>(width) * channels * bitDepth + 7) / 8;
    size_t expectedSize = (rowBytes + 1) * static_cast<size_t>(height);
    if (expectedSize > 32u * 1024u * 1024u) {
        errOut = "PNG too large";
        return false;
    }
    std::vector<uint8_t> raw;
    raw.reserve(expectedSize);
    if (!inflateZlib(idat.data(), idat.size(), raw, expectedSize) || raw.size() < expectedSize) {
        errOut = "PNG zlib decompression failed";
        return false;
    }

    int bpp = std::max(1, (channels * bitDepth + 7) / 8);
    std::vector<uint8_t> prev(rowBytes, 0), curr(rowBytes, 0);
    downscale = std::max(1, downscale);

    for (int row = 0; row < height; ++row) {
        const uint8_t* scan = &raw[static_cast<size_t>(row) * (rowBytes + 1)];
        uint8_t filter = scan[0];
        const uint8_t* srcRow = scan + 1;

        for (size_t i = 0; i < rowBytes; ++i) {
            uint8_t a = (i >= static_cast<size_t>(bpp)) ? curr[i - static_cast<size_t>(bpp)] : 0;
            uint8_t b = prev[i];
            uint8_t c = (i >= static_cast<size_t>(bpp)) ? prev[i - static_cast<size_t>(bpp)] : 0;
            uint8_t xbyte = srcRow[i];
            switch (filter) {
                case 0: curr[i] = xbyte; break;
                case 1: curr[i] = static_cast<uint8_t>(xbyte + a); break;
                case 2: curr[i] = static_cast<uint8_t>(xbyte + b); break;
                case 3: curr[i] = static_cast<uint8_t>(xbyte + ((a + b) >> 1)); break;
                case 4: curr[i] = static_cast<uint8_t>(xbyte + paethPred(a, b, c)); break;
                default: errOut = "Invalid PNG filter"; return false;
            }
        }

        if ((row % downscale) == 0) {
            int dy = y + (row / downscale);
            for (int col = 0; col < width; col += downscale) {
                uint8_t r = 0, g = 0, b = 0, a = 255;
                if (bitDepth < 8) {
                    int pxPerByte = 8 / bitDepth;
                    int byteIdx = col / pxPerByte;
                    int shift = (pxPerByte - 1 - (col % pxPerByte)) * bitDepth;
                    uint8_t mask = static_cast<uint8_t>((1u << bitDepth) - 1u);
                    uint8_t val = (curr[static_cast<size_t>(byteIdx)] >> shift) & mask;
                    if (colorType == 3) {
                        if (static_cast<size_t>(val) * 3 + 2 < plte.size()) {
                            r = plte[val * 3]; g = plte[val * 3 + 1]; b = plte[val * 3 + 2];
                        }
                        if (val < trns.size()) a = trns[val];
                    } else {
                        uint8_t scaled = static_cast<uint8_t>((val * 255) / mask);
                        r = g = b = scaled;
                        if (trns.size() >= 2 && val == trns[1]) a = 0;
                    }
                } else {
                    int step = (bitDepth == 16) ? 2 : 1;
                    size_t off = static_cast<size_t>(col) * channels * step;
                    if (colorType == 0) {
                        r = g = b = curr[off];
                        if (trns.size() >= 2 && curr[off] == trns[1]) a = 0;
                    } else if (colorType == 2) {
                        r = curr[off]; g = curr[off + step]; b = curr[off + 2 * step];
                        if (trns.size() >= 6 && r == trns[1] && g == trns[3] && b == trns[5]) a = 0;
                    } else if (colorType == 3) {
                        uint8_t idx = curr[off];
                        if (static_cast<size_t>(idx) * 3 + 2 < plte.size()) {
                            r = plte[idx * 3]; g = plte[idx * 3 + 1]; b = plte[idx * 3 + 2];
                        }
                        if (idx < trns.size()) a = trns[idx];
                    } else if (colorType == 4) {
                        r = g = b = curr[off];
                        a = curr[off + step];
                    } else if (colorType == 6) {
                        r = curr[off]; g = curr[off + step]; b = curr[off + 2 * step]; a = curr[off + 3 * step];
                    }
                }
                fbBlendPixel(dst, dw, dh, x + (col / downscale), dy, r, g, b, a);
            }
        }
        std::swap(prev, curr);
    }
    return true;
}

bool fbDrawImageFile(std::vector<uint32_t>& dst, int dw, int dh,
                     const std::string& hostPath, int x, int y, int downscale, std::string& errOut) {
    std::ifstream f(hostPath, std::ios::binary);
    if (!f) { errOut = "Cannot open image file"; return false; }
    uint8_t magic[8]{};
    f.read(reinterpret_cast<char*>(magic), sizeof(magic));
    f.close();

    if (magic[0] == 0x89 && magic[1] == 'P' && magic[2] == 'N' && magic[3] == 'G') {
        return fbDrawPNGFile(dst, dw, dh, hostPath, x, y, downscale, errOut);
    }
    if (magic[0] == 'B' && magic[1] == 'M') {
        return fbDrawBMPFile(dst, dw, dh, hostPath, x, y, errOut);
    }
    if (magic[0] == 0xFF && magic[1] == 0xD8) {
#ifdef KRYON_HAS_STB_IMAGE
        int iw = 0, ih = 0, ic = 0;
        unsigned char* pixels = stbi_load(hostPath.c_str(), &iw, &ih, &ic, 4);
        if (!pixels) { errOut = "JPEG decode failed"; return false; }
        downscale = std::max(1, downscale);
        for (int row = 0; row < ih; row += downscale) {
            for (int col = 0; col < iw; col += downscale) {
                const unsigned char* p = pixels + (static_cast<size_t>(row) * iw + col) * 4;
                fbBlendPixel(dst, dw, dh, x + col / downscale, y + row / downscale, p[0], p[1], p[2], p[3]);
            }
        }
        stbi_image_free(pixels);
        return true;
#else
        (void)downscale;
        errOut = "JPEG decoding requires stb_image.h (PNG & BMP work natively)";
        return false;
#endif
    }
    errOut = "Unsupported image format";
    return false;
}

bool inspectImageFile(const std::string& hostPath, int& w, int& h, int& bpp, std::string& fmt, bool& hasAlpha) {
    std::ifstream f(hostPath, std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (buf.size() >= 24 && buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') {
        fmt = "PNG";
        w = static_cast<int>(readU32BE(&buf[16]));
        h = static_cast<int>(readU32BE(&buf[20]));
        uint8_t bitDepth = buf.size() > 24 ? buf[24] : 8;
        uint8_t colorType = buf.size() > 25 ? buf[25] : 2;
        hasAlpha = (colorType == 4 || colorType == 6);
        int channels = (colorType == 6) ? 4 : (colorType == 2 ? 3 : (colorType == 4 ? 2 : 1));
        bpp = bitDepth * channels;
        return true;
    }
    if (buf.size() >= 54 && buf[0] == 'B' && buf[1] == 'M') {
        fmt = "BMP";
        w = readI32LE(&buf[18]);
        h = std::abs(readI32LE(&buf[22]));
        bpp = readU16LE(&buf[28]);
        hasAlpha = (bpp == 32);
        return true;
    }
    if (buf.size() >= 4 && buf[0] == 0xFF && buf[1] == 0xD8) {
        fmt = "JPG";
        hasAlpha = false;
        size_t pos = 2;
        while (pos + 9 < buf.size()) {
            if (buf[pos] != 0xFF) { ++pos; continue; }
            uint8_t marker = buf[pos + 1];
            if (marker == 0xD9 || marker == 0xDA) break;
            if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) { pos += 2; continue; }
            uint16_t segLen = readU16BE(&buf[pos + 2]);
            if (segLen < 2) break;
            if ((marker >= 0xC0 && marker <= 0xC3) && pos + 9 < buf.size()) {
                uint8_t precision = buf[pos + 4];
                h = readU16BE(&buf[pos + 5]);
                w = readU16BE(&buf[pos + 7]);
                uint8_t comps = buf[pos + 9];
                bpp = precision * comps;
                return true;
            }
            pos += 2 + segLen;
        }
    }
    return false;
}

void r3dClear(Simulator& sim, uint32_t argb) {
    sim.ensureBuffers();
    fbFill(sim.frameBuffer3D, sim.logicalWidth, sim.logicalHeight, argb);
    std::fill(sim.zBuffer.begin(), sim.zBuffer.end(), 1e9f);
}

void r3dDrawLine(Simulator& sim, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t argb) {
    ProjVert p0 = projectPoint(sim.r3d, {x0, y0, z0});
    ProjVert p1 = projectPoint(sim.r3d, {x1, y1, z1});
    if (!p0.valid || !p1.valid) return;
    fbDrawLine(sim.frameBuffer3D, sim.logicalWidth, sim.logicalHeight,
               static_cast<int>(std::lround(p0.sx)), static_cast<int>(std::lround(p0.sy)),
               static_cast<int>(std::lround(p1.sx)), static_cast<int>(std::lround(p1.sy)), argb);
}

void r3dDrawTriangle(Simulator& sim, float x0, float y0, float z0,
                     float x1, float y1, float z1,
                     float x2, float y2, float z2, uint32_t argb, bool filled) {
    Vec3 v0{x0, y0, z0}, v1{x1, y1, z1}, v2{x2, y2, z2};
    ProjVert p0 = projectPoint(sim.r3d, v0);
    ProjVert p1 = projectPoint(sim.r3d, v1);
    ProjVert p2 = projectPoint(sim.r3d, v2);
    if (!p0.valid || !p1.valid || !p2.valid) return;

    if (!filled) {
        fbDrawTriangle(sim.frameBuffer3D, sim.logicalWidth, sim.logicalHeight,
                       static_cast<int>(std::lround(p0.sx)), static_cast<int>(std::lround(p0.sy)),
                       static_cast<int>(std::lround(p1.sx)), static_cast<int>(std::lround(p1.sy)),
                       static_cast<int>(std::lround(p2.sx)), static_cast<int>(std::lround(p2.sy)), argb);
        return;
    }

    float area2 = (p1.sx - p0.sx) * (p2.sy - p0.sy) - (p1.sy - p0.sy) * (p2.sx - p0.sx);
    if (area2 <= 0.0f) return;

    Vec3 normal = vNorm(vCross(vSub(v1, v0), vSub(v2, v0)));
    Vec3 lightDir = vNorm({-sim.r3d.lightX, -sim.r3d.lightY, -sim.r3d.lightZ});
    float ndotl = std::max(0.0f, vDot(normal, lightDir));
    float intensity = std::clamp(sim.r3d.ambient + sim.r3d.diffuse * ndotl, 0.0f, 1.0f);
    float avgZ = (p0.vz + p1.vz + p2.vz) / 3.0f;
    uint32_t shaded = shadeAndFogColor(sim.r3d, argb, intensity, avgZ);
    rasterTriangleZ(sim, p0, p1, p2, shaded);
}

void r3dDrawBox(Simulator& sim, float cx, float cy, float cz,
                float sx, float sy, float sz,
                float rx, float ry, float rz, uint32_t argb, bool filled) {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    Vec3 verts[8] = {
        {-hx, -hy, -hz}, {+hx, -hy, -hz}, {+hx, +hy, -hz}, {-hx, +hy, -hz},
        {-hx, -hy, +hz}, {+hx, -hy, +hz}, {+hx, +hy, +hz}, {-hx, +hy, +hz}
    };
    for (auto& v : verts) {
        v = rotateXYZ(v, rx, ry, rz);
        v.x += cx; v.y += cy; v.z += cz;
    }
    static const int tris[12][3] = {
        {3, 2, 1}, {3, 1, 0},
        {6, 7, 4}, {6, 4, 5},
        {7, 3, 0}, {7, 0, 4},
        {2, 6, 5}, {2, 5, 1},
        {7, 6, 2}, {7, 2, 3},
        {0, 1, 5}, {0, 5, 4}
    };
    for (const auto& t : tris) {
        const Vec3& a = verts[t[0]];
        const Vec3& b = verts[t[1]];
        const Vec3& c = verts[t[2]];
        r3dDrawTriangle(sim, a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, argb, filled);
    }
}

void r3dDrawCube(Simulator& sim, float cx, float cy, float cz, float size,
                 float rx, float ry, float rz, uint32_t argb, bool wireframe) {
    r3dDrawBox(sim, cx, cy, cz, size, size, size, rx, ry, rz, argb, !wireframe);
}

void r3dDrawBillboard(Simulator& sim, float x, float y, float z, float w, float h, uint32_t argb) {
    ProjVert p = projectPoint(sim.r3d, {x, y, z});
    if (!p.valid) return;
    float tanHalf = std::tan((sim.r3d.fov * 0.5f) * KRYON_PI / 180.0f);
    float scalePx = (0.5f * sim.r3d.vpH) / (std::max(0.05f, p.vz) * std::max(1e-4f, tanHalf));
    int pw = std::max(1, static_cast<int>(std::lround(w * scalePx)));
    int ph = std::max(1, static_cast<int>(std::lround(h * scalePx)));
    int sx = static_cast<int>(std::lround(p.sx)) - pw / 2;
    int sy = static_cast<int>(std::lround(p.sy)) - ph / 2;

    int x0 = std::max(0, sx), x1 = std::min(sim.logicalWidth - 1, sx + pw - 1);
    int y0 = std::max(0, sy), y1 = std::min(sim.logicalHeight - 1, sy + ph - 1);
    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            size_t idx = static_cast<size_t>(py) * sim.logicalWidth + px;
            if (p.vz < sim.zBuffer[idx]) {
                sim.zBuffer[idx] = p.vz;
                sim.frameBuffer3D[idx] = argb;
            }
        }
    }
}