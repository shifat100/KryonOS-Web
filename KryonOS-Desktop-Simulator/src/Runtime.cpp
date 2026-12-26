#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "Simulator.h"
#include <cstdlib>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef _WIN32
#define KRYON_STAT _stat64
#define KRYON_STAT_T struct _stat64
#else
#define KRYON_STAT stat
#define KRYON_STAT_T struct stat
#endif

namespace fs = std::filesystem;

Simulator* gSim = nullptr;



namespace {
constexpr double KRYON_PI_D = 3.14159265358979323846;
constexpr const char* ABORT_TOKEN = "__KRYON_SIM_ABORT__";

bool g3dDirectDraw = false;
int gNextNotifId = 1;
bool gSpeakerMuted = false;

std::mt19937& simRng() {
    static std::mt19937 rng(std::random_device{}());
    return rng;
}

const std::array<float, 360>& sinLut() {
    static std::array<float, 360> lut = [] {
        std::array<float, 360> a{};
        for (int i = 0; i < 360; ++i) {
            a[static_cast<size_t>(i)] = static_cast<float>(std::sin(i * (KRYON_PI_D / 180.0)));
        }
        return a;
    }();
    return lut;
}

const std::array<float, 360>& cosLut() {
    static std::array<float, 360> lut = [] {
        std::array<float, 360> a{};
        for (int i = 0; i < 360; ++i) {
            a[static_cast<size_t>(i)] = static_cast<float>(std::cos(i * (KRYON_PI_D / 180.0)));
        }
        return a;
    }();
    return lut;
}

std::array<uint8_t, 32> sha256Raw(const uint8_t* data, size_t len) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t h[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    auto rotr = [](uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); };
    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56) msg.push_back(0x00);
    uint64_t bitLen = static_cast<uint64_t>(len) * 8ULL;
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFF));

    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[64]{};
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(msg[off + i * 4]) << 24) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(msg[off + i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], hh=h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = hh + S1 + ch + k[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;
            hh = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i) {
        out[i*4+0] = static_cast<uint8_t>((h[i] >> 24) & 0xFF);
        out[i*4+1] = static_cast<uint8_t>((h[i] >> 16) & 0xFF);
        out[i*4+2] = static_cast<uint8_t>((h[i] >> 8) & 0xFF);
        out[i*4+3] = static_cast<uint8_t>(h[i] & 0xFF);
    }
    return out;
}

std::string toHex(const uint8_t* p, size_t n) {
    static const char* hex = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        s.push_back(hex[(p[i] >> 4) & 0xF]);
        s.push_back(hex[p[i] & 0xF]);
    }
    return s;
}

std::string md5Stream(std::istream& is) {
    static const uint32_t k[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
        0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
        0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
        0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
        0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
    };
    static const uint32_t s[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    std::vector<uint8_t> msg((std::istreambuf_iterator<char>(is)), std::istreambuf_iterator<char>());
    uint64_t bitLen = static_cast<uint64_t>(msg.size()) * 8ULL;
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56) msg.push_back(0x00);
    for (int i = 0; i < 8; ++i) msg.push_back(static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFF));

    uint32_t a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
    auto rotl = [](uint32_t x, uint32_t n) { return (x << n) | (x >> (32 - n)); };
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t M[16]{};
        for (int i = 0; i < 16; ++i) {
            M[i] = static_cast<uint32_t>(msg[off + i*4]) |
                   (static_cast<uint32_t>(msg[off + i*4 + 1]) << 8) |
                   (static_cast<uint32_t>(msg[off + i*4 + 2]) << 16) |
                   (static_cast<uint32_t>(msg[off + i*4 + 3]) << 24);
        }
        uint32_t A = a0, B = b0, C = c0, D = d0;
        for (uint32_t i = 0; i < 64; ++i) {
            uint32_t F = 0, g = 0;
            if (i < 16)      { F = (B & C) | ((~B) & D); g = i; }
            else if (i < 32) { F = (D & B) | ((~D) & C); g = (5*i + 1) % 16; }
            else if (i < 48) { F = B ^ C ^ D;            g = (3*i + 5) % 16; }
            else             { F = C ^ (B | (~D));       g = (7*i) % 16; }
            uint32_t tmp = D;
            D = C; C = B;
            B = B + rotl(A + F + k[i] + M[g], s[i]);
            A = tmp;
        }
        a0 += A; b0 += B; c0 += C; d0 += D;
    }
    uint8_t digest[16];
    uint32_t parts[4] = {a0, b0, c0, d0};
    for (int i = 0; i < 4; ++i) {
        digest[i*4+0] = static_cast<uint8_t>(parts[i] & 0xFF);
        digest[i*4+1] = static_cast<uint8_t>((parts[i] >> 8) & 0xFF);
        digest[i*4+2] = static_cast<uint8_t>((parts[i] >> 16) & 0xFF);
        digest[i*4+3] = static_cast<uint8_t>((parts[i] >> 24) & 0xFF);
    }
    return toHex(digest, 16);
}

std::string base64Encode(const uint8_t* data, size_t len) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t n = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) n |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) n |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(tbl[(n >> 18) & 63]);
        out.push_back(tbl[(n >> 12) & 63]);
        out.push_back((i + 1 < len) ? tbl[(n >> 6) & 63] : '=');
        out.push_back((i + 2 < len) ? tbl[n & 63] : '=');
    }
    return out;
}

bool base64Decode(const std::string& in, std::vector<uint8_t>& out) {
    out.clear();
    uint32_t val = 0; int valb = -8;
    for (unsigned char c : in) {
        if (c == '=') break;
        int d = -1;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else if (std::isspace(c)) continue;
        else return false;
        val = (val << 6) + static_cast<uint32_t>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return true;
}

bool hexToBytes(const std::string& hex, std::vector<uint8_t>& out) {
    if ((hex.size() % 2) != 0) return false;
    out.clear();
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        auto hv = [](char ch) -> int {
            if (ch >= '0' && ch <= '9') return ch - '0';
            if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
            if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
            return -1;
        };
        int a = hv(hex[i]), b = hv(hex[i + 1]);
        if (a < 0 || b < 0) return false;
        out.push_back(static_cast<uint8_t>((a << 4) | b));
    }
    return true;
}

bool resolveVfsPath(const std::string& rawPath, fs::path& outHost, std::string& outDrive, bool createRoot = false) {
    if (!gSim) return false;
    std::string p = rawPath;
    std::replace(p.begin(), p.end(), '\\', '/');

    std::string drive = "local";
    std::string rel;
    if (p == "/local" || p.rfind("/local/", 0) == 0) {
        drive = "local";
        rel = (p.size() > 7) ? p.substr(7) : "";
    } else if (p == "/sd" || p.rfind("/sd/", 0) == 0) {
        drive = "sd";
        rel = (p.size() > 4) ? p.substr(4) : "";
    } else {
        if (!p.empty() && p[0] == '/') p.erase(p.begin());
        rel = p;
    }

    fs::path root = fs::absolute(fs::path(gSim->fsRoot) / drive).lexically_normal();
    if (createRoot) {
        std::error_code ec;
        fs::create_directories(root, ec);
    }

    std::vector<std::string> parts;
    std::stringstream ss(rel);
    std::string seg;
    while (std::getline(ss, seg, '/')) {
        if (seg.empty() || seg == ".") continue;
        if (seg == "..") {
            if (parts.empty()) return false;
            parts.pop_back();
        } else {
            parts.push_back(seg);
        }
    }

    fs::path resolved = root;
    for (const auto& s : parts) resolved /= s;
    outHost = resolved.lexically_normal();
    outDrive = "/" + drive;
    return true;
}

void pushUint8Array(duk_context* ctx, const uint8_t* data, size_t len) {
    void* buf = duk_push_fixed_buffer(ctx, len);
    if (len > 0 && data) std::memcpy(buf, data, len);
    duk_push_buffer_object(ctx, -1, 0, len, DUK_BUFOBJ_UINT8ARRAY);
    duk_remove(ctx, -2);
}

void checkAbort(duk_context* ctx) {
    if (gSim && (gSim->quitRequested || gSim->reloadRequested || gSim->exitRequested)) {
        gSim->abortTriggered = true;
        duk_push_string(ctx, ABORT_TOKEN);
        duk_throw(ctx);
    }
}

void ensureFsDirs() {
    if (!gSim) return;
    std::error_code ec;
    fs::create_directories(fs::path(gSim->fsRoot) / "local", ec);
    fs::create_directories(fs::path(gSim->fsRoot) / "sd", ec);
}

std::vector<uint32_t>& simDrawBuffer(int& w, int& h) {
    if (g3dDirectDraw) {
        gSim->ensureBuffers();
        w = gSim->logicalWidth;
        h = gSim->logicalHeight;
        return gSim->frameBuffer;
    }
    return gSim->activeBuffer(w, h);
}

std::string joinArgs(duk_context* ctx, int startIdx) {
    int n = duk_get_top(ctx);
    std::ostringstream oss;
    for (int i = startIdx; i < n; ++i) {
        if (i > startIdx) oss << " ";
        const char* s = duk_safe_to_string(ctx, i);
        oss << (s ? s : "undefined");
    }
    return oss.str();
}

duk_ret_t jsFalse(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 0); return 1; }
duk_ret_t jsEmptyArray(duk_context* ctx) { (void)ctx; duk_push_array(ctx); return 1; }
duk_ret_t jsIpcNoop(duk_context* ctx) { (void)ctx; return 0; }

// ---------------- System / Graphics / Display ----------------
duk_ret_t jsPrint(duk_context* ctx) {
    if (gSim) gSim->log(joinArgs(ctx, 0));
    return 0;
}

duk_ret_t jsConsoleInfo(duk_context* ctx) {
    if (gSim) gSim->log("[INFO] " + joinArgs(ctx, 0));
    return 0;
}

duk_ret_t jsConsoleWarn(duk_context* ctx) {
    if (gSim) gSim->log("[WARN] " + joinArgs(ctx, 0));
    return 0;
}

duk_ret_t jsConsoleError(duk_context* ctx) {
    if (gSim) gSim->log("[ERR] " + joinArgs(ctx, 0));
    return 0;
}

duk_ret_t jsConsoleDebug(duk_context* ctx) {
    if (gSim) gSim->log("[DEBUG] " + joinArgs(ctx, 0));
    return 0;
}

duk_ret_t jsWidth(duk_context* ctx) {
    duk_push_int(ctx, gSim ? gSim->logicalWidth : 240);
    return 1;
}

duk_ret_t jsHeight(duk_context* ctx) {
    duk_push_int(ctx, gSim ? gSim->logicalHeight : 320);
    return 1;
}

duk_ret_t jsMillis(duk_context* ctx) {
    duk_push_number(ctx, static_cast<double>(SDL_GetTicks()));
    return 1;
}

duk_ret_t jsMicros(duk_context* ctx) {
    static auto t0 = std::chrono::steady_clock::now();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - t0).count();
    duk_push_number(ctx, static_cast<double>(static_cast<uint32_t>(us)));
    return 1;
}

duk_ret_t jsFreeHeap(duk_context* ctx) {
    duk_push_int(ctx, 96 * 1024);
    return 1;
}

duk_ret_t jsIsRunning(duk_context* ctx) {
    bool ok = gSim && !gSim->quitRequested && !gSim->reloadRequested && !gSim->exitRequested && !gSim->abortTriggered;
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}

duk_ret_t jsDelay(duk_context* ctx) {
    int ms = std::max(0, duk_get_int_default(ctx, 0, 0));
    duk_gc(ctx, 0);
    if (!gSim) return 0;

    Uint32 start = SDL_GetTicks();
    do {
        gSim->pumpEvents();
        tickKryonSubsystems(ctx);
        gSim->render();
        checkAbort(ctx);
        Uint32 elapsed = SDL_GetTicks() - start;
        if (elapsed >= static_cast<Uint32>(ms)) break;
        Uint32 rem = static_cast<Uint32>(ms) - elapsed;
#ifdef __EMSCRIPTEN__
        emscripten_sleep(std::min<Uint32>(rem, 16u));
#else
        SDL_Delay(std::min<Uint32>(rem, 16u));
#endif
    } while ((SDL_GetTicks() - start) < static_cast<Uint32>(ms));
    return 0;
}

duk_ret_t jsDelayMicroseconds(duk_context* ctx) {
    int us = std::max(0, duk_get_int_default(ctx, 0, 0));
    auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now() - start).count() < us) {}
    return 0;
}

duk_ret_t jsExit(duk_context* ctx) {
    if (gSim) {
        gSim->status = "App exited (F5 to restart)";
        gSim->exitRequested = true;
    }
    checkAbort(ctx);
    return 0;
}

duk_ret_t jsSysRestart(duk_context* ctx) {
    if (gSim) gSim->reloadRequested = true;
    checkAbort(ctx);
    return 0;
}

duk_ret_t jsSysTemp(duk_context* ctx) { duk_push_number(ctx, 36.5); return 1; }
duk_ret_t jsSysHasTemp(duk_context* ctx) { duk_push_boolean(ctx, 1); return 1; }

duk_ret_t jsSysGetInfo(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_int(ctx, 320 * 1024); duk_put_prop_string(ctx, -2, "totalRAM");
    duk_push_int(ctx, 96 * 1024);  duk_put_prop_string(ctx, -2, "freeRAM");
    duk_push_int(ctx, 84 * 1024);  duk_put_prop_string(ctx, -2, "minFreeRAM");
    duk_push_int(ctx, 64 * 1024);  duk_put_prop_string(ctx, -2, "maxAllocRAM");
    duk_push_int(ctx, 240);        duk_put_prop_string(ctx, -2, "cpuFreqMHz");
    duk_push_string(ctx, "ESP32-S3 (Simulated)"); duk_put_prop_string(ctx, -2, "chipModel");
    const char* board = gSim ? gSim->boardProfile.c_str() : "ESP32-S3";
    duk_push_string(ctx, board); duk_put_prop_string(ctx, -2, "deviceName");
    duk_push_string(ctx, board); duk_put_prop_string(ctx, -2, "boardModel");
    duk_push_int(ctx, 2);        duk_put_prop_string(ctx, -2, "chipCores");
    duk_push_int(ctx, 1);        duk_put_prop_string(ctx, -2, "chipRevision");
    duk_push_int(ctx, 16 * 1024 * 1024); duk_put_prop_string(ctx, -2, "flashSize");
    duk_push_number(ctx, static_cast<double>(SDL_GetTicks())); duk_put_prop_string(ctx, -2, "uptimeMs");
    return 1;
}

duk_ret_t jsSysGetTime(duk_context* ctx) {
    std::time_t now = std::time(nullptr);
    std::tm* lt = std::localtime(&now);
    char buf[16] = "00:00";
    if (lt) std::snprintf(buf, sizeof(buf), "%02d:%02d", lt->tm_hour, lt->tm_min);
    duk_push_string(ctx, buf);
    return 1;
}
duk_ret_t jsSysGetSeconds(duk_context* ctx) {
    std::time_t now = std::time(nullptr); std::tm* lt = std::localtime(&now);
    duk_push_int(ctx, lt ? lt->tm_sec : 0); return 1;
}
duk_ret_t jsSysGetDate(duk_context* ctx) {
    std::time_t now = std::time(nullptr); std::tm* lt = std::localtime(&now);
    char buf[48] = "01/01/2026";
    if (lt) std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d", lt->tm_mday, lt->tm_mon + 1, lt->tm_year + 1900);
    duk_push_string(ctx, buf); return 1;
}
duk_ret_t jsSysGetYear(duk_context* ctx) {
    std::time_t now = std::time(nullptr); std::tm* lt = std::localtime(&now);
    duk_push_int(ctx, lt ? (lt->tm_year + 1900) : 2026); return 1;
}
duk_ret_t jsSysGetMonth(duk_context* ctx) {
    std::time_t now = std::time(nullptr); std::tm* lt = std::localtime(&now);
    duk_push_int(ctx, lt ? (lt->tm_mon + 1) : 1); return 1;
}
duk_ret_t jsSysGetDay(duk_context* ctx) {
    std::time_t now = std::time(nullptr); std::tm* lt = std::localtime(&now);
    duk_push_int(ctx, lt ? lt->tm_mday : 1); return 1;
}
duk_ret_t jsSysGetTimezone(duk_context* ctx) { duk_push_string(ctx, "UTC+6"); return 1; }

duk_ret_t jsSysVersion(duk_context* ctx) { duk_push_string(ctx, "3.0.0"); return 1; }
duk_ret_t jsSysApiLevel(duk_context* ctx) { duk_push_int(ctx, 3); return 1; }
duk_ret_t jsSysBoard(duk_context* ctx) {
    duk_push_string(ctx, gSim ? gSim->boardProfile.c_str() : "ESP32-S3");
    return 1;
}
duk_ret_t jsSysGc(duk_context* ctx) { duk_gc(ctx, 0); return 0; }

duk_ret_t jsSysColor565(duk_context* ctx) {
    uint32_t r = static_cast<uint32_t>(std::clamp(duk_get_int_default(ctx, 0, 0), 0, 255));
    uint32_t g = static_cast<uint32_t>(std::clamp(duk_get_int_default(ctx, 1, 0), 0, 255));
    uint32_t b = static_cast<uint32_t>(std::clamp(duk_get_int_default(ctx, 2, 0), 0, 255));
    uint32_t c565 = ((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3);
    duk_push_uint(ctx, c565);
    return 1;
}

duk_ret_t jsSysColor(duk_context* ctx) {
    int argc = duk_get_top(ctx);
    if (argc >= 3) {
        return jsSysColor565(ctx);
    }
    if (argc >= 1) {
        if (duk_is_string(ctx, 0)) {
            const char* s = duk_get_string(ctx, 0);
            if (s && s[0] == '#') ++s;
            uint32_t hex = 0;
            size_t len = 0;
            while (s && s[len] && std::isxdigit(static_cast<unsigned char>(s[len]))) {
                char ch = static_cast<char>(std::tolower(static_cast<unsigned char>(s[len])));
                uint32_t d = (ch >= '0' && ch <= '9') ? static_cast<uint32_t>(ch - '0')
                                                      : static_cast<uint32_t>(ch - 'a' + 10);
                hex = (hex << 4) | d;
                ++len;
            }
            uint32_t r = (len == 3) ? (((hex >> 8) & 0xFu) * 17u) : ((hex >> 16) & 0xFFu);
            uint32_t g = (len == 3) ? (((hex >> 4) & 0xFu) * 17u) : ((hex >> 8) & 0xFFu);
            uint32_t b = (len == 3) ? ((hex & 0xFu) * 17u) : (hex & 0xFFu);
            duk_push_uint(ctx, ((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
            return 1;
        }
        uint32_t c = duk_to_uint32(ctx, 0);
        if (c > 0xFFFFu) {
            uint32_t r = (c >> 16) & 0xFFu;
            uint32_t g = (c >> 8) & 0xFFu;
            uint32_t b = c & 0xFFu;
            c = ((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3);
        }
        duk_push_uint(ctx, c);
        return 1;
    }
    duk_push_uint(ctx, 0);
    return 1;
}

duk_ret_t jsDrawFastHLine(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1), rw = duk_to_int(ctx, 2);
    if (rw <= 0) return 0;
    uint32_t col = duk_get_top(ctx) > 3 ? decodeKryonColor(duk_to_uint32(ctx, 3)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillRect(buf, w, h, x, y, rw, 1, col);
    return 0;
}

duk_ret_t jsDrawFastVLine(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1), rh = duk_to_int(ctx, 2);
    if (rh <= 0) return 0;
    uint32_t col = duk_get_top(ctx) > 3 ? decodeKryonColor(duk_to_uint32(ctx, 3)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillRect(buf, w, h, x, y, 1, rh, col);
    return 0;
}

duk_ret_t jsSysRandom(duk_context* ctx) {
    if (duk_get_top(ctx) > 0 && duk_is_number(ctx, 0)) {
        int mx = std::max(1, duk_to_int(ctx, 0));
        std::uniform_int_distribution<int> d(0, mx - 1);
        duk_push_int(ctx, d(simRng()));
        return 1;
    }
    std::uniform_real_distribution<double> d(0.0, 1.0);
    duk_push_number(ctx, d(simRng()));
    return 1;
}

duk_ret_t jsFillScreen(duk_context* ctx) {
    if (!gSim) return 0;
    uint32_t c = static_cast<uint32_t>(duk_to_uint32(ctx, 0));
    uint32_t argb = decodeKryonColor(c);
    gSim->background = SDL_Color{
        static_cast<Uint8>((argb >> 16) & 255),
        static_cast<Uint8>((argb >> 8) & 255),
        static_cast<Uint8>(argb & 255), 255
    };
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFill(buf, w, h, argb);
    return 0;
}

duk_ret_t jsSetTextColor(duk_context* ctx) {
    if (!gSim) return 0;
    uint32_t fg = decodeKryonColor(static_cast<uint32_t>(duk_to_uint32(ctx, 0)));
    gSim->fgColorARGB = fg;
    gSim->textColor = SDL_Color{
        static_cast<Uint8>((fg >> 16) & 255),
        static_cast<Uint8>((fg >> 8) & 255),
        static_cast<Uint8>(fg & 255), 255
    };
    if (duk_get_top(ctx) > 1 && !duk_is_undefined(ctx, 1)) {
        gSim->bgColorARGB = decodeKryonColor(static_cast<uint32_t>(duk_to_uint32(ctx, 1)));
        gSim->textHasBg = true;
    } else {
        gSim->textHasBg = false;
    }
    return 0;
}

duk_ret_t jsSetTextSize(duk_context* ctx) {
    if (gSim) gSim->textSize = std::max(1, duk_get_int_default(ctx, 0, 1));
    return 0;
}

duk_ret_t jsDrawString(duk_context* ctx) {
    if (!gSim) return 0;
    const char* s = duk_safe_to_string(ctx, 0);
    int x = duk_get_int_default(ctx, 1, 0);
    int y = duk_get_int_default(ctx, 2, 0);
    int scale = duk_get_top(ctx) > 3 ? std::max(1, duk_get_int_default(ctx, 3, gSim->textSize)) : gSim->textSize;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawString(buf, w, h, s ? s : "", x, y, scale, gSim->fgColorARGB, gSim->bgColorARGB, gSim->textHasBg);
    return 0;
}

duk_ret_t jsTextWidth(duk_context* ctx) {
    const char* s = duk_safe_to_string(ctx, 0);
    int scale = duk_get_top(ctx) > 1 ? std::max(1, duk_get_int_default(ctx, 1, 1))
                                     : (gSim ? gSim->textSize : 1);
    duk_push_int(ctx, fbTextWidth(s ? s : "", scale));
    return 1;
}

duk_ret_t jsTextHeight(duk_context* ctx) {
    int scale = duk_get_top(ctx) > 0 ? std::max(1, duk_get_int_default(ctx, 0, 1))
                                     : (gSim ? gSim->textSize : 1);
    duk_push_int(ctx, fbTextHeight(scale));
    return 1;
}

duk_ret_t jsDisplaySetRotation(duk_context* ctx) {
    if (!gSim) return 0;
    int r = ((duk_to_int(ctx, 0) % 4) + 4) % 4;
    bool wasLand = (gSim->rotation % 2) == 1;
    bool isLand = (r % 2) == 1;
    gSim->rotation = r;
    if (wasLand != isLand) {
        gSim->resizeScreen(gSim->logicalHeight, gSim->logicalWidth);
    }
    return 0;
}

duk_ret_t jsDisplayGetRotation(duk_context* ctx) {
    duk_push_int(ctx, gSim ? gSim->rotation : 0);
    return 1;
}

duk_ret_t jsDisplaySetOrientation(duk_context* ctx) {
    if (!gSim) return 0;
    std::string mode = duk_safe_to_string(ctx, 0);
    std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    bool wantLand = (mode == "landscape");
    bool isLand = gSim->logicalWidth > gSim->logicalHeight;
    if (wantLand != isLand) {
        gSim->rotation = (gSim->rotation + 1) % 4;
        gSim->resizeScreen(gSim->logicalHeight, gSim->logicalWidth);
    }
    return 0;
}

duk_ret_t jsDisplayGetOrientation(duk_context* ctx) {
    bool isLand = gSim && (gSim->logicalWidth > gSim->logicalHeight);
    duk_push_string(ctx, isLand ? "landscape" : "portrait");
    return 1;
}

duk_ret_t jsDrawPixel(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1);
    uint32_t col = duk_get_top(ctx) > 2 ? decodeKryonColor(duk_to_uint32(ctx, 2)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbSetPixel(buf, w, h, x, y, col);
    return 0;
}

duk_ret_t jsDrawLine(duk_context* ctx) {
    if (!gSim) return 0;
    int x0 = duk_to_int(ctx, 0), y0 = duk_to_int(ctx, 1);
    int x1 = duk_to_int(ctx, 2), y1 = duk_to_int(ctx, 3);
    uint32_t col = duk_get_top(ctx) > 4 ? decodeKryonColor(duk_to_uint32(ctx, 4)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawLine(buf, w, h, x0, y0, x1, y1, col);
    return 0;
}

duk_ret_t jsDrawRect(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1);
    int rw = duk_to_int(ctx, 2), rh = duk_to_int(ctx, 3);
    uint32_t col = duk_get_top(ctx) > 4 ? decodeKryonColor(duk_to_uint32(ctx, 4)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawRect(buf, w, h, x, y, rw, rh, col);
    return 0;
}

duk_ret_t jsFillRect(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1);
    int rw = duk_to_int(ctx, 2), rh = duk_to_int(ctx, 3);
    uint32_t col = duk_get_top(ctx) > 4 ? decodeKryonColor(duk_to_uint32(ctx, 4)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillRect(buf, w, h, x, y, rw, rh, col);
    return 0;
}

duk_ret_t jsDrawRoundRect(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1);
    int rw = duk_to_int(ctx, 2), rh = duk_to_int(ctx, 3), r = duk_to_int(ctx, 4);
    uint32_t col = duk_get_top(ctx) > 5 ? decodeKryonColor(duk_to_uint32(ctx, 5)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawRoundRect(buf, w, h, x, y, rw, rh, r, col);
    return 0;
}

duk_ret_t jsFillRoundRect(duk_context* ctx) {
    if (!gSim) return 0;
    int x = duk_to_int(ctx, 0), y = duk_to_int(ctx, 1);
    int rw = duk_to_int(ctx, 2), rh = duk_to_int(ctx, 3), r = duk_to_int(ctx, 4);
    uint32_t col = duk_get_top(ctx) > 5 ? decodeKryonColor(duk_to_uint32(ctx, 5)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillRoundRect(buf, w, h, x, y, rw, rh, r, col);
    return 0;
}

duk_ret_t jsDrawCircle(duk_context* ctx) {
    if (!gSim) return 0;
    int cx = duk_to_int(ctx, 0), cy = duk_to_int(ctx, 1), r = duk_to_int(ctx, 2);
    uint32_t col = duk_get_top(ctx) > 3 ? decodeKryonColor(duk_to_uint32(ctx, 3)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawCircle(buf, w, h, cx, cy, r, col);
    return 0;
}

duk_ret_t jsFillCircle(duk_context* ctx) {
    if (!gSim) return 0;
    int cx = duk_to_int(ctx, 0), cy = duk_to_int(ctx, 1), r = duk_to_int(ctx, 2);
    uint32_t col = duk_get_top(ctx) > 3 ? decodeKryonColor(duk_to_uint32(ctx, 3)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillCircle(buf, w, h, cx, cy, r, col);
    return 0;
}

duk_ret_t jsDrawEllipseImpl(duk_context* ctx, bool filled) {
    if (!gSim) return 0;
    int cx = duk_to_int(ctx, 0), cy = duk_to_int(ctx, 1);
    int rx = std::max(0, duk_to_int(ctx, 2)), ry = std::max(0, duk_to_int(ctx, 3));
    uint32_t col = duk_get_top(ctx) > 4 ? decodeKryonColor(duk_to_uint32(ctx, 4)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    if (rx == 0 || ry == 0) { fbSetPixel(buf, w, h, cx, cy, col); return 0; }
    for (int dy = -ry; dy <= ry; ++dy) {
        double ratio = static_cast<double>(dy) / ry;
        int dx = static_cast<int>(std::floor(rx * std::sqrt(std::max(0.0, 1.0 - ratio * ratio))));
        if (filled) {
            fbDrawLine(buf, w, h, cx - dx, cy + dy, cx + dx, cy + dy, col);
        } else {
            fbSetPixel(buf, w, h, cx - dx, cy + dy, col);
            fbSetPixel(buf, w, h, cx + dx, cy + dy, col);
        }
    }
    return 0;
}
duk_ret_t jsDrawEllipse(duk_context* ctx) { return jsDrawEllipseImpl(ctx, false); }
duk_ret_t jsFillEllipse(duk_context* ctx) { return jsDrawEllipseImpl(ctx, true); }

duk_ret_t jsDrawTriangle(duk_context* ctx) {
    if (!gSim) return 0;
    int x0 = duk_to_int(ctx, 0), y0 = duk_to_int(ctx, 1);
    int x1 = duk_to_int(ctx, 2), y1 = duk_to_int(ctx, 3);
    int x2 = duk_to_int(ctx, 4), y2 = duk_to_int(ctx, 5);
    uint32_t col = duk_get_top(ctx) > 6 ? decodeKryonColor(duk_to_uint32(ctx, 6)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbDrawTriangle(buf, w, h, x0, y0, x1, y1, x2, y2, col);
    return 0;
}

duk_ret_t jsFillTriangle(duk_context* ctx) {
    if (!gSim) return 0;
    int x0 = duk_to_int(ctx, 0), y0 = duk_to_int(ctx, 1);
    int x1 = duk_to_int(ctx, 2), y1 = duk_to_int(ctx, 3);
    int x2 = duk_to_int(ctx, 4), y2 = duk_to_int(ctx, 5);
    uint32_t col = duk_get_top(ctx) > 6 ? decodeKryonColor(duk_to_uint32(ctx, 6)) : gSim->fgColorARGB;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    fbFillTriangle(buf, w, h, x0, y0, x1, y1, x2, y2, col);
    return 0;
}

duk_ret_t jsCreateSprite(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    int sw = std::clamp(duk_to_int(ctx, 0), 1, 1200);
    int sh = std::clamp(duk_to_int(ctx, 1), 1, 1200);
    gSim->spriteWidth = sw;
    gSim->spriteHeight = sh;
    gSim->spriteBuffer.assign(static_cast<size_t>(sw) * sh, 0xFF000000u);
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsBindSprite(duk_context* ctx) {
    if (!gSim) return 0;
    bool enable = duk_to_boolean(ctx, 0) != 0;
    gSim->spriteBound = enable && !gSim->spriteBuffer.empty();
    return 0;
}

duk_ret_t jsPushSprite(duk_context* ctx) {
    if (!gSim || gSim->spriteBuffer.empty()) return 0;
    int x = duk_get_int_default(ctx, 0, 0);
    int y = duk_get_int_default(ctx, 1, 0);
    bool hasTransparent = duk_get_top(ctx) > 2 && !duk_is_undefined(ctx, 2);
    uint32_t transArgb = hasTransparent ? decodeKryonColor(duk_to_uint32(ctx, 2)) : 0;

    gSim->ensureBuffers();
    auto& dst = (gSim->r3d.active && !g3dDirectDraw) ? gSim->frameBuffer3D : gSim->frameBuffer;
    fbBlitSprite(dst, gSim->logicalWidth, gSim->logicalHeight,
                 gSim->spriteBuffer, gSim->spriteWidth, gSim->spriteHeight,
                 x, y, hasTransparent, transArgb);
    return 0;
}

duk_ret_t jsDeleteSprite(duk_context* ctx) {
    (void)ctx;
    if (!gSim) return 0;
    gSim->spriteBuffer.clear();
    gSim->spriteWidth = 0;
    gSim->spriteHeight = 0;
    gSim->spriteBound = false;
    return 0;
}

// ---------------- Display Image (v3.0.0) ----------------
duk_ret_t jsDrawBMP(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    const char* rawPath = duk_safe_to_string(ctx, 0);
    int x = duk_get_int_default(ctx, 1, 0);
    int y = duk_get_int_default(ctx, 2, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(rawPath ? rawPath : "", host, drive)) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    std::string err;
    bool ok = fbDrawBMPFile(buf, w, h, host.string(), x, y, err);
    if (!ok) gSim->log("Display.drawBMP: " + err);
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}

duk_ret_t jsDrawImageV3(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    const char* rawPath = duk_safe_to_string(ctx, 0);
    int x = duk_get_int_default(ctx, 1, 0);
    int y = duk_get_int_default(ctx, 2, 0);
    int downscale = 1;
    bool autoFit = false;
    int maxW = gSim->logicalWidth, maxH = gSim->logicalHeight;

    if (duk_get_top(ctx) > 3) {
        if (duk_is_number(ctx, 3)) {
            downscale = std::max(1, duk_to_int(ctx, 3));
        } else if (duk_is_object(ctx, 3)) {
            duk_get_prop_string(ctx, 3, "downscale");
            if (duk_is_number(ctx, -1)) downscale = std::max(1, duk_to_int(ctx, -1));
            duk_pop(ctx);
            duk_get_prop_string(ctx, 3, "scale");
            if (duk_is_number(ctx, -1)) downscale = std::max(1, duk_to_int(ctx, -1));
            duk_pop(ctx);
            duk_get_prop_string(ctx, 3, "autoFit");
            if (duk_is_boolean(ctx, -1)) autoFit = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);
            duk_get_prop_string(ctx, 3, "maxWidth");
            if (duk_is_number(ctx, -1)) maxW = std::max(1, duk_to_int(ctx, -1));
            duk_pop(ctx);
            duk_get_prop_string(ctx, 3, "maxHeight");
            if (duk_is_number(ctx, -1)) maxH = std::max(1, duk_to_int(ctx, -1));
            duk_pop(ctx);
        }
    }
    fs::path host; std::string drive;
    if (!resolveVfsPath(rawPath ? rawPath : "", host, drive)) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    if (autoFit) {
        int iw = 0, ih = 0, bpp = 0; std::string fmt; bool ha = false;
        if (inspectImageFile(host.string(), iw, ih, bpp, fmt, ha)) {
            while ((iw / downscale) > maxW || (ih / downscale) > maxH) downscale *= 2;
        }
    }
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    std::string err;
    bool ok = fbDrawImageFile(buf, w, h, host.string(), x, y, downscale, err);
    if (!ok) gSim->log("Display.drawImage: " + err);
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}

duk_ret_t jsGetImageInfo(duk_context* ctx) {
    const char* rawPath = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    int w = 0, h = 0, bpp = 0;
    std::string fmt = "unknown";
    bool hasAlpha = false;
    bool ok = resolveVfsPath(rawPath ? rawPath : "", host, drive) &&
              inspectImageFile(host.string(), w, h, bpp, fmt, hasAlpha);

    duk_push_object(ctx);
    duk_push_boolean(ctx, ok ? 1 : 0);      duk_put_prop_string(ctx, -2, "valid");
    duk_push_int(ctx, w);                    duk_put_prop_string(ctx, -2, "width");
    duk_push_int(ctx, h);                    duk_put_prop_string(ctx, -2, "height");
    duk_push_int(ctx, bpp);                  duk_put_prop_string(ctx, -2, "bpp");
    duk_push_string(ctx, fmt.c_str());       duk_put_prop_string(ctx, -2, "type");
    duk_push_string(ctx, fmt.c_str());       duk_put_prop_string(ctx, -2, "format");
    duk_push_boolean(ctx, hasAlpha ? 1 : 0); duk_put_prop_string(ctx, -2, "hasAlpha");
    return 1;
}

// ---------------- Unified FS (/local & /sd) ----------------
duk_ret_t jsFsExists(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    duk_push_boolean(ctx, fs::exists(host, ec) ? 1 : 0);
    return 1;
}

duk_ret_t jsFsIsDir(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    duk_push_boolean(ctx, fs::is_directory(host, ec) ? 1 : 0);
    return 1;
}

duk_ret_t jsFsIsFile(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    duk_push_boolean(ctx, fs::is_regular_file(host, ec) ? 1 : 0);
    return 1;
}

duk_ret_t jsFsGetFileMD5(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_string(ctx, ""); return 1; }
    std::ifstream f(host, std::ios::binary);
    if (!f) { duk_push_string(ctx, ""); return 1; }
    duk_push_string(ctx, md5Stream(f).c_str());
    return 1;
}

duk_ret_t jsFsReadFile(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_null(ctx); return 1; }
    std::ifstream f(host, std::ios::binary);
    if (!f) { duk_push_null(ctx); return 1; }
    std::ostringstream ss; ss << f.rdbuf();
    std::string content = ss.str();
    duk_push_lstring(ctx, content.data(), content.size());
    return 1;
}

duk_ret_t jsFsWriteImpl(duk_context* ctx, bool append) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive, true)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    fs::create_directories(host.parent_path(), ec);
    std::ios::openmode mode = std::ios::binary | (append ? std::ios::app : std::ios::trunc);
    std::ofstream f(host, mode);
    if (!f) { duk_push_boolean(ctx, 0); return 1; }

    if (duk_is_buffer_data(ctx, 1)) {
        duk_size_t len = 0;
        const char* p = static_cast<const char*>(duk_get_buffer_data(ctx, 1, &len));
        if (p && len > 0) f.write(p, static_cast<std::streamsize>(len));
    } else {
        duk_size_t len = 0;
        const char* s = duk_safe_to_lstring(ctx, 1, &len);
        if (s && len > 0) f.write(s, static_cast<std::streamsize>(len));
    }
    duk_push_boolean(ctx, f.good() ? 1 : 0);
    return 1;
}

duk_ret_t jsFsWriteFile(duk_context* ctx) { return jsFsWriteImpl(ctx, false); }
duk_ret_t jsFsAppendFile(duk_context* ctx) { return jsFsWriteImpl(ctx, true); }

duk_ret_t jsFsReadBinary(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_null(ctx); return 1; }
    std::ifstream f(host, std::ios::binary);
    if (!f) { duk_push_null(ctx); return 1; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    pushUint8Array(ctx, bytes.data(), bytes.size());
    return 1;
}

duk_ret_t jsFsReadChunk(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    int64_t offset = std::max<int64_t>(0, static_cast<int64_t>(duk_get_number_default(ctx, 1, 0)));
    int length = std::clamp(duk_get_int_default(ctx, 2, 1024), 0, 16384);
    bool asBinary = duk_get_boolean_default(ctx, 3, 0) != 0;

    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_null(ctx); return 1; }
    std::ifstream f(host, std::ios::binary);
    if (!f) { duk_push_null(ctx); return 1; }

    f.seekg(offset, std::ios::beg);
    if (!f.good()) {
        if (asBinary) pushUint8Array(ctx, nullptr, 0);
        else duk_push_string(ctx, "");
        return 1;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(length));
    f.read(reinterpret_cast<char*>(buf.data()), length);
    std::streamsize got = f.gcount();
    buf.resize(static_cast<size_t>(std::max<std::streamsize>(0, got)));

    if (asBinary) pushUint8Array(ctx, buf.data(), buf.size());
    else duk_push_lstring(ctx, reinterpret_cast<const char*>(buf.data()), buf.size());
    return 1;
}

duk_ret_t jsFsDeleteFile(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    duk_push_boolean(ctx, fs::remove(host, ec) ? 1 : 0);
    return 1;
}

duk_ret_t jsFsRenameFile(duk_context* ctx) {
    const char* a = duk_safe_to_string(ctx, 0);
    const char* b = duk_safe_to_string(ctx, 1);
    fs::path ha, hb; std::string da, db;
    if (!resolveVfsPath(a ? a : "", ha, da) || !resolveVfsPath(b ? b : "", hb, db, true)) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    std::error_code ec;
    fs::create_directories(hb.parent_path(), ec);
    fs::rename(ha, hb, ec);
    duk_push_boolean(ctx, !ec ? 1 : 0);
    return 1;
}

duk_ret_t jsFsCopyFile(duk_context* ctx) {
    const char* a = duk_safe_to_string(ctx, 0);
    const char* b = duk_safe_to_string(ctx, 1);
    fs::path ha, hb; std::string da, db;
    if (!resolveVfsPath(a ? a : "", ha, da) || !resolveVfsPath(b ? b : "", hb, db, true)) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    std::error_code ec;
    fs::create_directories(hb.parent_path(), ec);
    bool ok = fs::copy_file(ha, hb, fs::copy_options::overwrite_existing, ec);
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}

duk_ret_t jsFsGetFileSize(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_int(ctx, -1); return 1; }
    std::error_code ec;
    if (!fs::is_regular_file(host, ec)) { duk_push_int(ctx, -1); return 1; }
    duk_push_number(ctx, static_cast<double>(fs::file_size(host, ec)));
    return 1;
}

duk_ret_t jsFsMkdir(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive, true)) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    fs::create_directories(host, ec);
    duk_push_boolean(ctx, !ec ? 1 : 0);
    return 1;
}

duk_ret_t jsFsRmdir(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    bool recursive = duk_get_top(ctx) > 1 && (duk_to_boolean(ctx, 1) != 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_boolean(ctx, 0); return 1; }
    fs::path root = fs::absolute(fs::path(gSim->fsRoot) / drive.substr(1)).lexically_normal();
    if (host == root) { duk_push_boolean(ctx, 0); return 1; }
    std::error_code ec;
    if (!fs::is_directory(host, ec)) { duk_push_boolean(ctx, 0); return 1; }
    if (recursive) {
        duk_push_boolean(ctx, (fs::remove_all(host, ec) > 0 && !ec) ? 1 : 0);
    } else {
        duk_push_boolean(ctx, fs::remove(host, ec) ? 1 : 0);
    }
    return 1;
}

duk_ret_t jsFsListDir(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    duk_push_array(ctx);
    if (!resolveVfsPath(raw ? raw : "", host, drive)) return 1;
    std::error_code ec;
    if (!fs::is_directory(host, ec)) return 1;

    fs::path driveRoot = fs::absolute(fs::path(gSim->fsRoot) / drive.substr(1)).lexically_normal();
    std::error_code relEc;
    fs::path relDir = fs::relative(host, driveRoot, relEc);
    std::string relStr = (!relEc && relDir != ".") ? relDir.generic_string() : "";
    std::string vfsBase = drive + (relStr.empty() ? "" : "/" + relStr);

    duk_uarridx_t idx = 0;
    for (const auto& entry : fs::directory_iterator(host, ec)) {
        std::string fullVfs = vfsBase + "/" + entry.path().filename().string();
        duk_push_string(ctx, fullVfs.c_str());
        duk_put_prop_index(ctx, -2, idx++);
    }
    return 1;
}

duk_ret_t jsFsStat(duk_context* ctx) {
    const char* raw = duk_safe_to_string(ctx, 0);
    fs::path host; std::string drive;
    if (!resolveVfsPath(raw ? raw : "", host, drive)) { duk_push_null(ctx); return 1; }
    std::error_code ec;
    bool ex = fs::exists(host, ec);
    if (!ex) { duk_push_null(ctx); return 1; }
    bool isDir = fs::is_directory(host, ec);
    bool isFile = fs::is_regular_file(host, ec);
    uintmax_t sz = isFile ? fs::file_size(host, ec) : 0;
    int64_t mtime = 0;
    KRYON_STAT_T st{};
    if (KRYON_STAT(host.string().c_str(), &st) == 0) {
        mtime = static_cast<int64_t>(st.st_mtime);
    }
    duk_push_object(ctx);
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "exists");
    duk_push_boolean(ctx, isDir ? 1 : 0); duk_put_prop_string(ctx, -2, "isDirectory");
    duk_push_boolean(ctx, isFile ? 1 : 0); duk_put_prop_string(ctx, -2, "isFile");
    duk_push_number(ctx, static_cast<double>(sz)); duk_put_prop_string(ctx, -2, "size");
    duk_push_number(ctx, static_cast<double>(mtime)); duk_put_prop_string(ctx, -2, "mtime");
    duk_push_string(ctx, drive.substr(1).c_str()); duk_put_prop_string(ctx, -2, "drive");
    return 1;
}

// Replace jsFsPickImpl, jsFsPickFile, jsFsPickDir:
duk_ret_t jsFsPickImpl(duk_context* ctx, bool dirMode, bool forceResources = false) {
    if (!gSim) { duk_push_null(ctx); return 1; }
    std::string title = dirMode ? "Select Folder" : "Select File";
    std::string curVfs = "/local";
    std::vector<std::string> exts;
    bool allowDrives = true, showHidden = false, showCreate = false;
    bool withResources = forceResources;
    bool recursive = true;

    if (duk_get_top(ctx) > 0) {
        if (duk_is_array(ctx, 0)) {
            duk_size_t n = duk_get_length(ctx, 0);
            for (duk_size_t i = 0; i < n; ++i) {
                duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
                if (duk_is_string(ctx, -1)) exts.push_back(duk_to_string(ctx, -1));
                duk_pop(ctx);
            }
        } else if (duk_is_object(ctx, 0)) {
            duk_get_prop_string(ctx, 0, "title");
            if (duk_is_string(ctx, -1)) title = duk_to_string(ctx, -1);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "startPath");
            if (duk_is_string(ctx, -1)) curVfs = duk_to_string(ctx, -1);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "allowDrives");
            if (duk_is_boolean(ctx, -1)) allowDrives = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "showHidden");
            if (duk_is_boolean(ctx, -1)) showHidden = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "showCreate");
            if (duk_is_boolean(ctx, -1)) showCreate = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "withResources");
            if (duk_is_boolean(ctx, -1)) withResources = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "includeResources");
            if (duk_is_boolean(ctx, -1)) withResources = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "recursive");
            if (duk_is_boolean(ctx, -1)) recursive = (duk_to_boolean(ctx, -1) != 0);
            duk_pop(ctx);

            duk_get_prop_string(ctx, 0, "extensions");
            if (duk_is_array(ctx, -1)) {
                duk_size_t n = duk_get_length(ctx, -1);
                for (duk_size_t i = 0; i < n; ++i) {
                    duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(i));
                    if (duk_is_string(ctx, -1)) exts.push_back(duk_to_string(ctx, -1));
                    duk_pop(ctx);
                }
            }
            duk_pop(ctx);
        }
    }

    struct Entry { std::string name; std::string vfsPath; bool isDir; };
    auto loadEntries = [&](const std::string& vfsDir) {
        std::vector<Entry> list;
        fs::path host; std::string drive;
        if (!resolveVfsPath(vfsDir, host, drive)) return list;
        if (vfsDir != "/local" && vfsDir != "/sd") {
            size_t sl = vfsDir.find_last_of('/');
            std::string parent = (sl != std::string::npos && sl > 0) ? vfsDir.substr(0, sl) : drive;
            list.push_back({"..", parent, true});
        }
        std::error_code ec;
        if (fs::is_directory(host, ec)) {
            for (const auto& e : fs::directory_iterator(host, ec)) {
                std::string name = e.path().filename().string();
                if (!showHidden && !name.empty() && name[0] == '.') continue;
                bool isDir = e.is_directory(ec);
                if (dirMode && !withResources && !isDir) continue;
                if (!isDir && !exts.empty()) {
                    std::string ext = e.path().extension().string();
                    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                    bool match = false;
                    for (auto ex : exts) {
                        std::transform(ex.begin(), ex.end(), ex.begin(), ::tolower);
                        if (ex == ext) { match = true; break; }
                    }
                    if (!match) continue;
                }
                std::string full = (vfsDir.back() == '/' ? vfsDir : vfsDir + "/") + name;
                list.push_back({name, full, isDir});
            }
        }
        return list;
    };

    if (curVfs.empty()) curVfs = "/local";
    if (curVfs.size() > 1 && curVfs.back() == '/') curVfs.pop_back();
    std::vector<Entry> items = loadEntries(curVfs);
    int scroll = 0, selected = 0;
    std::string result;
    bool done = false, cancelled = false;
    bool waitRelease = gSim->touchPressed, wasPressed = false;

    gSim->ensureBuffers();
    std::vector<uint32_t> savedFb = gSim->frameBuffer;
    gSim->keyQueue.clear();
    int bw = gSim->logicalWidth, bh = gSim->logicalHeight;
    int rowH = 18, listY = 26, listH = bh - 56;
    int maxVis = std::max(1, listH / rowH);

    while (!gSim->quitRequested && !gSim->reloadRequested && !gSim->exitRequested && !done && !cancelled) {
        gSim->pumpEvents();
        while (!gSim->keyQueue.empty()) {
            KeyEvent ev = gSim->keyQueue.front(); gSim->keyQueue.pop_front();
            if (ev.code == 27) { cancelled = true; break; }
            if (ev.code == 13) {
                if (dirMode && items.empty()) { result = curVfs; done = true; break; }
                if (selected >= 0 && selected < static_cast<int>(items.size())) {
                    if (items[selected].isDir) {
                        curVfs = items[selected].vfsPath;
                        items = loadEntries(curVfs); selected = 0; scroll = 0;
                    } else if (!dirMode) {
                        result = items[selected].vfsPath; done = true; break;
                    } else {
                        result = curVfs; done = true; break;
                    }
                }
            } else if ((ev.code == 17 || ev.code == 38) && selected > 0) {
                selected--; if (selected < scroll) scroll = selected;
            } else if ((ev.code == 18 || ev.code == 40) && selected + 1 < static_cast<int>(items.size())) {
                selected++; if (selected >= scroll + maxVis) scroll = selected - maxVis + 1;
            }
        }
        if (done || cancelled) break;

        if (waitRelease) { if (!gSim->touchPressed) waitRelease = false; }
        else if (gSim->touchPressed) { wasPressed = true; }
        else if (wasPressed) {
            wasPressed = false;
            int tx = gSim->touchX, ty = gSim->touchY;
            if (ty >= bh - 24) {
                if (tx < bw / 4 && allowDrives) {
                    curVfs = (curVfs.rfind("/sd", 0) == 0) ? "/local" : "/sd";
                    items = loadEntries(curVfs); selected = 0; scroll = 0;
                } else if (dirMode && showCreate && tx >= bw / 4 && tx < bw / 2) {
                    std::string newName = "new_folder_" + std::to_string(SDL_GetTicks() % 10000);
                    fs::path host; std::string drive;
                    if (resolveVfsPath(curVfs + "/" + newName, host, drive, true)) {
                        std::error_code ec;
                        fs::create_directories(host, ec);
                        items = loadEntries(curVfs); selected = 0; scroll = 0;
                    }
                } else if (dirMode && tx >= bw / 2 && tx < (3 * bw) / 4) {
                    result = curVfs; done = true; break;
                } else if (tx >= (3 * bw) / 4) {
                    cancelled = true; break;
                }
            } else if (ty >= listY && ty < listY + maxVis * rowH) {
                int idx = scroll + (ty - listY) / rowH;
                if (idx >= 0 && idx < static_cast<int>(items.size())) {
                    if (items[idx].isDir) {
                        curVfs = items[idx].vfsPath;
                        items = loadEntries(curVfs); selected = 0; scroll = 0;
                    } else if (!dirMode) {
                        result = items[idx].vfsPath; done = true; break;
                    } else {
                        selected = idx;
                    }
                }
            }
        }

        fbFill(gSim->frameBuffer, bw, bh, 0xFF0F172Au);
        fbFillRect(gSim->frameBuffer, bw, bh, 0, 0, bw, 22, 0xFF1E293Bu);
        fbDrawString(gSim->frameBuffer, bw, bh, title + " [" + curVfs + "]", 6, 7, 1, 0xFFF8FAFCu, 0, false);

        for (int i = 0; i < maxVis && (scroll + i) < static_cast<int>(items.size()); ++i) {
            int idx = scroll + i, ry = listY + i * rowH;
            if (idx == selected) fbFillRect(gSim->frameBuffer, bw, bh, 4, ry, bw - 8, rowH - 2, 0xFF1D4ED8u);
            std::string lbl = (items[idx].isDir ? "[D] " : "    ") + items[idx].name;
            fbDrawString(gSim->frameBuffer, bw, bh, lbl, 8, ry + 5, 1, items[idx].isDir ? 0xFFFACC15u : 0xFFE2E8F0u, 0, false);
        }

        fbFillRect(gSim->frameBuffer, bw, bh, 0, bh - 24, bw, 24, 0xFF1E293Bu);
        if (allowDrives)           fbDrawString(gSim->frameBuffer, bw, bh, "DRV",    8,                bh - 16, 1, 0xFF38BDF8u, 0, false);
        if (dirMode && showCreate) fbDrawString(gSim->frameBuffer, bw, bh, "+DIR",   bw / 4 + 8,       bh - 16, 1, 0xFFFACC15u, 0, false);
        if (dirMode)               fbDrawString(gSim->frameBuffer, bw, bh, "OK",     bw / 2 + 12,      bh - 16, 1, 0xFF4ADE80u, 0, false);
        fbDrawString(gSim->frameBuffer, bw, bh, "CANCEL", (3 * bw) / 4 + 4, bh - 16, 1, 0xFFF87171u, 0, false);

        gSim->render();
#ifdef __EMSCRIPTEN__
        emscripten_sleep(16);
#else
        SDL_Delay(16);
#endif
    }

    gSim->frameBuffer = savedFb;
    gSim->render();
    checkAbort(ctx);

    if (done && !result.empty()) {
        if (dirMode && withResources) {
            duk_push_object(ctx);
            duk_push_string(ctx, result.c_str());
            duk_put_prop_string(ctx, -2, "path");

            duk_push_array(ctx); // resources
            duk_push_array(ctx); // files

            fs::path host; std::string drive;
            duk_uarridx_t resIdx = 0;
            if (resolveVfsPath(result, host, drive)) {
                std::error_code ec;
                if (fs::is_directory(host, ec)) {
                    auto addEntry = [&](const fs::path& p, uintmax_t sz) {
                        std::string name = p.filename().string();
                        if (!showHidden && !name.empty() && name[0] == '.') return;
                        std::string extLow = p.extension().string();
                        std::transform(extLow.begin(), extLow.end(), extLow.begin(),
                                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                        if (!exts.empty()) {
                            bool match = false;
                            for (auto ex : exts) {
                                std::transform(ex.begin(), ex.end(), ex.begin(),
                                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                                if (ex == extLow) { match = true; break; }
                            }
                            if (!match) return;
                        }
                        std::error_code relEc;
                        fs::path rel = fs::relative(p, host, relEc);
                        std::string relStr = (!relEc) ? rel.generic_string() : name;
                        std::string vfsFull = (result.back() == '/' ? result : result + "/") + relStr;

                        duk_push_string(ctx, vfsFull.c_str());
                        duk_put_prop_index(ctx, -3, resIdx);

                        duk_push_object(ctx);
                        duk_push_string(ctx, vfsFull.c_str()); duk_put_prop_string(ctx, -2, "path");
                        duk_push_string(ctx, name.c_str());    duk_put_prop_string(ctx, -2, "name");
                        duk_push_string(ctx, relStr.c_str());  duk_put_prop_string(ctx, -2, "relativePath");
                        duk_push_string(ctx, extLow.c_str());  duk_put_prop_string(ctx, -2, "ext");
                        duk_push_number(ctx, static_cast<double>(sz)); duk_put_prop_string(ctx, -2, "size");
                        duk_put_prop_index(ctx, -2, resIdx);
                        ++resIdx;
                    };

                    if (recursive) {
                        for (auto it = fs::recursive_directory_iterator(
                                 host, fs::directory_options::skip_permission_denied, ec);
                             it != fs::recursive_directory_iterator(); it.increment(ec)) {
                            if (ec) continue;
                            std::string fn = it->path().filename().string();
                            if (it->is_directory(ec)) {
                                if (!showHidden && !fn.empty() && fn[0] == '.') it.disable_recursion_pending();
                                continue;
                            }
                            if (it->is_regular_file(ec)) addEntry(it->path(), it->file_size(ec));
                        }
                    } else {
                        for (const auto& e : fs::directory_iterator(host, ec)) {
                            if (e.is_regular_file(ec)) addEntry(e.path(), e.file_size(ec));
                        }
                    }
                }
            }
            duk_put_prop_string(ctx, -3, "files");
            duk_put_prop_string(ctx, -2, "resources");
        } else {
            duk_push_string(ctx, result.c_str());
        }
    } else {
        duk_push_null(ctx);
    }
    return 1;
}

duk_ret_t jsFsPickFile(duk_context* ctx)             { return jsFsPickImpl(ctx, false, false); }
duk_ret_t jsFsPickDir(duk_context* ctx)              { return jsFsPickImpl(ctx, true, false); }
duk_ret_t jsFsPickDirWithResources(duk_context* ctx) { return jsFsPickImpl(ctx, true, true); }

duk_ret_t jsFsIsSDMounted(duk_context* ctx) { duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsFsFreeSpace(duk_context* ctx) { (void)ctx; duk_push_number(ctx, 64.0 * 1024.0 * 1024.0); return 1; }
duk_ret_t jsFsTotalSpace(duk_context* ctx) { (void)ctx; duk_push_number(ctx, 64.0 * 1024.0 * 1024.0); return 1; }
duk_ret_t jsFsUsedSpace(duk_context* ctx) { (void)ctx; duk_push_number(ctx, 2.0 * 1024.0 * 1024.0); return 1; }

// ---------------- FastMath (System.math) ----------------
duk_ret_t jsFmSin(duk_context* ctx) { duk_push_number(ctx, std::sin(duk_to_number(ctx, 0))); return 1; }
duk_ret_t jsFmCos(duk_context* ctx) { duk_push_number(ctx, std::cos(duk_to_number(ctx, 0))); return 1; }
duk_ret_t jsFmTan(duk_context* ctx) { duk_push_number(ctx, std::tan(duk_to_number(ctx, 0))); return 1; }
duk_ret_t jsFmAsin(duk_context* ctx) { duk_push_number(ctx, std::asin(std::clamp(duk_to_number(ctx, 0), -1.0, 1.0))); return 1; }
duk_ret_t jsFmAcos(duk_context* ctx) { duk_push_number(ctx, std::acos(std::clamp(duk_to_number(ctx, 0), -1.0, 1.0))); return 1; }
duk_ret_t jsFmAtan2(duk_context* ctx) { duk_push_number(ctx, std::atan2(duk_to_number(ctx, 0), duk_to_number(ctx, 1))); return 1; }
duk_ret_t jsFmSqrt(duk_context* ctx) { duk_push_number(ctx, std::sqrt(std::max(0.0, duk_to_number(ctx, 0)))); return 1; }
duk_ret_t jsFmHypot(duk_context* ctx) { duk_push_number(ctx, std::hypot(duk_to_number(ctx, 0), duk_to_number(ctx, 1))); return 1; }

duk_ret_t jsFmClamp(duk_context* ctx) {
    double v = duk_to_number(ctx, 0), mn = duk_to_number(ctx, 1), mx = duk_to_number(ctx, 2);
    duk_push_number(ctx, std::clamp(v, mn, mx)); return 1;
}
duk_ret_t jsFmLerp(duk_context* ctx) {
    double a = duk_to_number(ctx, 0), b = duk_to_number(ctx, 1), t = duk_to_number(ctx, 2);
    duk_push_number(ctx, a + t * (b - a)); return 1;
}
duk_ret_t jsFmMap(duk_context* ctx) {
    double v = duk_to_number(ctx, 0), i0 = duk_to_number(ctx, 1), i1 = duk_to_number(ctx, 2);
    double o0 = duk_to_number(ctx, 3), o1 = duk_to_number(ctx, 4);
    double den = i1 - i0;
    duk_push_number(ctx, std::fabs(den) < 1e-12 ? o0 : o0 + ((v - i0) / den) * (o1 - o0));
    return 1;
}
duk_ret_t jsFmDegToRad(duk_context* ctx) { duk_push_number(ctx, duk_to_number(ctx, 0) * (KRYON_PI_D / 180.0)); return 1; }
duk_ret_t jsFmRadToDeg(duk_context* ctx) { duk_push_number(ctx, duk_to_number(ctx, 0) * (180.0 / KRYON_PI_D)); return 1; }

duk_ret_t jsFmFastSin(duk_context* ctx) {
    int deg = static_cast<int>(std::lround(duk_to_number(ctx, 0))) % 360;
    if (deg < 0) deg += 360;
    duk_push_number(ctx, sinLut()[static_cast<size_t>(deg)]);
    return 1;
}

duk_ret_t jsFmFastCos(duk_context* ctx) {
    int deg = static_cast<int>(std::lround(duk_to_number(ctx, 0))) % 360;
    if (deg < 0) deg += 360;
    duk_push_number(ctx, cosLut()[static_cast<size_t>(deg)]);
    return 1;
}

duk_ret_t jsFmRandom(duk_context* ctx) {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    duk_push_number(ctx, dist(simRng()));
    return 1;
}

duk_ret_t jsFmRandomRange(duk_context* ctx) {
    double mn = duk_to_number(ctx, 0);
    double mx = duk_to_number(ctx, 1);
    if (mx < mn) std::swap(mn, mx);
    std::uniform_real_distribution<double> dist(mn, mx);
    duk_push_number(ctx, dist(simRng()));
    return 1;
}

duk_ret_t jsFmVec2Dist(duk_context* ctx) {
    double dx = duk_to_number(ctx, 2) - duk_to_number(ctx, 0);
    double dy = duk_to_number(ctx, 3) - duk_to_number(ctx, 1);
    duk_push_number(ctx, std::hypot(dx, dy));
    return 1;
}

duk_ret_t jsFmVec3Dist(duk_context* ctx) {
    double dx = duk_to_number(ctx, 3) - duk_to_number(ctx, 0);
    double dy = duk_to_number(ctx, 4) - duk_to_number(ctx, 1);
    double dz = duk_to_number(ctx, 5) - duk_to_number(ctx, 2);
    duk_push_number(ctx, std::sqrt(dx * dx + dy * dy + dz * dz));
    return 1;
}

duk_ret_t jsFmDot2(duk_context* ctx) {
    duk_push_number(ctx, duk_to_number(ctx, 0) * duk_to_number(ctx, 2) +
                         duk_to_number(ctx, 1) * duk_to_number(ctx, 3));
    return 1;
}

duk_ret_t jsFmDot3(duk_context* ctx) {
    duk_push_number(ctx, duk_to_number(ctx, 0) * duk_to_number(ctx, 3) +
                         duk_to_number(ctx, 1) * duk_to_number(ctx, 4) +
                         duk_to_number(ctx, 2) * duk_to_number(ctx, 5));
    return 1;
}

duk_ret_t jsFmCross3(duk_context* ctx) {
    double ax = duk_to_number(ctx, 0), ay = duk_to_number(ctx, 1), az = duk_to_number(ctx, 2);
    double bx = duk_to_number(ctx, 3), by = duk_to_number(ctx, 4), bz = duk_to_number(ctx, 5);
    duk_push_object(ctx);
    duk_push_number(ctx, ay * bz - az * by); duk_put_prop_string(ctx, -2, "x");
    duk_push_number(ctx, az * bx - ax * bz); duk_put_prop_string(ctx, -2, "y");
    duk_push_number(ctx, ax * by - ay * bx); duk_put_prop_string(ctx, -2, "z");
    return 1;
}

duk_ret_t jsFmNorm2(duk_context* ctx) {
    double x = duk_to_number(ctx, 0), y = duk_to_number(ctx, 1);
    double len = std::hypot(x, y);
    duk_push_object(ctx);
    duk_push_number(ctx, len > 1e-9 ? x / len : 0.0); duk_put_prop_string(ctx, -2, "x");
    duk_push_number(ctx, len > 1e-9 ? y / len : 0.0); duk_put_prop_string(ctx, -2, "y");
    return 1;
}

duk_ret_t jsFmNorm3(duk_context* ctx) {
    double x = duk_to_number(ctx, 0), y = duk_to_number(ctx, 1), z = duk_to_number(ctx, 2);
    double len = std::sqrt(x * x + y * y + z * z);
    duk_push_object(ctx);
    duk_push_number(ctx, len > 1e-9 ? x / len : 0.0); duk_put_prop_string(ctx, -2, "x");
    duk_push_number(ctx, len > 1e-9 ? y / len : 0.0); duk_put_prop_string(ctx, -2, "y");
    duk_push_number(ctx, len > 1e-9 ? z / len : 0.0); duk_put_prop_string(ctx, -2, "z");
    return 1;
}

duk_ret_t jsFmArraySum(duk_context* ctx) {
    if (!duk_is_array(ctx, 0)) { duk_push_number(ctx, 0); return 1; }
    duk_size_t len = duk_get_length(ctx, 0);
    double sum = 0.0;
    for (duk_size_t i = 0; i < len; ++i) {
        duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
        sum += duk_to_number(ctx, -1);
        duk_pop(ctx);
    }
    duk_push_number(ctx, sum);
    return 1;
}

duk_ret_t jsFmArrayMinMax(duk_context* ctx) {
    duk_push_object(ctx);
    if (!duk_is_array(ctx, 0) || duk_get_length(ctx, 0) == 0) {
        duk_push_number(ctx, 0); duk_put_prop_string(ctx, -2, "min");
        duk_push_number(ctx, 0); duk_put_prop_string(ctx, -2, "max");
        return 1;
    }
    duk_size_t len = duk_get_length(ctx, 0);
    double mn = 0, mx = 0;
    for (duk_size_t i = 0; i < len; ++i) {
        duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
        double v = duk_to_number(ctx, -1);
        duk_pop(ctx);
        if (i == 0) { mn = mx = v; }
        else { mn = std::min(mn, v); mx = std::max(mx, v); }
    }
    duk_push_number(ctx, mn); duk_put_prop_string(ctx, -2, "min");
    duk_push_number(ctx, mx); duk_put_prop_string(ctx, -2, "max");
    return 1;
}

duk_ret_t jsFmArrayDot(duk_context* ctx) {
    if (!duk_is_array(ctx, 0) || !duk_is_array(ctx, 1)) { duk_push_number(ctx, 0); return 1; }
    duk_size_t len = std::min(duk_get_length(ctx, 0), duk_get_length(ctx, 1));
    double sum = 0.0;
    for (duk_size_t i = 0; i < len; ++i) {
        duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
        double a = duk_to_number(ctx, -1); duk_pop(ctx);
        duk_get_prop_index(ctx, 1, static_cast<duk_uarridx_t>(i));
        double b = duk_to_number(ctx, -1); duk_pop(ctx);
        sum += a * b;
    }
    duk_push_number(ctx, sum);
    return 1;
}

void readMat4(duk_context* ctx, duk_idx_t idx, std::array<double, 16>& m) {
    m = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    if (!duk_is_array(ctx, idx)) return;
    duk_size_t n = std::min<duk_size_t>(16, duk_get_length(ctx, idx));
    for (duk_size_t i = 0; i < n; ++i) {
        duk_get_prop_index(ctx, idx, static_cast<duk_uarridx_t>(i));
        m[i] = duk_to_number(ctx, -1);
        duk_pop(ctx);
    }
}

void pushMat4(duk_context* ctx, const std::array<double, 16>& m) {
    duk_push_array(ctx);
    for (int i = 0; i < 16; ++i) {
        duk_push_number(ctx, m[static_cast<size_t>(i)]);
        duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(i));
    }
}

duk_ret_t jsFmMat4Identity(duk_context* ctx) {
    pushMat4(ctx, {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1});
    return 1;
}

duk_ret_t jsFmMat4Multiply(duk_context* ctx) {
    std::array<double, 16> a{}, b{}, r{};
    readMat4(ctx, 0, a);
    readMat4(ctx, 1, b);
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            double s = 0.0;
            for (int k = 0; k < 4; ++k) s += a[row * 4 + k] * b[k * 4 + col];
            r[row * 4 + col] = s;
        }
    }
    pushMat4(ctx, r);
    return 1;
}

duk_ret_t jsFmMat4Rotate(duk_context* ctx) {
    bool hasMat = duk_is_array(ctx, 0);
    int base = hasMat ? 1 : 0;
    double rx = duk_get_number_default(ctx, base + 0, 0.0);
    double ry = duk_get_number_default(ctx, base + 1, 0.0);
    double rz = duk_get_number_default(ctx, base + 2, 0.0);
    double cx = std::cos(rx), sx = std::sin(rx);
    double cy = std::cos(ry), sy = std::sin(ry);
    double cz = std::cos(rz), sz = std::sin(rz);
    std::array<double, 16> rot = {
        cy*cz, cz*sx*sy - cx*sz, cx*cz*sy + sx*sz, 0,
        cy*sz, cx*cz + sx*sy*sz, cx*sy*sz - cz*sx, 0,
        -sy,   cy*sx,            cx*cy,            0,
        0,     0,                0,                1
    };
    if (!hasMat) { pushMat4(ctx, rot); return 1; }
    std::array<double, 16> a{}, res{};
    readMat4(ctx, 0, a);
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            double s = 0.0;
            for (int k = 0; k < 4; ++k) s += a[row * 4 + k] * rot[k * 4 + col];
            res[row * 4 + col] = s;
        }
    }
    pushMat4(ctx, res);
    return 1;
}

duk_ret_t jsFmMat4Perspective(duk_context* ctx) {
    double fovIn = duk_get_number_default(ctx, 0, 1.04719755);
    double fovRad = (fovIn > 3.2) ? (fovIn * (KRYON_PI_D / 180.0)) : fovIn;
    double aspect = duk_get_number_default(ctx, 1, 1.0);
    double zn = duk_get_number_default(ctx, 2, 0.1);
    double zf = duk_get_number_default(ctx, 3, 100.0);
    double f = 1.0 / std::tan(fovRad * 0.5);
    double nf = 1.0 / (zn - zf);
    std::array<double, 16> m = {
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (zf + zn) * nf, (2.0 * zf * zn) * nf,
        0, 0, -1, 0
    };
    pushMat4(ctx, m);
    return 1;
}

duk_ret_t jsFmTransformVertices(duk_context* ctx) {
    std::array<double, 16> m{};
    readMat4(ctx, 1, m);
    double sw = duk_get_number_default(ctx, 2, gSim ? gSim->logicalWidth : 240);
    double sh = duk_get_number_default(ctx, 3, gSim ? gSim->logicalHeight : 320);
    double scale = duk_get_number_default(ctx, 4, 200.0);
    double distZ = duk_get_number_default(ctx, 5, 3.0);

    duk_push_array(ctx);
    if (!duk_is_array(ctx, 0)) return 1;
    duk_size_t len = duk_get_length(ctx, 0);
    if (len == 0) return 1;

    duk_get_prop_index(ctx, 0, 0);
    bool isObjList = duk_is_object(ctx, -1);
    duk_pop(ctx);

    if (isObjList) {
        for (duk_size_t i = 0; i < len; ++i) {
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
            duk_get_prop_string(ctx, -1, "x"); double x = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_string(ctx, -1, "y"); double y = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_string(ctx, -1, "z"); double z = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_pop(ctx);
            double tx = m[0]*x + m[1]*y + m[2]*z + m[3];
            double ty = m[4]*x + m[5]*y + m[6]*z + m[7];
            double tz = m[8]*x + m[9]*y + m[10]*z + m[11];
            double dz = tz + distZ;
            if (std::fabs(dz) < 1e-4) dz = 1e-4;
            int px = static_cast<int>(std::lround(sw * 0.5 + (tx * scale) / dz));
            int py = static_cast<int>(std::lround(sh * 0.5 - (ty * scale) / dz));
            duk_push_object(ctx);
            duk_push_number(ctx, tx); duk_put_prop_string(ctx, -2, "x");
            duk_push_number(ctx, ty); duk_put_prop_string(ctx, -2, "y");
            duk_push_number(ctx, tz); duk_put_prop_string(ctx, -2, "z");
            duk_push_int(ctx, px);    duk_put_prop_string(ctx, -2, "px");
            duk_push_int(ctx, py);    duk_put_prop_string(ctx, -2, "py");
            duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(i));
        }
    } else {
        duk_uarridx_t outIdx = 0;
        for (duk_size_t i = 0; i + 2 < len; i += 3) {
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i)); double x = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i + 1)); double y = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i + 2)); double z = duk_to_number(ctx, -1); duk_pop(ctx);
            double tx = m[0]*x + m[1]*y + m[2]*z + m[3];
            double ty = m[4]*x + m[5]*y + m[6]*z + m[7];
            double tz = m[8]*x + m[9]*y + m[10]*z + m[11];
            double dz = tz + distZ;
            if (std::fabs(dz) < 1e-4) dz = 1e-4;
            duk_push_int(ctx, static_cast<int>(std::lround(sw * 0.5 + (tx * scale) / dz)));
            duk_put_prop_index(ctx, -2, outIdx++);
            duk_push_int(ctx, static_cast<int>(std::lround(sh * 0.5 - (ty * scale) / dz)));
            duk_put_prop_index(ctx, -2, outIdx++);
        }
    }
    return 1;
}

// ---------------- Kryon3D (System.graphics3d) ----------------
duk_ret_t js3dBeginV3(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    int n = duk_get_top(ctx);
    if (n >= 2 && duk_is_number(ctx, 0) && duk_is_number(ctx, 1)) {
        int vw = std::clamp(duk_to_int(ctx, 0), 1, gSim->logicalWidth);
        int vh = std::clamp(duk_to_int(ctx, 1), 1, gSim->logicalHeight);
        gSim->r3d.vpX = 0; gSim->r3d.vpY = 0;
        gSim->r3d.vpW = vw; gSim->r3d.vpH = vh;
    } else if (gSim->r3d.vpW <= 0 || gSim->r3d.vpH <= 0) {
        gSim->r3d.vpX = 0; gSim->r3d.vpY = 0;
        gSim->r3d.vpW = gSim->logicalWidth;
        gSim->r3d.vpH = gSim->logicalHeight;
    }
    gSim->ensureBuffers();
    gSim->r3d.active = true;
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t js3dClear(duk_context* ctx) {
    if (!gSim) return 0;
    uint32_t col = duk_get_top(ctx) > 0 ? decodeKryonColor(duk_to_uint32(ctx, 0)) : 0xFF000000u;
    r3dClear(*gSim, col);
    return 0;
}

duk_ret_t js3dRender(duk_context* ctx) {
    (void)ctx;
    if (!gSim) return 0;
    gSim->ensureBuffers();
    gSim->frameBuffer = gSim->frameBuffer3D;
    return 0;
}

duk_ret_t js3dEnd(duk_context* ctx) {
    js3dRender(ctx);
    if (gSim) gSim->r3d.active = false;
    g3dDirectDraw = false;
    return 0;
}

duk_ret_t js3dDirectDraw(duk_context* ctx) {
    g3dDirectDraw = duk_to_boolean(ctx, 0) != 0;
    return 0;
}

duk_ret_t js3dGetWidth(duk_context* ctx) {
    duk_push_int(ctx, gSim ? (gSim->r3d.vpW > 0 ? gSim->r3d.vpW : gSim->logicalWidth) : 240);
    return 1;
}

duk_ret_t js3dGetHeight(duk_context* ctx) {
    duk_push_int(ctx, gSim ? (gSim->r3d.vpH > 0 ? gSim->r3d.vpH : gSim->logicalHeight) : 320);
    return 1;
}

duk_ret_t js3dSetViewport(duk_context* ctx) {
    if (!gSim) return 0;
    gSim->r3d.vpX = duk_to_int(ctx, 0);
    gSim->r3d.vpY = duk_to_int(ctx, 1);
    gSim->r3d.vpW = std::max(1, duk_to_int(ctx, 2));
    gSim->r3d.vpH = std::max(1, duk_to_int(ctx, 3));
    return 0;
}

duk_ret_t js3dSetCamera(duk_context* ctx) {
    if (!gSim) return 0;
    gSim->r3d.camX = static_cast<float>(duk_get_number_default(ctx, 0, 0.0));
    gSim->r3d.camY = static_cast<float>(duk_get_number_default(ctx, 1, 0.0));
    gSim->r3d.camZ = static_cast<float>(duk_get_number_default(ctx, 2, -5.0));
    gSim->r3d.tgtX = static_cast<float>(duk_get_number_default(ctx, 3, 0.0));
    gSim->r3d.tgtY = static_cast<float>(duk_get_number_default(ctx, 4, 0.0));
    gSim->r3d.tgtZ = static_cast<float>(duk_get_number_default(ctx, 5, 0.0));
    if (duk_get_top(ctx) > 6) {
        gSim->r3d.fov = static_cast<float>(std::clamp(duk_to_number(ctx, 6), 10.0, 160.0));
    }
    return 0;
}

duk_ret_t js3dSetLightV3(duk_context* ctx) {
    if (!gSim) return 0;
    gSim->r3d.lightX = static_cast<float>(duk_get_number_default(ctx, 0, 0.4));
    gSim->r3d.lightY = static_cast<float>(duk_get_number_default(ctx, 1, -0.8));
    gSim->r3d.lightZ = static_cast<float>(duk_get_number_default(ctx, 2, -0.5));
    if (duk_get_top(ctx) > 3) {
        gSim->r3d.ambient = static_cast<float>(std::clamp(duk_to_number(ctx, 3), 0.0, 1.0));
    }
    if (duk_get_top(ctx) > 4) {
        gSim->r3d.diffuse = static_cast<float>(std::clamp(duk_to_number(ctx, 4), 0.0, 2.0));
    } else {
        gSim->r3d.diffuse = 1.0f - gSim->r3d.ambient;
    }
    return 0;
}

duk_ret_t js3dSetFog(duk_context* ctx) {
    if (!gSim) return 0;
    gSim->r3d.fogEnabled = duk_to_boolean(ctx, 0) != 0;
    if (duk_get_top(ctx) > 1) gSim->r3d.fogColor = decodeKryonColor(duk_to_uint32(ctx, 1));
    if (duk_get_top(ctx) > 2) gSim->r3d.fogNear = static_cast<float>(duk_to_number(ctx, 2));
    if (duk_get_top(ctx) > 3) gSim->r3d.fogFar = static_cast<float>(duk_to_number(ctx, 3));
    return 0;
}

duk_ret_t js3dDrawLine(duk_context* ctx) {
    if (!gSim) return 0;
    uint32_t col = duk_get_top(ctx) > 6 ? decodeKryonColor(duk_to_uint32(ctx, 6)) : 0xFFFFFFFFu;
    r3dDrawLine(*gSim,
                static_cast<float>(duk_to_number(ctx, 0)), static_cast<float>(duk_to_number(ctx, 1)), static_cast<float>(duk_to_number(ctx, 2)),
                static_cast<float>(duk_to_number(ctx, 3)), static_cast<float>(duk_to_number(ctx, 4)), static_cast<float>(duk_to_number(ctx, 5)),
                col);
    return 0;
}

duk_ret_t js3dDrawTriImpl(duk_context* ctx, bool filled) {
    if (!gSim) return 0;
    uint32_t col = duk_get_top(ctx) > 9 ? decodeKryonColor(duk_to_uint32(ctx, 9)) : 0xFFFFFFFFu;
    bool unlit = filled && duk_get_top(ctx) > 10 && (duk_to_boolean(ctx, 10) == 0);
    float oldAmb = gSim->r3d.ambient, oldDiff = gSim->r3d.diffuse;
    if (unlit) { gSim->r3d.ambient = 1.0f; gSim->r3d.diffuse = 0.0f; }
    r3dDrawTriangle(*gSim,
                    static_cast<float>(duk_to_number(ctx, 0)), static_cast<float>(duk_to_number(ctx, 1)), static_cast<float>(duk_to_number(ctx, 2)),
                    static_cast<float>(duk_to_number(ctx, 3)), static_cast<float>(duk_to_number(ctx, 4)), static_cast<float>(duk_to_number(ctx, 5)),
                    static_cast<float>(duk_to_number(ctx, 6)), static_cast<float>(duk_to_number(ctx, 7)), static_cast<float>(duk_to_number(ctx, 8)),
                    col, filled);
    if (unlit) { gSim->r3d.ambient = oldAmb; gSim->r3d.diffuse = oldDiff; }
    return 0;
}

duk_ret_t js3dDrawTriangle(duk_context* ctx) { return js3dDrawTriImpl(ctx, false); }
duk_ret_t js3dFillTriangle(duk_context* ctx) { return js3dDrawTriImpl(ctx, true); }

duk_ret_t js3dDrawCubeV3(duk_context* ctx) {
    if (!gSim) return 0;
    int argc = duk_get_top(ctx);
    if (argc >= 10) {
        float cx = static_cast<float>(duk_get_number_default(ctx, 0, 0.0));
        float cy = static_cast<float>(duk_get_number_default(ctx, 1, 0.0));
        float cz = static_cast<float>(duk_get_number_default(ctx, 2, 0.0));
        float sx = static_cast<float>(duk_get_number_default(ctx, 3, 1.0));
        float sy = static_cast<float>(duk_get_number_default(ctx, 4, 1.0));
        float sz = static_cast<float>(duk_get_number_default(ctx, 5, 1.0));
        float rx = static_cast<float>(duk_get_number_default(ctx, 6, 0.0));
        float ry = static_cast<float>(duk_get_number_default(ctx, 7, 0.0));
        float rz = static_cast<float>(duk_get_number_default(ctx, 8, 0.0));
        uint32_t col = duk_is_number(ctx, 9) ? decodeKryonColor(duk_to_uint32(ctx, 9)) : 0xFFFFFFFFu;
        bool lighting = argc > 10 ? (duk_to_boolean(ctx, 10) != 0) : true;
        float oldAmb = gSim->r3d.ambient, oldDiff = gSim->r3d.diffuse;
        if (!lighting) { gSim->r3d.ambient = 1.0f; gSim->r3d.diffuse = 0.0f; }
        r3dDrawBox(*gSim, cx, cy, cz, sx, sy, sz, rx, ry, rz, col, true);
        if (!lighting) { gSim->r3d.ambient = oldAmb; gSim->r3d.diffuse = oldDiff; }
    } else {
        float cx = static_cast<float>(duk_get_number_default(ctx, 0, 0.0));
        float cy = static_cast<float>(duk_get_number_default(ctx, 1, 0.0));
        float cz = static_cast<float>(duk_get_number_default(ctx, 2, 0.0));
        float size = static_cast<float>(duk_get_number_default(ctx, 3, 1.0));
        float rx = static_cast<float>(duk_get_number_default(ctx, 4, 0.0));
        float ry = static_cast<float>(duk_get_number_default(ctx, 5, 0.0));
        float rz = static_cast<float>(duk_get_number_default(ctx, 6, 0.0));
        uint32_t col = argc > 7 ? decodeKryonColor(duk_to_uint32(ctx, 7)) : 0xFFFFFFFFu;
        bool wireframe = argc > 8 && (duk_to_boolean(ctx, 8) != 0);
        r3dDrawCube(*gSim, cx, cy, cz, size, rx, ry, rz, col, wireframe);
    }
    return 0;
}

duk_ret_t js3dDrawBillboard(duk_context* ctx) {
    if (!gSim) return 0;
    uint32_t col = duk_get_top(ctx) > 5 ? decodeKryonColor(duk_to_uint32(ctx, 5)) : 0xFFFFFFFFu;
    r3dDrawBillboard(*gSim,
                     static_cast<float>(duk_to_number(ctx, 0)),
                     static_cast<float>(duk_to_number(ctx, 1)),
                     static_cast<float>(duk_to_number(ctx, 2)),
                     static_cast<float>(duk_get_number_default(ctx, 3, 1.0)),
                     static_cast<float>(duk_get_number_default(ctx, 4, 1.0)),
                     col);
    return 0;
}

duk_ret_t js3dDrawMesh(duk_context* ctx) {
    if (!gSim || !duk_is_array(ctx, 0) || !duk_is_array(ctx, 1)) return 0;
    uint32_t baseCol = 0xFFFFFFFFu;
    bool filled = true;
    bool hasMatrix = false;
    std::array<double, 16> modelMat = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

    if (duk_get_top(ctx) > 2) {
        if (duk_is_array(ctx, 2)) {
            hasMatrix = true;
            readMat4(ctx, 2, modelMat);
            if (duk_get_top(ctx) > 3 && duk_is_number(ctx, 3)) {
                baseCol = decodeKryonColor(duk_to_uint32(ctx, 3));
            }
        } else if (duk_is_number(ctx, 2)) {
            baseCol = decodeKryonColor(duk_to_uint32(ctx, 2));
        } else if (duk_is_object(ctx, 2)) {
            duk_get_prop_string(ctx, 2, "color");
            if (duk_is_number(ctx, -1)) baseCol = decodeKryonColor(duk_to_uint32(ctx, -1));
            duk_pop(ctx);
            duk_get_prop_string(ctx, 2, "wireframe");
            if (duk_is_boolean(ctx, -1)) filled = (duk_to_boolean(ctx, -1) == 0);
            duk_pop(ctx);
        }
    }

    struct V3 { float x, y, z; };
    std::vector<V3> verts;
    duk_size_t vLen = duk_get_length(ctx, 0);
    if (vLen == 0) return 0;
    duk_get_prop_index(ctx, 0, 0);
    bool vObj = duk_is_object(ctx, -1);
    duk_pop(ctx);
    auto pushVert = [&](double x, double y, double z) {
        if (hasMatrix) {
            double tx = modelMat[0]*x + modelMat[1]*y + modelMat[2]*z + modelMat[3];
            double ty = modelMat[4]*x + modelMat[5]*y + modelMat[6]*z + modelMat[7];
            double tz = modelMat[8]*x + modelMat[9]*y + modelMat[10]*z + modelMat[11];
            x = tx; y = ty; z = tz;
        }
        verts.push_back({static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)});
    };
    if (vObj) {
        for (duk_size_t i = 0; i < vLen; ++i) {
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i));
            duk_get_prop_string(ctx, -1, "x"); double x = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_string(ctx, -1, "y"); double y = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_string(ctx, -1, "z"); double z = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_pop(ctx);
            pushVert(x, y, z);
        }
    } else {
        for (duk_size_t i = 0; i + 2 < vLen; i += 3) {
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i)); double x = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i + 1)); double y = duk_to_number(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 0, static_cast<duk_uarridx_t>(i + 2)); double z = duk_to_number(ctx, -1); duk_pop(ctx);
            pushVert(x, y, z);
        }
    }

    duk_size_t fLen = duk_get_length(ctx, 1);
    if (fLen == 0) return 0;
    duk_get_prop_index(ctx, 1, 0);
    bool fNested = duk_is_array(ctx, -1) || duk_is_object(ctx, -1);
    duk_pop(ctx);

    auto emitTri = [&](int i0, int i1, int i2, uint32_t col) {
        if (i0 < 0 || i1 < 0 || i2 < 0) return;
        size_t n = verts.size();
        if (static_cast<size_t>(i0) >= n || static_cast<size_t>(i1) >= n || static_cast<size_t>(i2) >= n) return;
        r3dDrawTriangle(*gSim,
                        verts[static_cast<size_t>(i0)].x, verts[static_cast<size_t>(i0)].y, verts[static_cast<size_t>(i0)].z,
                        verts[static_cast<size_t>(i1)].x, verts[static_cast<size_t>(i1)].y, verts[static_cast<size_t>(i1)].z,
                        verts[static_cast<size_t>(i2)].x, verts[static_cast<size_t>(i2)].y, verts[static_cast<size_t>(i2)].z,
                        col, filled);
    };

    if (fNested) {
        for (duk_size_t i = 0; i < fLen; ++i) {
            duk_get_prop_index(ctx, 1, static_cast<duk_uarridx_t>(i));
            if (duk_is_array(ctx, -1) && duk_get_length(ctx, -1) >= 3) {
                duk_get_prop_index(ctx, -1, 0); int i0 = duk_to_int(ctx, -1); duk_pop(ctx);
                duk_get_prop_index(ctx, -1, 1); int i1 = duk_to_int(ctx, -1); duk_pop(ctx);
                duk_get_prop_index(ctx, -1, 2); int i2 = duk_to_int(ctx, -1); duk_pop(ctx);
                uint32_t col = baseCol;
                if (duk_get_length(ctx, -1) >= 4) {
                    duk_get_prop_index(ctx, -1, 3);
                    if (duk_is_number(ctx, -1)) col = decodeKryonColor(duk_to_uint32(ctx, -1));
                    duk_pop(ctx);
                }
                emitTri(i0, i1, i2, col);
            } else if (duk_is_object(ctx, -1)) {
                duk_get_prop_string(ctx, -1, "a"); int i0 = duk_to_int(ctx, -1); duk_pop(ctx);
                duk_get_prop_string(ctx, -1, "b"); int i1 = duk_to_int(ctx, -1); duk_pop(ctx);
                duk_get_prop_string(ctx, -1, "c"); int i2 = duk_to_int(ctx, -1); duk_pop(ctx);
                uint32_t col = baseCol;
                duk_get_prop_string(ctx, -1, "color");
                if (duk_is_number(ctx, -1)) col = decodeKryonColor(duk_to_uint32(ctx, -1));
                duk_pop(ctx);
                emitTri(i0, i1, i2, col);
            }
            duk_pop(ctx);
        }
    } else {
        for (duk_size_t i = 0; i + 2 < fLen; i += 3) {
            duk_get_prop_index(ctx, 1, static_cast<duk_uarridx_t>(i)); int i0 = duk_to_int(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 1, static_cast<duk_uarridx_t>(i + 1)); int i1 = duk_to_int(ctx, -1); duk_pop(ctx);
            duk_get_prop_index(ctx, 1, static_cast<duk_uarridx_t>(i + 2)); int i2 = duk_to_int(ctx, -1); duk_pop(ctx);
            emitTri(i0, i1, i2, baseCol);
        }
    }
    return 0;
}


// ---------------- Touch / Keyboard / Trackball ----------------
duk_ret_t jsTouchRead(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_object(ctx);
    duk_push_boolean(ctx, (gSim && gSim->touchPressed) ? 1 : 0);
    duk_put_prop_string(ctx, -2, "touched");
    duk_push_boolean(ctx, (gSim && gSim->touchPressed) ? 1 : 0);
    duk_put_prop_string(ctx, -2, "pressed");
    duk_push_int(ctx, gSim ? gSim->touchX : 0);
    duk_put_prop_string(ctx, -2, "x");
    duk_push_int(ctx, gSim ? gSim->touchY : 0);
    duk_put_prop_string(ctx, -2, "y");
    return 1;
}

duk_ret_t jsTouchPressed(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_boolean(ctx, (gSim && gSim->touchPressed) ? 1 : 0);
    return 1;
}

duk_ret_t jsTouchX(duk_context* ctx) { duk_push_int(ctx, gSim ? gSim->touchX : 0); return 1; }
duk_ret_t jsTouchY(duk_context* ctx) { duk_push_int(ctx, gSim ? gSim->touchY : 0); return 1; }

duk_ret_t jsKeyAvailable(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_int(ctx, gSim ? static_cast<int>(gSim->keyQueue.size()) : 0);
    return 1;
}

duk_ret_t jsKeyRead(duk_context* ctx) {
    if (!gSim || gSim->keyQueue.empty()) { duk_push_null(ctx); return 1; }
    KeyEvent ev = gSim->keyQueue.front();
    gSim->keyQueue.pop_front();
    duk_push_object(ctx);
    duk_push_int(ctx, ev.code); duk_put_prop_string(ctx, -2, "code");
    char buf[2] = {ev.ch, '\0'};
    duk_push_string(ctx, ev.ch ? buf : ""); duk_put_prop_string(ctx, -2, "char");
    duk_push_boolean(ctx, ev.shift ? 1 : 0); duk_put_prop_string(ctx, -2, "shift");
    duk_push_boolean(ctx, ev.ctrl ? 1 : 0); duk_put_prop_string(ctx, -2, "ctrl");
    duk_push_boolean(ctx, ev.alt ? 1 : 0); duk_put_prop_string(ctx, -2, "alt");
    return 1;
}

duk_ret_t jsKeyGetChar(duk_context* ctx) {
    if (!gSim || gSim->keyQueue.empty()) { duk_push_null(ctx); return 1; }
    KeyEvent ev = gSim->keyQueue.front();
    gSim->keyQueue.pop_front();
    if (ev.ch) {
        char buf[2] = {ev.ch, '\0'};
        duk_push_string(ctx, buf);
    } else if (ev.code == 13) {
        duk_push_string(ctx, "\n");
    } else if (ev.code == 8) {
        duk_push_string(ctx, "\b");
    } else if (ev.code == 27) {
        duk_push_string(ctx, "\x1b");
    } else {
        duk_push_string(ctx, "");
    }
    return 1;
}

duk_ret_t jsKeyGetEvent(duk_context* ctx) {
    if (!gSim || gSim->keyQueue.empty()) { duk_push_null(ctx); return 1; }
    KeyEvent ev = gSim->keyQueue.front();
    gSim->keyQueue.pop_front();
    const char* name = "CHAR";
    if (ev.code == 8) name = "BACKSPACE";
    else if (ev.code == 13) name = "ENTER";
    else if (ev.code == 27) name = "ESC";
    else if (ev.code == 9) name = "TAB";
    else if (ev.code == 32) name = "SPACE";
    else if (ev.code == 38) name = "UP";
    else if (ev.code == 40) name = "DOWN";
    else if (ev.code == 37) name = "LEFT";
    else if (ev.code == 39) name = "RIGHT";

    duk_push_object(ctx);
    duk_push_int(ctx, ev.code); duk_put_prop_string(ctx, -2, "code");
    char buf[2] = {ev.ch, '\0'};
    duk_push_string(ctx, ev.ch ? buf : ""); duk_put_prop_string(ctx, -2, "char");
    duk_push_string(ctx, name); duk_put_prop_string(ctx, -2, "name");
    duk_push_boolean(ctx, ev.shift ? 1 : 0); duk_put_prop_string(ctx, -2, "shift");
    duk_push_boolean(ctx, ev.ctrl ? 1 : 0); duk_put_prop_string(ctx, -2, "ctrl");
    duk_push_boolean(ctx, ev.alt ? 1 : 0); duk_put_prop_string(ctx, -2, "alt");
    return 1;
}

duk_ret_t jsKeyIsPressed(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    if (duk_get_top(ctx) == 0) {
        duk_push_boolean(ctx, (gSim && !gSim->keyQueue.empty()) ? 1 : 0);
        return 1;
    }
    int code = duk_to_int(ctx, 0);
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    SDL_Scancode sc = SDL_GetScancodeFromKey(static_cast<SDL_Keycode>(code));
    bool down = (sc != SDL_SCANCODE_UNKNOWN && ks && ks[sc] != 0);
    if (!down && code >= 'A' && code <= 'Z') {
        sc = SDL_GetScancodeFromKey(static_cast<SDL_Keycode>(code + 32));
        down = (sc != SDL_SCANCODE_UNKNOWN && ks && ks[sc] != 0);
    }
    duk_push_boolean(ctx, down ? 1 : 0);
    return 1;
}

duk_ret_t jsKeyGetModifiers(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    SDL_Keymod mod = SDL_GetModState();
    duk_push_object(ctx);
    duk_push_boolean(ctx, (mod & KMOD_SHIFT) ? 1 : 0); duk_put_prop_string(ctx, -2, "shift");
    duk_push_boolean(ctx, (mod & KMOD_GUI)   ? 1 : 0); duk_put_prop_string(ctx, -2, "fn");
    duk_push_boolean(ctx, (mod & KMOD_CTRL)  ? 1 : 0); duk_put_prop_string(ctx, -2, "ctrl");
    duk_push_boolean(ctx, (mod & KMOD_ALT)   ? 1 : 0); duk_put_prop_string(ctx, -2, "alt");
    return 1;
}

duk_ret_t jsKeyClear(duk_context* ctx) {
    (void)ctx;
    if (gSim) gSim->keyQueue.clear();
    return 0;
}

duk_ret_t jsKeySetBl(duk_context* ctx) {
    if (gSim) gSim->keyboardBacklight = std::clamp(duk_to_int(ctx, 0), 0, 255);
    return 0;
}

duk_ret_t jsKeyGetBl(duk_context* ctx) {
    duk_push_int(ctx, gSim ? gSim->keyboardBacklight : 0);
    return 1;
}

duk_ret_t jsUiPrompt(duk_context* ctx) {
    if (!gSim) { duk_push_string(ctx, ""); return 1; }
    std::string title = (duk_get_top(ctx) > 0 && !duk_is_undefined(ctx, 0) && !duk_is_null(ctx, 0))
                        ? duk_safe_to_string(ctx, 0) : "Enter input:";
    std::string input = (duk_get_top(ctx) > 1 && !duk_is_undefined(ctx, 1) && !duk_is_null(ctx, 1))
                        ? duk_safe_to_string(ctx, 1) : "";

    gSim->ensureBuffers();
    std::vector<uint32_t> savedFb = gSim->frameBuffer;
    gSim->keyQueue.clear();
    bool waitRelease = gSim->touchPressed;
    bool btnDown = false;
    bool accepted = false;
    bool cancelled = false;

    int bw = gSim->logicalWidth;
    int bh = gSim->logicalHeight;
    int mw = std::min(bw - 12, 224);
    int mh = std::min(bh - 12, 108);
    int mx = (bw - mw) / 2;
    int my = (bh - mh) / 2;
    int btnY = my + mh - 26;
    int btnW = std::max(36, (mw - 24) / 2);
    int okX = mx + 8;
    int cancelX = mx + mw - 8 - btnW;

    while (!gSim->quitRequested && !gSim->reloadRequested && !gSim->exitRequested) {
        gSim->pumpEvents();

        while (!gSim->keyQueue.empty()) {
            KeyEvent ev = gSim->keyQueue.front();
            gSim->keyQueue.pop_front();
            if (ev.code == 13) { accepted = true; break; }
            if (ev.code == 27) { cancelled = true; break; }
            if (ev.code == 8) {
                if (!input.empty()) input.pop_back();
            } else if (ev.ch >= 32 && ev.ch < 127) {
                input.push_back(ev.ch);
            }
        }
        if (accepted || cancelled) break;

        if (waitRelease) {
            if (!gSim->touchPressed) waitRelease = false;
        } else {
            if (gSim->touchPressed) {
                btnDown = true;
            } else if (btnDown) {
                btnDown = false;
                int tx = gSim->touchX, ty = gSim->touchY;
                if (tx >= okX && tx < okX + btnW && ty >= btnY && ty < btnY + 18) {
                    accepted = true; break;
                }
                if (tx >= cancelX && tx < cancelX + btnW && ty >= btnY && ty < btnY + 18) {
                    cancelled = true; break;
                }
            }
        }

        gSim->frameBuffer = savedFb;
        fbFillRoundRect(gSim->frameBuffer, bw, bh, mx, my, mw, mh, 6, 0xFF141B24u);
        fbDrawRoundRect(gSim->frameBuffer, bw, bh, mx, my, mw, mh, 6, 0xFF3B82F6u);

        size_t maxTitleChars = static_cast<size_t>(std::max(1, (mw - 16) / 6));
        std::string visTitle = title.size() > maxTitleChars ? title.substr(0, maxTitleChars) : title;
        fbDrawString(gSim->frameBuffer, bw, bh, visTitle, mx + 8, my + 8, 1, 0xFFF8FAFCu, 0, false);

        fbFillRect(gSim->frameBuffer, bw, bh, mx + 8, my + 24, mw - 16, 22, 0xFF0B0F17u);
        fbDrawRect(gSim->frameBuffer, bw, bh, mx + 8, my + 24, mw - 16, 22, 0xFF64748Bu);

        bool blink = ((SDL_GetTicks() / 500) % 2) == 0;
        std::string shown = input + (blink ? "_" : " ");
        size_t maxInChars = static_cast<size_t>(std::max(1, (mw - 24) / 6));
        if (shown.size() > maxInChars) shown = shown.substr(shown.size() - maxInChars);
        fbDrawString(gSim->frameBuffer, bw, bh, shown, mx + 12, my + 31, 1, 0xFF4ADE80u, 0, false);

        fbDrawString(gSim->frameBuffer, bw, bh, "TYPE + ENTER / ESC", mx + 8, my + 52, 1, 0xFF94A3B8u, 0, false);

        fbFillRoundRect(gSim->frameBuffer, bw, bh, okX, btnY, btnW, 18, 4, 0xFF16A34Au);
        fbDrawString(gSim->frameBuffer, bw, bh, "OK", okX + (btnW - 12) / 2, btnY + 5, 1, 0xFFFFFFFFu, 0, false);

        fbFillRoundRect(gSim->frameBuffer, bw, bh, cancelX, btnY, btnW, 18, 4, 0xFFDC2626u);
        fbDrawString(gSim->frameBuffer, bw, bh, "CANCEL", cancelX + (btnW - 36) / 2, btnY + 5, 1, 0xFFFFFFFFu, 0, false);

        gSim->render();
#ifdef __EMSCRIPTEN__
        emscripten_sleep(16);
#else
        SDL_Delay(16);
#endif
    }

    gSim->frameBuffer = savedFb;
    gSim->render();
    checkAbort(ctx);

    if (accepted) duk_push_string(ctx, input.c_str());
    else duk_push_string(ctx, "");
    return 1;
}

duk_ret_t jsTrackballRead(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_object(ctx);
    TrackballState tb = gSim ? gSim->trackball : TrackballState{};
    duk_push_int(ctx, tb.dx); duk_put_prop_string(ctx, -2, "dx");
    duk_push_int(ctx, tb.dy); duk_put_prop_string(ctx, -2, "dy");
    duk_push_int(ctx, gSim ? gSim->touchX : 0); duk_put_prop_string(ctx, -2, "x");
    duk_push_int(ctx, gSim ? gSim->touchY : 0); duk_put_prop_string(ctx, -2, "y");
    duk_push_boolean(ctx, tb.up ? 1 : 0); duk_put_prop_string(ctx, -2, "up");
    duk_push_boolean(ctx, tb.down ? 1 : 0); duk_put_prop_string(ctx, -2, "down");
    duk_push_boolean(ctx, tb.left ? 1 : 0); duk_put_prop_string(ctx, -2, "left");
    duk_push_boolean(ctx, tb.right ? 1 : 0); duk_put_prop_string(ctx, -2, "right");
    duk_push_boolean(ctx, tb.clicked ? 1 : 0); duk_put_prop_string(ctx, -2, "pressed");
    duk_push_boolean(ctx, tb.clicked ? 1 : 0); duk_put_prop_string(ctx, -2, "clicked");
    if (gSim) gSim->trackball = TrackballState{};
    return 1;
}

duk_ret_t jsTrackballDelta(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_object(ctx);
    duk_push_int(ctx, gSim ? gSim->trackball.dx : 0); duk_put_prop_string(ctx, -2, "dx");
    duk_push_int(ctx, gSim ? gSim->trackball.dy : 0); duk_put_prop_string(ctx, -2, "dy");
    if (gSim) { gSim->trackball.dx = 0; gSim->trackball.dy = 0; }
    return 1;
}

duk_ret_t jsTrackballClicked(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    bool c = gSim && gSim->trackball.clicked;
    if (gSim) gSim->trackball.clicked = false;
    duk_push_boolean(ctx, c ? 1 : 0);
    return 1;
}

duk_ret_t jsTrackballRaw(duk_context* ctx) {
    if (gSim) gSim->pumpEvents();
    duk_push_object(ctx);
    TrackballState tb = gSim ? gSim->trackball : TrackballState{};
    duk_push_int(ctx, tb.up ? 1 : 0);    duk_put_prop_string(ctx, -2, "up");
    duk_push_int(ctx, tb.down ? 1 : 0);  duk_put_prop_string(ctx, -2, "down");
    duk_push_int(ctx, tb.left ? 1 : 0);  duk_put_prop_string(ctx, -2, "left");
    duk_push_int(ctx, tb.right ? 1 : 0); duk_put_prop_string(ctx, -2, "right");
    return 1;
}

// ---------------- GPIO / PWM / I2C ----------------
duk_ret_t jsGpioPinMode(duk_context* ctx) {
    if (!gSim) return 0;
    int pin = duk_to_int(ctx, 0);
    int mode = duk_to_int(ctx, 1);
    gSim->gpioPins[pin].mode = mode;
    return 0;
}

duk_ret_t jsGpioDigitalWrite(duk_context* ctx) {
    if (!gSim) return 0;
    int pin = duk_to_int(ctx, 0);
    int val = duk_to_int(ctx, 1) ? 1 : 0;
    gSim->gpioPins[pin].digitalVal = val;
    return 0;
}

duk_ret_t jsGpioDigitalRead(duk_context* ctx) {
    int pin = duk_to_int(ctx, 0);
    int val = (gSim && gSim->gpioPins.count(pin)) ? gSim->gpioPins[pin].digitalVal : 0;
    duk_push_int(ctx, val);
    return 1;
}

duk_ret_t jsGpioAnalogRead(duk_context* ctx) {
    int pin = duk_to_int(ctx, 0);
    int val = (gSim && gSim->gpioPins.count(pin)) ? gSim->gpioPins[pin].analogVal : 0;
    duk_push_int(ctx, val);
    return 1;
}

duk_ret_t jsGpioAnalogWrite(duk_context* ctx) {
    if (!gSim) return 0;
    int pin = duk_to_int(ctx, 0);
    int val = std::clamp(duk_to_int(ctx, 1), 0, 4095);
    gSim->gpioPins[pin].analogVal = val;
    gSim->gpioPins[pin].digitalVal = val > 0 ? 1 : 0;
    return 0;
}

duk_ret_t jsGpioPulseIn(duk_context* ctx) { (void)ctx; duk_push_int(ctx, 0); return 1; }

duk_ret_t jsPwmSetup(duk_context* ctx) {
    if (!gSim) { duk_push_int(ctx, -1); return 1; }
    int pin = duk_to_int(ctx, 0);
    int freq = duk_get_int_default(ctx, 1, 5000);
    int ch = duk_get_int_default(ctx, 3, pin % 8);
    gSim->gpioPins[pin].pwmFreq = freq;
    duk_push_int(ctx, ch);
    return 1;
}

duk_ret_t jsPwmWrite(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    int ch = duk_to_int(ctx, 0);
    int duty = duk_to_int(ctx, 1);
    gSim->gpioPins[ch].pwmDuty = duty;
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsPwmFreq(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    int ch = duk_to_int(ctx, 0);
    gSim->gpioPins[ch].pwmFreq = duk_to_int(ctx, 1);
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsPwmTone(duk_context* ctx) {
    if (gSim) {
        int ch = duk_to_int(ctx, 0);
        int freq = duk_to_int(ctx, 1);
        gSim->gpioPins[ch].pwmFreq = freq;
    }
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsPwmNoopBool(duk_context* ctx) { duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsPwmGetChannel(duk_context* ctx) { duk_push_int(ctx, duk_get_int_default(ctx, 0, 0) % 8); return 1; }
duk_ret_t jsPwmReset(duk_context* ctx) { (void)ctx; return 0; }

duk_ret_t jsI2cBegin(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsI2cEnd(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsI2cScan(duk_context* ctx) { duk_push_array(ctx); return 1; }
duk_ret_t jsI2cPing(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 0); return 1; }
duk_ret_t jsI2cReadReg(duk_context* ctx) { (void)ctx; duk_push_int(ctx, -1); return 1; }
duk_ret_t jsI2cWriteBool(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsI2cReadBytes(duk_context* ctx) {
    int len = std::clamp(duk_get_int_default(ctx, 2, 0), 0, 1024);
    pushUint8Array(ctx, nullptr, static_cast<size_t>(len));
    return 1;
}

// ---------------- Crypto (SHA-256, SHA-512, HMAC, AES-CBC, TRNG, RSA) ----------------
std::vector<uint8_t> getBytesArg(duk_context* ctx, duk_idx_t idx) {
    if (duk_is_buffer_data(ctx, idx)) {
        duk_size_t len = 0;
        const uint8_t* p = static_cast<const uint8_t*>(duk_get_buffer_data(ctx, idx, &len));
        return std::vector<uint8_t>(p, p + len);
    }
    duk_size_t len = 0;
    const char* s = duk_safe_to_lstring(ctx, idx, &len);
    const uint8_t* p = reinterpret_cast<const uint8_t*>(s);
    return std::vector<uint8_t>(p, p + len);
}

duk_ret_t jsCryptoSha256(duk_context* ctx) {
    auto data = getBytesArg(ctx, 0);
    auto digest = sha256Raw(data.data(), data.size());
    std::string hex = toHex(digest.data(), digest.size());
    duk_push_string(ctx, hex.c_str());
    return 1;
}

duk_ret_t jsCryptoHmacSha256(duk_context* ctx) {
    auto key = getBytesArg(ctx, 0);
    auto msg = getBytesArg(ctx, 1);
    if (key.size() > 64) {
        auto hashed = sha256Raw(key.data(), key.size());
        key.assign(hashed.begin(), hashed.end());
    }
    key.resize(64, 0x00);

    std::vector<uint8_t> ipad(64), opad(64);
    for (size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<uint8_t>(key[i] ^ 0x36u);
        opad[i] = static_cast<uint8_t>(key[i] ^ 0x5cu);
    }
    ipad.insert(ipad.end(), msg.begin(), msg.end());
    auto inner = sha256Raw(ipad.data(), ipad.size());
    opad.insert(opad.end(), inner.begin(), inner.end());
    auto outer = sha256Raw(opad.data(), opad.size());
    std::string hex = toHex(outer.data(), outer.size());
    duk_push_string(ctx, hex.c_str());
    return 1;
}

duk_ret_t jsCryptoRandomBytes(duk_context* ctx) {
    int n = std::clamp(duk_get_int_default(ctx, 0, 16), 1, 4096);
    std::vector<uint8_t> out(static_cast<size_t>(n));
    std::uniform_int_distribution<int> dist(0, 255);
    for (int i = 0; i < n; ++i) out[static_cast<size_t>(i)] = static_cast<uint8_t>(dist(simRng()));
    duk_push_string(ctx, toHex(out.data(), out.size()).c_str());
    return 1;
}

std::array<uint8_t, 64> sha512Raw(const uint8_t* data, size_t len) {
    static const uint64_t K[80] = {
        0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
        0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
        0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
        0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
        0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
        0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
        0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
        0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
        0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
        0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
        0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
        0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
        0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
        0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
        0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
        0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
        0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
    };
    uint64_t h[8] = {
        0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL
    };
    auto rotr = [](uint64_t x, uint32_t n) { return (x >> n) | (x << (64 - n)); };
    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80);
    while ((msg.size() % 128) != 112) msg.push_back(0x00);
    uint64_t bitLenLo = static_cast<uint64_t>(len) * 8ULL;
    for (int i = 0; i < 8; ++i) msg.push_back(0x00);
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<uint8_t>((bitLenLo >> (i * 8)) & 0xFF));

    for (size_t off = 0; off < msg.size(); off += 128) {
        uint64_t w[80]{};
        for (int i = 0; i < 16; ++i) {
            for (int b = 0; b < 8; ++b) w[i] = (w[i] << 8) | msg[off + i * 8 + b];
        }
        for (int i = 16; i < 80; ++i) {
            uint64_t s0 = rotr(w[i - 15], 1) ^ rotr(w[i - 15], 8) ^ (w[i - 15] >> 7);
            uint64_t s1 = rotr(w[i - 2], 19) ^ rotr(w[i - 2], 61) ^ (w[i - 2] >> 6);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint64_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], hh=h[7];
        for (int i = 0; i < 80; ++i) {
            uint64_t S1 = rotr(e, 14) ^ rotr(e, 18) ^ rotr(e, 41);
            uint64_t ch = (e & f) ^ ((~e) & g);
            uint64_t t1 = hh + S1 + ch + K[i] + w[i];
            uint64_t S0 = rotr(a, 28) ^ rotr(a, 34) ^ rotr(a, 39);
            uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint64_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    std::array<uint8_t, 64> out{};
    for (int i = 0; i < 8; ++i) {
        for (int b = 0; b < 8; ++b) out[i * 8 + b] = static_cast<uint8_t>((h[i] >> ((7 - b) * 8)) & 0xFF);
    }
    return out;
}

duk_ret_t jsCryptoSha512(duk_context* ctx) {
    auto data = getBytesArg(ctx, 0);
    auto d = sha512Raw(data.data(), data.size());
    duk_push_string(ctx, toHex(d.data(), d.size()).c_str());
    return 1;
}

namespace AesCore {
    static const uint8_t SBOX[256] = {
        0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
        0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
        0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
        0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
        0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
        0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
        0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
        0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
        0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
        0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
        0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
        0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
        0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
        0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
        0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
        0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
    };
    const std::array<uint8_t, 256>& invSbox() {
        static std::array<uint8_t, 256> inv = [] {
            std::array<uint8_t, 256> a{};
            for (int i = 0; i < 256; ++i) a[SBOX[i]] = static_cast<uint8_t>(i);
            return a;
        }();
        return inv;
    }
    inline uint8_t gfMul(uint8_t a, uint8_t b) {
        uint8_t p = 0;
        for (int i = 0; i < 8; ++i) {
            if (b & 1) p ^= a;
            bool hi = (a & 0x80) != 0;
            a <<= 1;
            if (hi) a ^= 0x1B;
            b >>= 1;
        }
        return p;
    }
    void expandKey(const std::vector<uint8_t>& key, std::array<uint8_t, 240>& rk, int& nr) {
        static const uint8_t rcon[11] = {0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36};
        int nk = static_cast<int>(key.size() / 4);
        nr = nk + 6;
        std::memcpy(rk.data(), key.data(), key.size());
        int totalWords = 4 * (nr + 1);
        for (int i = nk; i < totalWords; ++i) {
            uint8_t t[4];
            std::memcpy(t, &rk[(i - 1) * 4], 4);
            if (i % nk == 0) {
                uint8_t tmp = t[0]; t[0] = t[1]; t[1] = t[2]; t[2] = t[3]; t[3] = tmp;
                for (int j = 0; j < 4; ++j) t[j] = SBOX[t[j]];
                t[0] ^= rcon[i / nk];
            } else if (nk > 6 && (i % nk) == 4) {
                for (int j = 0; j < 4; ++j) t[j] = SBOX[t[j]];
            }
            for (int j = 0; j < 4; ++j) rk[i * 4 + j] = rk[(i - nk) * 4 + j] ^ t[j];
        }
    }
    void addRK(uint8_t s[16], const uint8_t* k) { for (int i = 0; i < 16; ++i) s[i] ^= k[i]; }
    void encBlock(const uint8_t in[16], uint8_t out[16], const uint8_t* rk, int nr) {
        uint8_t s[16]; std::memcpy(s, in, 16);
        addRK(s, rk);
        for (int r = 1; r <= nr; ++r) {
            for (int i = 0; i < 16; ++i) s[i] = SBOX[s[i]];
            uint8_t t[16];
            for (int c = 0; c < 4; ++c) for (int row = 0; row < 4; ++row) t[c * 4 + row] = s[((c + row) % 4) * 4 + row];
            std::memcpy(s, t, 16);
            if (r < nr) {
                for (int c = 0; c < 4; ++c) {
                    uint8_t* col = &s[c * 4];
                    uint8_t a=col[0], b=col[1], d=col[2], e=col[3];
                    col[0] = gfMul(2,a)^gfMul(3,b)^d^e;
                    col[1] = a^gfMul(2,b)^gfMul(3,d)^e;
                    col[2] = a^b^gfMul(2,d)^gfMul(3,e);
                    col[3] = gfMul(3,a)^b^d^gfMul(2,e);
                }
            }
            addRK(s, rk + r * 16);
        }
        std::memcpy(out, s, 16);
    }
    void decBlock(const uint8_t in[16], uint8_t out[16], const uint8_t* rk, int nr) {
        const auto& inv = invSbox();
        uint8_t s[16]; std::memcpy(s, in, 16);
        addRK(s, rk + nr * 16);
        for (int r = nr - 1; r >= 0; --r) {
            uint8_t t[16];
            for (int c = 0; c < 4; ++c) for (int row = 0; row < 4; ++row) t[c * 4 + row] = s[((c + 4 - row) % 4) * 4 + row];
            for (int i = 0; i < 16; ++i) s[i] = inv[t[i]];
            addRK(s, rk + r * 16);
            if (r > 0) {
                for (int c = 0; c < 4; ++c) {
                    uint8_t* col = &s[c * 4];
                    uint8_t a=col[0], b=col[1], d=col[2], e=col[3];
                    col[0] = gfMul(0x0E,a)^gfMul(0x0B,b)^gfMul(0x0D,d)^gfMul(0x09,e);
                    col[1] = gfMul(0x09,a)^gfMul(0x0E,b)^gfMul(0x0B,d)^gfMul(0x0D,e);
                    col[2] = gfMul(0x0D,a)^gfMul(0x09,b)^gfMul(0x0E,d)^gfMul(0x0B,e);
                    col[3] = gfMul(0x0B,a)^gfMul(0x0D,b)^gfMul(0x09,d)^gfMul(0x0E,e);
                }
            }
        }
        std::memcpy(out, s, 16);
    }
}

std::vector<uint8_t> normalizeAesKey(std::vector<uint8_t> k) {
    if (k.size() == 16 || k.size() == 24 || k.size() == 32) return k;
    auto h = sha256Raw(k.data(), k.size());
    return std::vector<uint8_t>(h.begin(), h.end());
}

duk_ret_t jsCryptoAesEncrypt(duk_context* ctx) {
    std::vector<uint8_t> key, pt, ivBytes(16, 0);
    bool guideMode = !duk_is_buffer_data(ctx, 0) && duk_is_string(ctx, 1);
    if (guideMode) {
        pt = getBytesArg(ctx, 0);
        if (!hexToBytes(duk_safe_to_string(ctx, 1), key) ||
            (key.size() != 16 && key.size() != 24 && key.size() != 32)) {
            duk_push_string(ctx, ""); return 1;
        }
        std::vector<uint8_t> ivTmp;
        if (duk_get_top(ctx) > 2 && duk_is_string(ctx, 2) &&
            hexToBytes(duk_to_string(ctx, 2), ivTmp) && ivTmp.size() == 16) {
            ivBytes = ivTmp;
        } else {
            duk_push_string(ctx, ""); return 1;
        }
    } else {
        key = normalizeAesKey(getBytesArg(ctx, 0));
        pt = getBytesArg(ctx, 1);
        if (duk_get_top(ctx) > 2 && !duk_is_undefined(ctx, 2) && !duk_is_null(ctx, 2)) {
            auto ivArg = getBytesArg(ctx, 2);
            std::memcpy(ivBytes.data(), ivArg.data(), std::min<size_t>(16, ivArg.size()));
        }
    }

    uint8_t pad = static_cast<uint8_t>(16 - (pt.size() % 16));
    pt.insert(pt.end(), pad, pad);

    std::array<uint8_t, 240> rk{};
    int nr = 10;
    AesCore::expandKey(key, rk, nr);

    std::vector<uint8_t> ct(pt.size());
    uint8_t prev[16]; std::memcpy(prev, ivBytes.data(), 16);
    for (size_t off = 0; off < pt.size(); off += 16) {
        uint8_t blk[16];
        for (int i = 0; i < 16; ++i) blk[i] = pt[off + i] ^ prev[i];
        AesCore::encBlock(blk, &ct[off], rk.data(), nr);
        std::memcpy(prev, &ct[off], 16);
    }
    if (guideMode) duk_push_string(ctx, base64Encode(ct.data(), ct.size()).c_str());
    else pushUint8Array(ctx, ct.data(), ct.size());
    return 1;
}

duk_ret_t jsCryptoAesDecrypt(duk_context* ctx) {
    std::vector<uint8_t> key, ct, ivBytes(16, 0);
    bool guideMode = !duk_is_buffer_data(ctx, 0) && duk_is_string(ctx, 0) && duk_is_string(ctx, 1);
    if (guideMode) {
        if (!base64Decode(duk_safe_to_string(ctx, 0), ct) || ct.size() < 16 || (ct.size() % 16) != 0) {
            duk_push_string(ctx, ""); return 1;
        }
        if (!hexToBytes(duk_safe_to_string(ctx, 1), key) ||
            (key.size() != 16 && key.size() != 24 && key.size() != 32)) {
            duk_push_string(ctx, ""); return 1;
        }
        std::vector<uint8_t> ivTmp;
        if (duk_get_top(ctx) > 2 && duk_is_string(ctx, 2) &&
            hexToBytes(duk_to_string(ctx, 2), ivTmp) && ivTmp.size() == 16) {
            ivBytes = ivTmp;
        } else {
            duk_push_string(ctx, ""); return 1;
        }
    } else {
        key = normalizeAesKey(getBytesArg(ctx, 0));
        ct = getBytesArg(ctx, 1);
        if (ct.size() < 16 || (ct.size() % 16) != 0) { duk_push_null(ctx); return 1; }
        if (duk_get_top(ctx) > 2 && !duk_is_undefined(ctx, 2) && !duk_is_null(ctx, 2)) {
            auto ivArg = getBytesArg(ctx, 2);
            std::memcpy(ivBytes.data(), ivArg.data(), std::min<size_t>(16, ivArg.size()));
        }
    }

    std::array<uint8_t, 240> rk{};
    int nr = 10;
    AesCore::expandKey(key, rk, nr);

    std::vector<uint8_t> pt(ct.size());
    uint8_t prev[16]; std::memcpy(prev, ivBytes.data(), 16);
    for (size_t off = 0; off < ct.size(); off += 16) {
        uint8_t blk[16];
        AesCore::decBlock(&ct[off], blk, rk.data(), nr);
        for (int i = 0; i < 16; ++i) pt[off + i] = blk[i] ^ prev[i];
        std::memcpy(prev, &ct[off], 16);
    }
    uint8_t pad = pt.back();
    if (pad < 1 || pad > 16 || pad > pt.size()) {
        if (guideMode) duk_push_string(ctx, ""); else duk_push_null(ctx);
        return 1;
    }
    for (size_t i = pt.size() - pad; i < pt.size(); ++i) {
        if (pt[i] != pad) {
            if (guideMode) duk_push_string(ctx, ""); else duk_push_null(ctx);
            return 1;
        }
    }
    pt.resize(pt.size() - pad);

    bool asBinary = !guideMode && duk_get_top(ctx) > 3 && (duk_to_boolean(ctx, 3) != 0);
    if (asBinary) pushUint8Array(ctx, pt.data(), pt.size());
    else duk_push_lstring(ctx, reinterpret_cast<const char*>(pt.data()), pt.size());
    return 1;
}

duk_ret_t jsCryptoRsaVerify(duk_context* ctx) {
    (void)ctx;
    if (gSim) gSim->log("[Crypto] rsaVerify mocked (returns false in sim)");
    duk_push_boolean(ctx, 0);
    return 1;
}

// ---------------- Subsystem State ----------------
struct SimGpsState {
    bool available = true;
    bool enabled = false;
    bool running = false;
    bool permissionGranted = true;
    double lat = 23.8103;
    double lng = 90.4125;
    double alt = 14.2;
    double speedKmh = 1.8;
    double courseDeg = 45.0;
    double hdop = 1.1;
    int satellites = 8;
    int visibleSatellites = 12;
    double avgSnr = 35.4;
    int baud = 38400;
    int rateHz = 1;
    int nextWatchId = 1;
    Uint32 lastWatchTickMs = 0;
    std::vector<int> watchIds;
};

struct SimBleState {
    bool enabled = false;
    bool scanning = false;
    bool advertising = false;
    bool serverRunning = false;
    bool hidBegun = false;
    int txPower = 3;
    std::string deviceName = "KryonOS-Sim";
    std::string mac = "A4:C1:38:7B:2E:10";
    std::string advName = "KryonOS-BLE";
    uint32_t lastScanTickMs = 0;
};

struct SimWifiState {
    bool connected = false;
    bool hasInternet = false;
    std::string ssid = "KryonLab-Sim";
    std::string ip = "0.0.0.0";
    int rssi = -58;
};

struct SimHttpState {
    bool running = false;
    int port = 80;
    uint32_t reqCount = 0;
    int nextRouteId = 1;
    struct Route { int id; std::string method; std::string pattern; bool isMiddleware; };
    std::vector<Route> routes;
    bool hasNotFound = false;
    std::vector<std::pair<std::string, std::string>> staticMounts;
};

struct SimLocalAiState {
    bool loaded = false;
    std::string modelPath;
    std::string lastError;
    double temperature = 0.7;
    int topK = 40;
    double topP = 0.9;
    double scale = 1.0;
    int lastOx = 0, lastOy = 0, lastClassId = 0;
};

struct SimIpcMsg {
    std::string from;
    std::string target;
    std::string action;
    std::string jsonPayload;
};

SimGpsState gGps;
SimBleState gBle;
SimWifiState gWifi;
SimHttpState gHttp;
SimLocalAiState gLocalAi;
std::deque<SimIpcMsg> gIpcInbox;
bool gInTick = false;

// ---------------- Notification / IPC / Device / Speaker ----------------
duk_ret_t jsNotifyShow(duk_context* ctx) {
    if (!gSim) { duk_push_int(ctx, -1); return 1; }
    std::string msg, type = "info";
    int dur = 3000;
    if (duk_is_object(ctx, 0)) {
        std::string title, body;
        duk_get_prop_string(ctx, 0, "title");
        if (duk_is_string(ctx, -1)) title = duk_to_string(ctx, -1);
        duk_pop(ctx);
        duk_get_prop_string(ctx, 0, "message");
        if (duk_is_string(ctx, -1)) body = duk_to_string(ctx, -1);
        duk_pop(ctx);
        duk_get_prop_string(ctx, 0, "icon");
        if (duk_is_string(ctx, -1)) type = duk_to_string(ctx, -1);
        duk_pop(ctx);
        duk_get_prop_string(ctx, 0, "duration");
        if (duk_is_number(ctx, -1)) dur = std::clamp(duk_to_int(ctx, -1), 500, 15000);
        duk_pop(ctx);
        msg = title.empty() ? body : (body.empty() ? title : (title + ": " + body));
    } else {
        const char* s = duk_safe_to_string(ctx, 0);
        msg = s ? s : "";
        if (duk_get_top(ctx) > 1 && duk_is_string(ctx, 1)) type = duk_to_string(ctx, 1);
        if (duk_get_top(ctx) > 2 && duk_is_number(ctx, 2)) dur = std::max(300, duk_to_int(ctx, 2));
    }
    gSim->pushNotification(msg, type, dur);
    duk_push_int(ctx, gNextNotifId++);
    return 1;
}

duk_ret_t jsNotifyDismiss(duk_context* ctx) {
    (void)ctx;
    bool had = gSim && !gSim->notifications.empty();
    if (had) gSim->notifications.pop_front();
    duk_push_boolean(ctx, had ? 1 : 0);
    return 1;
}

duk_ret_t jsNotifyClearAll(duk_context* ctx) {
    (void)ctx;
    if (gSim) gSim->notifications.clear();
    return 0;
}

duk_ret_t jsNotifyIsActive(duk_context* ctx) {
    duk_push_boolean(ctx, (gSim && !gSim->notifications.empty()) ? 1 : 0);
    return 1;
}

duk_ret_t jsIpcGetLaunchArgsSafe(duk_context* ctx) {
    std::string raw = (gSim && !gSim->launchArgsJson.empty()) ? gSim->launchArgsJson : "{}";
    duk_push_string(ctx, raw.c_str());
    if (duk_peval_string(ctx, "(function(s){ try { return JSON.parse(s); } catch(e) { return {}; } })") == 0) {
        duk_insert(ctx, -2);
        if (duk_pcall(ctx, 1) != 0) { duk_pop(ctx); duk_push_object(ctx); }
    } else {
        duk_pop_2(ctx);
        duk_push_object(ctx);
    }
    return 1;
}

duk_ret_t jsIpcLaunch(duk_context* ctx) {
    const char* target = duk_safe_to_string(ctx, 0);
    if (gSim) gSim->log(std::string("IPC.launch requested: ") + (target ? target : ""));
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsIpcSendV3(duk_context* ctx) {
    std::string target = duk_get_string_default(ctx, 0, "");
    std::string action = (duk_get_top(ctx) >= 3) ? duk_get_string_default(ctx, 1, "") : "";
    int payloadIdx = (duk_get_top(ctx) >= 3) ? 2 : 1;
    duk_dup(ctx, payloadIdx);
    const char* enc = duk_json_encode(ctx, -1);
    gIpcInbox.push_back({"app", target, action, enc ? enc : "null"});
    duk_pop(ctx);
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsIpcOnMessageV3(duk_context* ctx) {
    if (!duk_is_function(ctx, 0)) return 0;
    duk_push_global_stash(ctx);
    if (!duk_get_prop_string(ctx, -1, "__ipc_cbs")) {
        duk_pop(ctx);
        duk_push_array(ctx);
        duk_dup(ctx, -1);
        duk_put_prop_string(ctx, -3, "__ipc_cbs");
    }
    duk_uarridx_t len = static_cast<duk_uarridx_t>(duk_get_length(ctx, -1));
    duk_dup(ctx, 0);
    duk_put_prop_index(ctx, -2, len);
    duk_pop_2(ctx);
    return 0;
}

duk_ret_t jsDeviceName(duk_context* ctx) { duk_push_string(ctx, "KryonOS Desktop Simulator"); return 1; }
duk_ret_t jsDeviceChip(duk_context* ctx) { duk_push_string(ctx, "ESP32-S3 (Simulated)"); return 1; }
duk_ret_t jsDeviceBattery(duk_context* ctx) { duk_push_int(ctx, 100); return 1; }
duk_ret_t jsDeviceCharging(duk_context* ctx) { duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsDeviceGetBrightness(duk_context* ctx) { duk_push_int(ctx, gSim ? gSim->brightness : 255); return 1; }
duk_ret_t jsDeviceSetBrightness(duk_context* ctx) {
    if (gSim) gSim->brightness = std::clamp(duk_to_int(ctx, 0), 0, 255);
    return 0;
}
duk_ret_t jsDevTotalHeap(duk_context* ctx) { duk_push_int(ctx, 320 * 1024); return 1; }
duk_ret_t jsDevFreePsram(duk_context* ctx) { duk_push_int(ctx, 6 * 1024 * 1024); return 1; }
duk_ret_t jsDevTotalPsram(duk_context* ctx) { duk_push_int(ctx, 8 * 1024 * 1024); return 1; }
duk_ret_t jsDevCpuFreq(duk_context* ctx) { duk_push_int(ctx, 240); return 1; }
duk_ret_t jsDevMac(duk_context* ctx) { duk_push_string(ctx, gBle.mac.c_str()); return 1; }
duk_ret_t jsDevBoolTrue(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsDevVoltage(duk_context* ctx) { duk_push_number(ctx, 4.12); return 1; }
duk_ret_t jsDevZero(duk_context* ctx) { duk_push_int(ctx, 0); return 1; }
duk_ret_t jsDevDischargeMin(duk_context* ctx) { duk_push_int(ctx, 360); return 1; }
duk_ret_t jsDevHasKbd(duk_context* ctx) {
    bool has = gSim && (gSim->boardProfile.find("T-Deck") != std::string::npos ||
                        gSim->boardProfile.find("Cardputer") != std::string::npos);
    duk_push_boolean(ctx, has ? 1 : 0);
    return 1;
}
duk_ret_t jsDevHasTrackball(duk_context* ctx) {
    bool has = gSim && (gSim->boardProfile.find("T-Deck") != std::string::npos);
    duk_push_boolean(ctx, has ? 1 : 0);
    return 1;
}

static void stopWebAudio() {
#ifdef __EMSCRIPTEN__
    EM_ASM({
        if (window.__kryonAudio) {
            try { window.__kryonAudio.pause(); } catch (e) {}
            window.__kryonAudio = null;
        }
        if (window.__kryonAudioUrl) {
            try { URL.revokeObjectURL(window.__kryonAudioUrl); } catch (e) {}
            window.__kryonAudioUrl = null;
        }
    });
#endif
}

static void cleanupWebNet() {
#ifdef __EMSCRIPTEN__
    EM_ASM({
        if (window.__kryonSockets) {
            Object.keys(window.__kryonSockets).forEach(function(k) {
                try {
                    var s = window.__kryonSockets[k];
                    if (s && s.ws) s.ws.close();
                } catch (e) {}
            });
        }
        window.__kryonSockets = {};
        window.__kryonHttpJobs = {};
    });
    stopWebAudio();
#endif
}

static bool playAudioFileFromVfs(const char* rawPath) {
    if (!gSim || !rawPath) return false;
#ifdef __EMSCRIPTEN__
    fs::path host; std::string drive;
    if (!resolveVfsPath(rawPath, host, drive)) return false;
    std::ifstream f(host, std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return false;

    std::string ext = host.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    const char* mime = (ext == ".wav") ? "audio/wav" : (ext == ".ogg" ? "audio/ogg" : "audio/mpeg");

    stopWebAudio();
    EM_ASM({
        try {
            var u8 = new Uint8Array(HEAPU8.subarray($0, $0 + $1));
            var blob = new Blob([u8], { type: UTF8ToString($2) });
            var url = URL.createObjectURL(blob);
            var a = new Audio(url);
            a.volume = Math.max(0, Math.min(1, $3 / 100.0));
            a.muted = ($4 !== 0);
            window.__kryonAudio = a;
            window.__kryonAudioUrl = url;
            a.play().catch(function(){});
        } catch (e) {}
    }, reinterpret_cast<uintptr_t>(bytes.data()), static_cast<int>(bytes.size()), mime,
       gSim->volume, gSpeakerMuted ? 1 : 0);
    return true;
#else
    (void)rawPath;
    return true;
#endif
}

duk_ret_t jsSpeakerPlay(duk_context* ctx) {
    const char* p = duk_safe_to_string(ctx, 0);
    bool ok = playAudioFileFromVfs(p);
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}
duk_ret_t jsSpeakerPlayWav(duk_context* ctx) {
    const char* p = duk_safe_to_string(ctx, 0);
    bool ok = playAudioFileFromVfs(p);
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}
duk_ret_t jsSpeakerStopV3(duk_context* ctx) {
    (void)ctx;
    stopWebAudio();
    if (gSim) { gSim->audioPlaying = false; gSim->audioStopMs = 0; }
    return 0;
}
duk_ret_t jsSpeakerSetVolume(duk_context* ctx) {
    if (gSim) gSim->volume = std::clamp(duk_to_int(ctx, 0), 0, 100);
    return 0;
}
duk_ret_t jsSpeakerGetVolume(duk_context* ctx) { duk_push_int(ctx, gSim ? gSim->volume : 80); return 1; }
duk_ret_t jsSpeakerBeep(duk_context* ctx) {
    int freq = duk_get_int_default(ctx, 0, 1000);
    int dur = duk_get_int_default(ctx, 1, 100);
    if (gSim && !gSpeakerMuted) {
        gSim->audioPlaying = true;
        gSim->audioStopMs = SDL_GetTicks() + static_cast<Uint32>(std::max(50, dur));
        gSim->log("[Audio] beep " + std::to_string(freq) + "Hz " + std::to_string(dur) + "ms");
    }
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsSpeakerPlayBeep(duk_context* ctx) {
    std::string preset = duk_get_string_default(ctx, 0, "beep");
    if (gSim && !gSpeakerMuted) {
        gSim->audioPlaying = true;
        gSim->audioStopMs = SDL_GetTicks() + 120;
        gSim->log("[Audio] playBeep: " + preset);
    }
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsSpeakerMute(duk_context* ctx) {
    gSpeakerMuted = duk_to_boolean(ctx, 0) != 0;
    if (gSpeakerMuted && gSim) gSim->audioPlaying = false;
    return 0;
}
duk_ret_t jsSpeakerIsMuted(duk_context* ctx) { duk_push_boolean(ctx, gSpeakerMuted ? 1 : 0); return 1; }
duk_ret_t jsSpeakerMelody(duk_context* ctx) {
    (void)ctx;
    if (gSim && !gSpeakerMuted) {
        gSim->audioPlaying = true;
        gSim->audioStopMs = SDL_GetTicks() + 1500;
        gSim->log("[Audio] playMelody");
    }
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsSpeakerIsPlaying(duk_context* ctx) {
    duk_push_boolean(ctx, (gSim && gSim->audioPlaying) ? 1 : 0);
    return 1;
}
duk_ret_t jsSpeakerZero(duk_context* ctx) { (void)ctx; duk_push_int(ctx, 0); return 1; }

// ---------------- AI & LocalAI ----------------
duk_ret_t jsAiStatus(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "ready");
    duk_push_boolean(ctx, gWifi.connected ? 1 : 0); duk_put_prop_string(ctx, -2, "connected");
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "gatewayOk");
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "paired");
    duk_push_string(ctx, "offline-sim"); duk_put_prop_string(ctx, -2, "mode");
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "remaining");
    return 1;
}
duk_ret_t jsAiChat(duk_context* ctx) {
    const char* msg = duk_safe_to_string(ctx, 0);
    if (gSim) gSim->log(std::string("[Kryon.ai mock] prompt: ") + (msg ? msg : ""));
    int cbIdx = -1;
    if (duk_get_top(ctx) > 1 && duk_is_function(ctx, 1)) cbIdx = 1;
    else if (duk_get_top(ctx) > 2 && duk_is_function(ctx, 2)) cbIdx = 2;
    if (cbIdx >= 0) {
        duk_dup(ctx, cbIdx);
        duk_push_string(ctx, "Offline simulator mode");
        duk_push_null(ctx);
        if (duk_pcall(ctx, 2) != 0) duk_pop(ctx);
        else duk_pop(ctx);
    }
    duk_push_null(ctx);
    return 1;
}
duk_ret_t jsAiStream(duk_context* ctx) {
    if (duk_is_object(ctx, 0)) {
        if (duk_get_prop_string(ctx, 0, "onToken") && duk_is_function(ctx, -1)) {
            duk_push_string(ctx, "Offline simulator mode");
            if (duk_pcall(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
        } else duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "onComplete") && duk_is_function(ctx, -1)) {
            duk_push_string(ctx, "Offline simulator mode");
            duk_push_object(ctx); duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "remaining");
            if (duk_pcall(ctx, 2) != 0) duk_pop(ctx); else duk_pop(ctx);
        } else duk_pop(ctx);
        duk_push_boolean(ctx, 1);
        return 1;
    }
    const char* msg = duk_safe_to_string(ctx, 0);
    if (gSim) gSim->log(std::string("[Kryon.ai.stream mock] ") + (msg ? msg : ""));
    if (duk_get_top(ctx) > 1 && duk_is_function(ctx, 1)) {
        duk_dup(ctx, 1); duk_push_string(ctx, "Offline simulator mode"); duk_push_boolean(ctx, 1);
        if (duk_pcall(ctx, 2) != 0) duk_pop(ctx); else duk_pop(ctx);
    }
    duk_push_null(ctx);
    return 1;
}
duk_ret_t jsAiExtract(duk_context* ctx) { (void)ctx; duk_push_object(ctx); return 1; }
duk_ret_t jsAiVision(duk_context* ctx) {
    if (gSim) gSim->log("[Kryon.ai.vision mock] Offline simulator mode");
    int cbIdx = (duk_get_top(ctx) > 1 && duk_is_function(ctx, 1)) ? 1 :
                (duk_get_top(ctx) > 2 && duk_is_function(ctx, 2)) ? 2 : -1;
    if (cbIdx >= 0) {
        duk_dup(ctx, cbIdx); duk_push_string(ctx, "Offline simulator mode"); duk_push_null(ctx);
        if (duk_pcall(ctx, 2) != 0) duk_pop(ctx); else duk_pop(ctx);
    }
    duk_push_null(ctx);
    return 1;
}

static const char* kLocalAiClasses[18] = {
    "nebula","crystal","circuit","sunset","forest","ocean",
    "galaxy","aurora","desert","cyber","mountain","flame",
    "glacier","meadow","storm","sakura","prism","void"
};

void renderLocalAiFrame(int classId, int ox, int oy, int scale) {
    if (!gSim) return;
    int w = 0, h = 0;
    auto& buf = simDrawBuffer(w, h);
    uint32_t seed = static_cast<uint32_t>(classId * 2654435761u + 17u);
    for (int py = 0; py < 96; ++py) {
        for (int px = 0; px < 96; ++px) {
            double u = px / 96.0, v = py / 96.0;
            uint8_t r = static_cast<uint8_t>(127.0 + 127.0 * std::sin(u * (3.0 + (classId % 5)) + seed));
            uint8_t g = static_cast<uint8_t>(127.0 + 127.0 * std::cos(v * (3.0 + (classId % 4)) + classId));
            uint8_t b = static_cast<uint8_t>(127.0 + 127.0 * std::sin((u + v) * 4.0 + classId * 0.7));
            uint32_t argb = 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
            fbFillRect(buf, w, h, ox + px * scale, oy + py * scale, scale, scale, argb);
        }
    }
}

duk_ret_t jsLocalAiAvail(duk_context* ctx) { duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsLocalAiLoaded(duk_context* ctx) { duk_push_boolean(ctx, gLocalAi.loaded ? 1 : 0); return 1; }
duk_ret_t jsLocalAiLoad(duk_context* ctx) {
    gLocalAi.modelPath = duk_get_string_default(ctx, 0, "/local/model.kgen");
    gLocalAi.loaded = true;
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsLocalAiLoadObj(duk_context* ctx) {
    gLocalAi.modelPath = duk_get_string_default(ctx, 0, "/local/model.krai");
    gLocalAi.loaded = true;
    duk_push_object(ctx);
    duk_push_string(ctx, "krai-sim"); duk_put_prop_string(ctx, -2, "type");
    duk_push_int(ctx, 3000000);       duk_put_prop_string(ctx, -2, "params");
    duk_push_number(ctx, 2.8);        duk_put_prop_string(ctx, -2, "sizeMB");
    duk_push_string(ctx, "INT8");     duk_put_prop_string(ctx, -2, "quant");
    return 1;
}
duk_ret_t jsLocalAiUnload(duk_context* ctx) { (void)ctx; gLocalAi.loaded = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsLocalAiGetInfo(duk_context* ctx) {
    if (!gLocalAi.loaded) { duk_push_null(ctx); return 1; }
    duk_push_object(ctx);
    duk_push_string(ctx, "krai-sim"); duk_put_prop_string(ctx, -2, "type");
    duk_push_int(ctx, 3000000);       duk_put_prop_string(ctx, -2, "params");
    duk_push_number(ctx, 2.8);        duk_put_prop_string(ctx, -2, "sizeMB");
    duk_push_string(ctx, "INT8");     duk_put_prop_string(ctx, -2, "quant");
    duk_push_int(ctx, 2900000);       duk_put_prop_string(ctx, -2, "memUsed");
    duk_push_int(ctx, 5000000);       duk_put_prop_string(ctx, -2, "psramFree");
    duk_push_int(ctx, 96);            duk_put_prop_string(ctx, -2, "width");
    duk_push_int(ctx, 96);            duk_put_prop_string(ctx, -2, "height");
    duk_push_int(ctx, 18);            duk_put_prop_string(ctx, -2, "classes");
    return 1;
}
duk_ret_t jsLocalAiClasses(duk_context* ctx) {
    duk_push_array(ctx);
    for (int i = 0; i < 18; ++i) {
        duk_push_string(ctx, kLocalAiClasses[i]);
        duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(i));
    }
    return 1;
}
duk_ret_t jsLocalAiGen(duk_context* ctx) {
    if (!gSim) { duk_push_boolean(ctx, 0); return 1; }
    int classId = 0;
    if (duk_is_number(ctx, 0)) {
        classId = std::abs(duk_to_int(ctx, 0)) % 18;
    } else {
        std::string s = duk_safe_to_string(ctx, 0);
        for (int i = 0; i < 18; ++i) if (s == kLocalAiClasses[i]) { classId = i; break; }
    }
    int ox = duk_get_int_default(ctx, 1, 0);
    int oy = duk_get_int_default(ctx, 2, 0);
    int scale = std::max(1, duk_get_int_default(ctx, 3, 1));
    gLocalAi.lastClassId = classId; gLocalAi.lastOx = ox; gLocalAi.lastOy = oy;
    renderLocalAiFrame(classId, ox, oy, scale);
    if (duk_get_top(ctx) > 4 && duk_is_function(ctx, 4)) {
        duk_dup(ctx, 4); duk_push_boolean(ctx, 1);
        if (duk_pcall(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
    }
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsLocalAiGenerateV3(duk_context* ctx) {
    if (!duk_is_object(ctx, 0)) return jsLocalAiGen(ctx);
    std::string prompt;
    int ox = 0, oy = 0;
    duk_get_prop_string(ctx, 0, "prompt");
    if (duk_is_string(ctx, -1)) prompt = duk_to_string(ctx, -1);
    duk_pop(ctx);
    duk_get_prop_string(ctx, 0, "x");
    if (duk_is_number(ctx, -1)) ox = duk_to_int(ctx, -1);
    duk_pop(ctx);
    duk_get_prop_string(ctx, 0, "y");
    if (duk_is_number(ctx, -1)) oy = duk_to_int(ctx, -1);
    duk_pop(ctx);

    bool hasOnToken = false;
    if (duk_get_prop_string(ctx, 0, "onToken") && duk_is_function(ctx, -1)) {
        hasOnToken = true;
        duk_push_string(ctx, "[Offline Sim AI] "); duk_push_int(ctx, 1);
        if (duk_pcall(ctx, 2) != 0) duk_pop(ctx); else duk_pop(ctx);
    } else duk_pop(ctx);

    if (!hasOnToken && !prompt.empty()) {
        int classId = std::abs(static_cast<int>(prompt[0])) % 18;
        gLocalAi.lastClassId = classId; gLocalAi.lastOx = ox; gLocalAi.lastOy = oy;
        renderLocalAiFrame(classId, ox, oy, 1);
    }

    if (duk_get_prop_string(ctx, 0, "onComplete") && duk_is_function(ctx, -1)) {
        if (duk_pcall(ctx, 0) != 0) duk_pop(ctx); else duk_pop(ctx);
    } else duk_pop(ctx);

    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsLocalAiStep(duk_context* ctx) { (void)ctx; duk_push_int(ctx, 1); return 1; }
duk_ret_t jsLocalAiEncode(duk_context* ctx) {
    const char* s = duk_safe_to_string(ctx, 0);
    duk_push_array(ctx);
    for (size_t i = 0; s && s[i]; ++i) {
        duk_push_int(ctx, static_cast<unsigned char>(s[i]));
        duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(i));
    }
    return 1;
}
duk_ret_t jsLocalAiDecode(duk_context* ctx) {
    int tok = duk_get_int_default(ctx, 0, 32);
    char buf[2] = {static_cast<char>(std::clamp(tok, 32, 126)), '\0'};
    duk_push_string(ctx, buf);
    return 1;
}
duk_ret_t jsLocalAiBlitFrame(duk_context* ctx) {
    int ox = duk_get_int_default(ctx, 0, gLocalAi.lastOx);
    int oy = duk_get_int_default(ctx, 1, gLocalAi.lastOy);
    renderLocalAiFrame(gLocalAi.lastClassId, ox, oy, 1);
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsLocalAiSetParam(duk_context* ctx) {
    std::string k = duk_get_string_default(ctx, 0, "");
    double v = duk_get_number_default(ctx, 1, 0.0);
    if (k == "temperature") gLocalAi.temperature = v;
    else if (k == "top_k") gLocalAi.topK = static_cast<int>(v);
    else if (k == "top_p") gLocalAi.topP = v;
    else if (k == "scale") gLocalAi.scale = v;
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsLocalAiReset(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsLocalAiGetLastError(duk_context* ctx) { duk_push_string(ctx, gLocalAi.lastError.c_str()); return 1; }
duk_ret_t jsLocalAiCreateSample(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }

// ---------------- GPS Subsystem ----------------
void pushGpsLocationObj(duk_context* ctx) {
    duk_push_object(ctx);
    bool valid = gGps.enabled && gGps.running;
    duk_push_boolean(ctx, valid ? 1 : 0); duk_put_prop_string(ctx, -2, "valid");
    duk_push_number(ctx, gGps.lat); duk_put_prop_string(ctx, -2, "lat");
    duk_push_number(ctx, gGps.lng); duk_put_prop_string(ctx, -2, "lng");
    duk_push_number(ctx, gGps.lng); duk_put_prop_string(ctx, -2, "lon");
    duk_push_number(ctx, gGps.alt); duk_put_prop_string(ctx, -2, "altitude");
    duk_push_number(ctx, gGps.speedKmh); duk_put_prop_string(ctx, -2, "speed");
    duk_push_number(ctx, gGps.speedKmh / 1.852); duk_put_prop_string(ctx, -2, "speedKnots");
    duk_push_number(ctx, gGps.courseDeg); duk_put_prop_string(ctx, -2, "course");
    duk_push_number(ctx, gGps.hdop * 2.0); duk_put_prop_string(ctx, -2, "accuracy");
    duk_push_number(ctx, gGps.hdop); duk_put_prop_string(ctx, -2, "hdop");
    duk_push_int(ctx, gGps.satellites); duk_put_prop_string(ctx, -2, "satellites");
    duk_push_number(ctx, static_cast<double>(SDL_GetTicks())); duk_put_prop_string(ctx, -2, "age");
    duk_push_number(ctx, static_cast<double>(std::time(nullptr)) * 1000.0); duk_put_prop_string(ctx, -2, "timestamp");
}

double gpsDistanceMeters(double lat1, double lon1, double lat2, double lon2) {
    double r = KRYON_PI_D / 180.0;
    double dLat = (lat2 - lat1) * r, dLon = (lon2 - lon1) * r;
    double a = std::sin(dLat * 0.5) * std::sin(dLat * 0.5) +
               std::cos(lat1 * r) * std::cos(lat2 * r) * std::sin(dLon * 0.5) * std::sin(dLon * 0.5);
    return 6371000.0 * 2.0 * std::atan2(std::sqrt(a), std::sqrt(std::max(0.0, 1.0 - a)));
}

duk_ret_t jsGpsIsAvailable(duk_context* ctx) { duk_push_boolean(ctx, gGps.available ? 1 : 0); return 1; }
duk_ret_t jsGpsIsEnabled(duk_context* ctx) { duk_push_boolean(ctx, gGps.enabled ? 1 : 0); return 1; }
duk_ret_t jsGpsStart(duk_context* ctx) { gGps.enabled = true; gGps.running = true; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsGpsStop(duk_context* ctx) { (void)ctx; gGps.running = false; gGps.enabled = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsGpsHasFix(duk_context* ctx) { duk_push_boolean(ctx, (gGps.enabled && gGps.running) ? 1 : 0); return 1; }
duk_ret_t jsGpsIsValid(duk_context* ctx) { return jsGpsHasFix(ctx); }
duk_ret_t jsGpsGetLocation(duk_context* ctx) {
    if (!gGps.enabled || !gGps.running) { duk_push_null(ctx); return 1; }
    pushGpsLocationObj(ctx);
    return 1;
}
duk_ret_t jsGpsGetLastLocation(duk_context* ctx) {
    pushGpsLocationObj(ctx);
    return 1;
}
duk_ret_t jsGpsGetSatellites(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_int(ctx, gGps.satellites); duk_put_prop_string(ctx, -2, "inUse");
    duk_push_int(ctx, gGps.visibleSatellites); duk_put_prop_string(ctx, -2, "inView");
    duk_push_number(ctx, gGps.avgSnr); duk_put_prop_string(ctx, -2, "avgSnr");
    return 1;
}
duk_ret_t jsGpsGetStatus(duk_context* ctx) {
    bool hasFix = gGps.enabled && gGps.running;
    duk_push_object(ctx);
    duk_push_boolean(ctx, gGps.available ? 1 : 0); duk_put_prop_string(ctx, -2, "available");
    duk_push_boolean(ctx, gGps.enabled ? 1 : 0); duk_put_prop_string(ctx, -2, "enabled");
    duk_push_boolean(ctx, gGps.running ? 1 : 0); duk_put_prop_string(ctx, -2, "running");
    duk_push_boolean(ctx, hasFix ? 1 : 0); duk_put_prop_string(ctx, -2, "hasFix");
    duk_push_string(ctx, hasFix ? "3D" : "none"); duk_put_prop_string(ctx, -2, "fixType");
    duk_push_string(ctx, "u-blox MIA-M10Q (Sim)"); duk_put_prop_string(ctx, -2, "chipModel");
    duk_push_int(ctx, gGps.satellites); duk_put_prop_string(ctx, -2, "satellites");
    duk_push_int(ctx, gGps.satellites); duk_put_prop_string(ctx, -2, "satellitesTracked");
    duk_push_int(ctx, gGps.visibleSatellites); duk_put_prop_string(ctx, -2, "satellitesVisible");
    duk_push_int(ctx, gGps.satellites); duk_put_prop_string(ctx, -2, "satellitesWithSignal");
    duk_push_number(ctx, gGps.avgSnr); duk_put_prop_string(ctx, -2, "avgSnr");
    duk_push_number(ctx, gGps.hdop); duk_put_prop_string(ctx, -2, "hdop");
    duk_push_number(ctx, 1.4); duk_put_prop_string(ctx, -2, "vdop");
    duk_push_int(ctx, 120); duk_put_prop_string(ctx, -2, "ageMs");
    duk_push_int(ctx, static_cast<int>(SDL_GetTicks() / 1000)); duk_put_prop_string(ctx, -2, "searchTimeSec");
    duk_push_int(ctx, 100); duk_put_prop_string(ctx, -2, "sentencesParsed");
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "checksumErrors");
    duk_push_int(ctx, 8192); duk_put_prop_string(ctx, -2, "charsProcessed");
    duk_push_int(ctx, gGps.baud); duk_put_prop_string(ctx, -2, "baud");
    duk_push_int(ctx, gGps.baud); duk_put_prop_string(ctx, -2, "currentBaud");
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "baudLocked");
    duk_push_int(ctx, gGps.rateHz); duk_put_prop_string(ctx, -2, "rateHz");
    duk_push_array(ctx);
    duk_push_string(ctx, "$GPGGA,123519,2348.618,N,09024.750,E,1,08,1.1,14.2,M,0.0,M,,*6A");
    duk_put_prop_index(ctx, -2, 0);
    duk_put_prop_string(ctx, -2, "rawNmea");
    return 1;
}
duk_ret_t jsGpsGetTime(duk_context* ctx) {
    std::time_t now = std::time(nullptr);
    std::tm* gmt = std::gmtime(&now);
    duk_push_object(ctx);
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "valid");
    if (gmt) {
        duk_push_int(ctx, gmt->tm_year + 1900); duk_put_prop_string(ctx, -2, "year");
        duk_push_int(ctx, gmt->tm_mon + 1); duk_put_prop_string(ctx, -2, "month");
        duk_push_int(ctx, gmt->tm_mday); duk_put_prop_string(ctx, -2, "day");
        duk_push_int(ctx, gmt->tm_hour); duk_put_prop_string(ctx, -2, "hour");
        duk_push_int(ctx, gmt->tm_min); duk_put_prop_string(ctx, -2, "minute");
        duk_push_int(ctx, gmt->tm_sec); duk_put_prop_string(ctx, -2, "second");
        duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "centisecond");
    }
    duk_push_number(ctx, static_cast<double>(now) * 1000.0); duk_put_prop_string(ctx, -2, "epochMs");
    return 1;
}
duk_ret_t jsGpsSyncTime(duk_context* ctx) { duk_push_boolean(ctx, (gGps.enabled && gGps.running) ? 1 : 0); return 1; }
duk_ret_t jsGpsGetNMEA(duk_context* ctx) {
    duk_push_string(ctx, "$GPGGA,123519,2348.618,N,09024.750,E,1,08,1.1,14.2,M,0.0,M,,*6A");
    return 1;
}
duk_ret_t jsGpsSetBaud(duk_context* ctx) { gGps.baud = std::max(4800, duk_to_int(ctx, 0)); duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsGpsGetBaud(duk_context* ctx) { duk_push_int(ctx, gGps.baud); return 1; }
duk_ret_t jsGpsSetUpdateRate(duk_context* ctx) { gGps.rateHz = std::clamp(duk_to_int(ctx, 0), 1, 10); duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsGpsDistance(duk_context* ctx) {
    duk_push_number(ctx, gpsDistanceMeters(duk_to_number(ctx, 0), duk_to_number(ctx, 1),
                                           duk_to_number(ctx, 2), duk_to_number(ctx, 3)));
    return 1;
}
duk_ret_t jsGpsCourseTo(duk_context* ctx) {
    double r = KRYON_PI_D / 180.0;
    double lat1 = duk_to_number(ctx, 0) * r, lon1 = duk_to_number(ctx, 1) * r;
    double lat2 = duk_to_number(ctx, 2) * r, lon2 = duk_to_number(ctx, 3) * r;
    double y = std::sin(lon2 - lon1) * std::cos(lat2);
    double x = std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(lon2 - lon1);
    double deg = std::fmod(std::atan2(y, x) * (180.0 / KRYON_PI_D) + 360.0, 360.0);
    duk_push_number(ctx, deg);
    return 1;
}
duk_ret_t jsGpsIsInsideCircle(duk_context* ctx) {
    double d = gpsDistanceMeters(duk_to_number(ctx, 0), duk_to_number(ctx, 1),
                                 duk_to_number(ctx, 2), duk_to_number(ctx, 3));
    duk_push_boolean(ctx, d <= duk_to_number(ctx, 4) ? 1 : 0);
    return 1;
}
duk_ret_t jsGpsHasPermission(duk_context* ctx) { duk_push_boolean(ctx, gGps.permissionGranted ? 1 : 0); return 1; }
duk_ret_t jsGpsRequestPermission(duk_context* ctx) { gGps.permissionGranted = true; duk_push_string(ctx, "granted"); return 1; }
duk_ret_t jsGpsSetMock(duk_context* ctx) {
    gGps.lat = duk_get_number_default(ctx, 0, gGps.lat);
    gGps.lng = duk_get_number_default(ctx, 1, gGps.lng);
    if (duk_get_top(ctx) > 2) gGps.alt = duk_to_number(ctx, 2);
    if (duk_get_top(ctx) > 3) gGps.speedKmh = duk_to_number(ctx, 3);
    return 0;
}
duk_ret_t jsGpsWatch(duk_context* ctx) {
    if (!duk_is_function(ctx, 0)) { duk_push_int(ctx, -1); return 1; }
    int id = gGps.nextWatchId++;
    gGps.watchIds.push_back(id);
    duk_push_global_stash(ctx);
    if (!duk_get_prop_string(ctx, -1, "__gps_watches")) {
        duk_pop(ctx);
        duk_push_object(ctx);
        duk_dup(ctx, -1);
        duk_put_prop_string(ctx, -3, "__gps_watches");
    }
    duk_dup(ctx, 0);
    duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(id));
    duk_pop_2(ctx);
    if (!gGps.running) { gGps.enabled = true; gGps.running = true; }
    duk_push_int(ctx, id);
    return 1;
}
duk_ret_t jsGpsClearWatch(duk_context* ctx) {
    int id = duk_to_int(ctx, 0);
    gGps.watchIds.erase(std::remove(gGps.watchIds.begin(), gGps.watchIds.end(), id), gGps.watchIds.end());
    duk_push_global_stash(ctx);
    if (duk_get_prop_string(ctx, -1, "__gps_watches")) {
        duk_del_prop_index(ctx, -1, static_cast<duk_uarridx_t>(id));
    }
    duk_pop_2(ctx);
    duk_push_boolean(ctx, 1);
    return 1;
}

// ---------------- Bluetooth / BLE Subsystem ----------------
void wrapThenable(duk_context* ctx) {
    duk_eval_string(ctx,
        "(function(v){"
        "  function P(x){"
        "    return {"
        "      then:function(fn){"
        "        if(typeof fn!=='function') return P(x);"
        "        try{ var r=fn(x); return (r&&typeof r.then==='function')?r:P(r); }"
        "        catch(e){ return { then:function(){return this;}, catch:function(cf){ if(typeof cf==='function') cf(e); return P(undefined); } }; }"
        "      },"
        "      catch:function(){ return this; }"
        "    };"
        "  }"
        "  return P(v);"
        "})");
    duk_insert(ctx, -2);
    duk_call(ctx, 1);
}

duk_ret_t jsBleEnable(duk_context* ctx) { gBle.enabled = true; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleDisable(duk_context* ctx) { (void)ctx; gBle.enabled = false; gBle.scanning = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleIsEnabled(duk_context* ctx) { duk_push_boolean(ctx, gBle.enabled ? 1 : 0); return 1; }
duk_ret_t jsBleGetState(duk_context* ctx) { duk_push_string(ctx, gBle.enabled ? "poweredOn" : "poweredOff"); return 1; }
duk_ret_t jsBleGetName(duk_context* ctx) { duk_push_string(ctx, gBle.deviceName.c_str()); return 1; }
duk_ret_t jsBleSetName(duk_context* ctx) { gBle.deviceName = duk_safe_to_string(ctx, 0); return 0; }
duk_ret_t jsBleGetAddress(duk_context* ctx) { duk_push_string(ctx, gBle.mac.c_str()); return 1; }
duk_ret_t jsBleBoolTrue(duk_context* ctx) { (void)ctx; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleSetTxPower(duk_context* ctx) { gBle.txPower = duk_get_int_default(ctx, 0, 3); duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleGetTxPower(duk_context* ctx) { duk_push_int(ctx, gBle.txPower); return 1; }
duk_ret_t jsBleHasFeature(duk_context* ctx) {
    std::string f = duk_safe_to_string(ctx, 0);
    bool ok = (f == "ble" || f == "ble5");
    duk_push_boolean(ctx, ok ? 1 : 0);
    return 1;
}
duk_ret_t jsBleGetCapabilities(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "ble");
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "ble5");
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "classic");
    return 1;
}

void pushMockBleDevices(duk_context* ctx) {
    struct MockDev { const char* name; const char* addr; int rssi; const char* svc; };
    static const MockDev devs[] = {
        {"Kryon-Sensor", "A4:C1:38:10:20:30", -54, "180A"},
        {"HeartRate-Sim", "C2:11:44:55:66:77", -68, "180D"},
        {"iBeacon-Lab", "D8:99:AA:BB:CC:DD", -72, "FEAA"}
    };
    duk_push_array(ctx);
    for (duk_uarridx_t i = 0; i < 3; ++i) {
        duk_push_object(ctx);
        duk_push_string(ctx, devs[i].name); duk_put_prop_string(ctx, -2, "name");
        duk_push_string(ctx, devs[i].addr); duk_put_prop_string(ctx, -2, "address");
        duk_push_string(ctx, "public");     duk_put_prop_string(ctx, -2, "addressType");
        duk_push_int(ctx, devs[i].rssi);    duk_put_prop_string(ctx, -2, "rssi");

        duk_push_object(ctx);
        duk_push_int(ctx, 3); duk_put_prop_string(ctx, -2, "txPower");
        duk_push_array(ctx);
        duk_push_string(ctx, devs[i].svc); duk_put_prop_index(ctx, -2, 0);
        duk_put_prop_string(ctx, -2, "serviceUUIDs");
        duk_push_null(ctx); duk_put_prop_string(ctx, -2, "manufacturerData");
        duk_push_null(ctx); duk_put_prop_string(ctx, -2, "raw");
        duk_put_prop_string(ctx, -2, "advertisement");

        duk_put_prop_index(ctx, -2, i);
    }
}

duk_ret_t jsBleScanStart(duk_context* ctx) {
    gBle.enabled = true;
    gBle.scanning = true;
    gBle.lastScanTickMs = SDL_GetTicks();
    if (duk_get_top(ctx) > 0 && duk_is_function(ctx, 0)) {
        duk_push_global_stash(ctx);
        duk_dup(ctx, 0);
        duk_put_prop_string(ctx, -2, "__ble_scan_cb");
        duk_pop(ctx);
    }
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsBleScanStop(duk_context* ctx) { (void)ctx; gBle.scanning = false; return 0; }
duk_ret_t jsBleScanIsScanning(duk_context* ctx) { duk_push_boolean(ctx, gBle.scanning ? 1 : 0); return 1; }
duk_ret_t jsBleScanOn(duk_context* ctx) {
    if (duk_is_function(ctx, 1)) {
        duk_push_global_stash(ctx);
        duk_dup(ctx, 1);
        duk_put_prop_string(ctx, -2, "__ble_discover_cb");
        duk_pop(ctx);
    }
    return 0;
}
duk_ret_t jsBleScanOff(duk_context* ctx) {
    (void)ctx;
    duk_push_global_stash(ctx);
    duk_del_prop_string(ctx, -1, "__ble_discover_cb");
    duk_pop(ctx);
    return 0;
}
duk_ret_t jsBleGetDevices(duk_context* ctx) {
    if (!gBle.enabled) { duk_push_array(ctx); return 1; }
    pushMockBleDevices(ctx);
    return 1;
}

duk_ret_t jsBleParseBeacon(duk_context* ctx) {
    std::vector<uint8_t> bytes;
    int rssi = -60;
    if (duk_is_buffer_data(ctx, 0)) {
        bytes = getBytesArg(ctx, 0);
    } else if (duk_is_object(ctx, 0)) {
        duk_get_prop_string(ctx, 0, "rssi");
        if (duk_is_number(ctx, -1)) rssi = duk_to_int(ctx, -1);
        duk_pop(ctx);
        duk_get_prop_string(ctx, 0, "advertisement");
        if (duk_is_object(ctx, -1)) {
            duk_get_prop_string(ctx, -1, "manufacturerData");
            if (duk_is_buffer_data(ctx, -1)) bytes = getBytesArg(ctx, -1);
            duk_pop(ctx);
        }
        duk_pop(ctx);
    }
    if (bytes.size() >= 25 && bytes[0] == 0x4C && bytes[1] == 0x00 && bytes[2] == 0x02 && bytes[3] == 0x15) {
        int8_t txPower = static_cast<int8_t>(bytes[24]);
        double dist = std::pow(10.0, (static_cast<double>(txPower) - rssi) / 20.0);
        duk_push_object(ctx);
        duk_push_string(ctx, "ibeacon"); duk_put_prop_string(ctx, -2, "type");
        std::string uuid = toHex(&bytes[4], 4) + "-" + toHex(&bytes[8], 2) + "-" +
                           toHex(&bytes[10], 2) + "-" + toHex(&bytes[12], 2) + "-" + toHex(&bytes[14], 6);
        duk_push_string(ctx, uuid.c_str()); duk_put_prop_string(ctx, -2, "uuid");
        duk_push_int(ctx, (bytes[20] << 8) | bytes[21]); duk_put_prop_string(ctx, -2, "major");
        duk_push_int(ctx, (bytes[22] << 8) | bytes[23]); duk_put_prop_string(ctx, -2, "minor");
        duk_push_int(ctx, txPower); duk_put_prop_string(ctx, -2, "txPower");
        duk_push_number(ctx, dist); duk_put_prop_string(ctx, -2, "distance");
        return 1;
    }
    if (bytes.size() >= 6 && bytes[0] == 0xAA && bytes[1] == 0xFE && bytes[2] == 0x10) {
        static const char* schemes[] = {"http://www.", "https://www.", "http://", "https://"};
        std::string url = (bytes[4] < 4) ? schemes[bytes[4]] : "https://";
        for (size_t i = 5; i < bytes.size(); ++i) url.push_back(static_cast<char>(bytes[i]));
        duk_push_object(ctx);
        duk_push_string(ctx, "eddystone_url"); duk_put_prop_string(ctx, -2, "type");
        duk_push_int(ctx, static_cast<int8_t>(bytes[3])); duk_put_prop_string(ctx, -2, "txPower");
        duk_push_string(ctx, url.c_str()); duk_put_prop_string(ctx, -2, "url");
        return 1;
    }
    duk_push_null(ctx);
    return 1;
}

duk_ret_t jsBleCharRead(duk_context* ctx) {
    uint8_t val[2] = {0x00, 0x48};
    pushUint8Array(ctx, val, 2);
    return 1;
}
duk_ret_t jsBleCharReadPromise(duk_context* ctx) {
    jsBleCharRead(ctx);
    wrapThenable(ctx);
    return 1;
}
duk_ret_t jsBleBoolPromise(duk_context* ctx) {
    duk_push_boolean(ctx, 1);
    wrapThenable(ctx);
    return 1;
}
void pushBleCharObj(duk_context* ctx, const char* cuuid) {
    duk_push_object(ctx);
    duk_push_string(ctx, cuuid ? cuuid : "2a37"); duk_put_prop_string(ctx, -2, "uuid");
    duk_push_array(ctx);
    duk_push_string(ctx, "read"); duk_put_prop_index(ctx, -2, 0);
    duk_push_string(ctx, "write"); duk_put_prop_index(ctx, -2, 1);
    duk_push_string(ctx, "notify"); duk_put_prop_index(ctx, -2, 2);
    duk_put_prop_string(ctx, -2, "properties");
    duk_push_c_function(ctx, jsBleCharRead, 0);            duk_put_prop_string(ctx, -2, "readValue");
    duk_push_c_function(ctx, jsBleBoolTrue, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "writeValue");
    duk_push_c_function(ctx, jsBleCharReadPromise, 0);     duk_put_prop_string(ctx, -2, "read");
    duk_push_c_function(ctx, jsBleBoolPromise, DUK_VARARGS); duk_put_prop_string(ctx, -2, "write");
    duk_push_c_function(ctx, jsBleBoolPromise, DUK_VARARGS); duk_put_prop_string(ctx, -2, "startNotifications");
    duk_push_c_function(ctx, jsBleBoolPromise, 0);         duk_put_prop_string(ctx, -2, "stopNotifications");
    duk_push_c_function(ctx, jsIpcNoop, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "on");
    duk_push_c_function(ctx, jsIpcNoop, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "off");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t { duk_push_array(c); wrapThenable(c); return 1; }, 0);
    duk_put_prop_string(ctx, -2, "getDescriptors");
}
duk_ret_t jsBleGetChar(duk_context* ctx) {
    pushBleCharObj(ctx, duk_safe_to_string(ctx, 0));
    return 1;
}
void pushBleServiceObj(duk_context* ctx, const char* suuid) {
    duk_push_object(ctx);
    duk_push_string(ctx, suuid ? suuid : "180d"); duk_put_prop_string(ctx, -2, "uuid");
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "isPrimary");
    duk_push_c_function(ctx, jsBleGetChar, 1); duk_put_prop_string(ctx, -2, "getCharacteristic");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        const char* cid = "2a37";
        if (duk_is_array(c, 0) && duk_get_length(c, 0) > 0) {
            duk_get_prop_index(c, 0, 0); cid = duk_safe_to_string(c, -1); duk_pop(c);
        }
        duk_push_array(c);
        pushBleCharObj(c, cid);
        duk_put_prop_index(c, -2, 0);
        wrapThenable(c);
        return 1;
    }, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "getCharacteristics");
}
duk_ret_t jsBleGetService(duk_context* ctx) {
    pushBleServiceObj(ctx, duk_safe_to_string(ctx, 0));
    return 1;
}
duk_ret_t jsBleGattConnect(duk_context* ctx) {
    const char* addr = duk_safe_to_string(ctx, 0);
    auto pushServer = [&]() {
        duk_push_object(ctx);
        duk_push_string(ctx, addr ? addr : "00:00:00:00:00:00"); duk_put_prop_string(ctx, -2, "address");
        duk_push_int(ctx, 1); duk_put_prop_string(ctx, -2, "conn_handle");
        duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "connected");
        duk_push_c_function(ctx, jsBleBoolTrue, 0); duk_put_prop_string(ctx, -2, "isConnected");
        duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t { duk_push_int(c, -60); return 1; }, 0);
        duk_put_prop_string(ctx, -2, "readRSSI");
        duk_push_c_function(ctx, jsBleGetService, 1); duk_put_prop_string(ctx, -2, "getPrimaryService");
        duk_push_c_function(ctx, jsEmptyArray, 0); duk_put_prop_string(ctx, -2, "getPrimaryServices");
        duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
            const char* sid = "180d";
            if (duk_is_array(c, 0) && duk_get_length(c, 0) > 0) {
                duk_get_prop_index(c, 0, 0); sid = duk_safe_to_string(c, -1); duk_pop(c);
            }
            duk_push_array(c);
            pushBleServiceObj(c, sid);
            duk_put_prop_index(c, -2, 0);
            wrapThenable(c);
            return 1;
        }, DUK_VARARGS); duk_put_prop_string(ctx, -2, "getServices");
        duk_push_c_function(ctx, jsBleBoolTrue, 1); duk_put_prop_string(ctx, -2, "requestMTU");
        duk_push_c_function(ctx, jsBleBoolTrue, 1); duk_put_prop_string(ctx, -2, "requestMtu");
        duk_push_c_function(ctx, jsBleBoolTrue, 1); duk_put_prop_string(ctx, -2, "setPreferredPhy");
        duk_push_c_function(ctx, jsBleBoolTrue, 0); duk_put_prop_string(ctx, -2, "disconnect");
        duk_push_c_function(ctx, jsIpcNoop, DUK_VARARGS); duk_put_prop_string(ctx, -2, "on");
        duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "createL2capChannel");
    };
    if (duk_get_top(ctx) > 1 && duk_is_function(ctx, 1)) {
        duk_dup(ctx, 1);
        pushServer();
        duk_push_null(ctx);
        if (duk_pcall(ctx, 2) != 0) duk_pop(ctx);
        else duk_pop(ctx);
    }
    pushServer();
    wrapThenable(ctx);
    return 1;
}

duk_ret_t jsBleCreateService(duk_context* ctx) {
    const char* uuid = duk_safe_to_string(ctx, 0);
    duk_push_object(ctx);
    duk_push_string(ctx, uuid ? uuid : "180A"); duk_put_prop_string(ctx, -2, "uuid");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_object(c);
        if (duk_is_object(c, 0)) {
            duk_get_prop_string(c, 0, "uuid");
            duk_put_prop_string(c, -2, "uuid");
        }
        duk_push_c_function(c, jsBleBoolTrue, DUK_VARARGS);
        duk_put_prop_string(c, -2, "setValue");
        return 1;
    }, 1);
    duk_put_prop_string(ctx, -2, "addCharacteristic");
    return 1;
}

duk_ret_t jsBleHidBegin(duk_context* ctx) { gBle.hidBegun = true; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleHidEnd(duk_context* ctx) { (void)ctx; gBle.hidBegun = false; return 0; }
duk_ret_t jsBleHidIsConn(duk_context* ctx) { duk_push_boolean(ctx, gBle.hidBegun ? 1 : 0); return 1; }
duk_ret_t jsBleHidWrite(duk_context* ctx) {
    const char* s = duk_safe_to_string(ctx, 0);
    if (gSim && s) gSim->log(std::string("[BLE HID] ") + s);
    duk_push_boolean(ctx, gBle.hidBegun ? 1 : 0);
    return 1;
}
duk_ret_t jsBleHidSpecial(duk_context* ctx) {
    const char* s = duk_safe_to_string(ctx, 0);
    if (gSim && s) gSim->log(std::string("[BLE HID Special] ") + s);
    duk_push_boolean(ctx, gBle.hidBegun ? 1 : 0);
    return 1;
}

duk_ret_t jsBleSrvStart(duk_context* ctx) { gBle.serverRunning = true; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleSrvStop(duk_context* ctx) { (void)ctx; gBle.serverRunning = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleAdvStart(duk_context* ctx) { (void)ctx; gBle.advertising = true; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleAdvStop(duk_context* ctx) { (void)ctx; gBle.advertising = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsBleAdvSetName(duk_context* ctx) { gBle.advName = duk_safe_to_string(ctx, 0); return 0; }
duk_ret_t jsBleAdvIsAdv(duk_context* ctx) { duk_push_boolean(ctx, gBle.advertising ? 1 : 0); return 1; }


// ---------------- Network / WebSocket / HttpServer ----------------
duk_ret_t jsNetIsConn(duk_context* ctx) {
#ifdef __EMSCRIPTEN__
    bool online = EM_ASM_INT({
        return (typeof navigator !== "undefined" && navigator.onLine === false) ? 0 : 1;
    }) != 0;
    duk_push_boolean(ctx, (gWifi.connected && online) ? 1 : 0);
#else
    duk_push_boolean(ctx, gWifi.connected ? 1 : 0);
#endif
    return 1;
}

duk_ret_t jsNetHasInet(duk_context* ctx) {
#ifdef __EMSCRIPTEN__
    bool online = EM_ASM_INT({
        return (typeof navigator !== "undefined" && navigator.onLine === false) ? 0 : 1;
    }) != 0;
    duk_push_boolean(ctx, (gWifi.connected && gWifi.hasInternet && online) ? 1 : 0);
#else
    duk_push_boolean(ctx, gWifi.hasInternet ? 1 : 0);
#endif
    return 1;
}

duk_ret_t jsNetGetIP(duk_context* ctx) { duk_push_string(ctx, gWifi.connected ? gWifi.ip.c_str() : "0.0.0.0"); return 1; }
duk_ret_t jsNetGetSSID(duk_context* ctx) { duk_push_string(ctx, gWifi.connected ? gWifi.ssid.c_str() : ""); return 1; }
duk_ret_t jsNetGetRSSI(duk_context* ctx) { duk_push_int(ctx, gWifi.connected ? gWifi.rssi : -100); return 1; }

duk_ret_t jsNetConnect(duk_context* ctx) {
    gWifi.ssid = duk_get_string_default(ctx, 0, "KryonWeb-Net");
    gWifi.ip = "192.168.1.42";
    gWifi.connected = true;
#ifdef __EMSCRIPTEN__
    gWifi.hasInternet = true;
#else
    gWifi.hasInternet = false;
#endif
    if (gSim) gSim->log("[Network] Connected to " + gWifi.ssid);
    duk_push_boolean(ctx, 1);
    return 1;
}

duk_ret_t jsNetDisconnect(duk_context* ctx) {
    (void)ctx;
    gWifi.connected = false;
    gWifi.hasInternet = false;
    gWifi.ip = "0.0.0.0";
    return 0;
}

duk_ret_t jsNetScan(duk_context* ctx) {
    duk_push_array(ctx);
    duk_push_object(ctx);
    duk_push_string(ctx, "KryonWeb-Net"); duk_put_prop_string(ctx, -2, "ssid");
    duk_push_int(ctx, -45); duk_put_prop_string(ctx, -2, "rssi");
    duk_push_boolean(ctx, 1); duk_put_prop_string(ctx, -2, "encrypted");
    duk_put_prop_index(ctx, -2, 0);
    return 1;
}

duk_ret_t jsNetSetProxy(duk_context* ctx) {
    const char* p = duk_safe_to_string(ctx, 0);
#ifdef __EMSCRIPTEN__
    EM_ASM({
        window.__kryonProxyUrl = UTF8ToString($0);
        try { localStorage.setItem("kryon_proxy_url", window.__kryonProxyUrl); } catch (e) {}
    }, p ? p : "");
#else
    (void)p;
#endif
    return 0;
}

duk_ret_t jsNetGetProxy(duk_context* ctx) {
#ifdef __EMSCRIPTEN__
    char* ptr = reinterpret_cast<char*>(EM_ASM_PTR({
        var s = window.__kryonProxyUrl ? String(window.__kryonProxyUrl) : "";
        var len = lengthBytesUTF8(s) + 1;
        var p = _malloc(len);
        stringToUTF8(s, p, len);
        return p;
    }));
    duk_push_string(ctx, ptr ? ptr : "");
    if (ptr) std::free(ptr);
#else
    duk_push_string(ctx, "");
#endif
    return 1;
}

static duk_ret_t runHttpRequest(duk_context* ctx, const char* fixedMethod, int urlIdx, int bodyIdx, int optIdx) {
#ifndef __EMSCRIPTEN__
    (void)fixedMethod; (void)urlIdx; (void)bodyIdx; (void)optIdx;
    if (gSim) gSim->log("[Network] Desktop HTTP is offline");
    duk_push_object(ctx);
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "ok");
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "status");
    duk_push_string(ctx, ""); duk_put_prop_string(ctx, -2, "body");
    duk_push_string(ctx, "Offline in desktop build"); duk_put_prop_string(ctx, -2, "error");
    return 1;
#else
    std::string method = fixedMethod ? fixedMethod : "GET";
    std::string url, bodyStr, headersJson = "{}";
    bool hasBody = false, useProxy = false;
    int timeoutMs = 15000;

    if (!fixedMethod && duk_is_object(ctx, 0)) {
        if (duk_get_prop_string(ctx, 0, "url") && duk_is_string(ctx, -1)) url = duk_to_string(ctx, -1);
        duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "method") && duk_is_string(ctx, -1)) method = duk_to_string(ctx, -1);
        duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "timeout") && duk_is_number(ctx, -1)) timeoutMs = std::clamp(duk_to_int(ctx, -1), 500, 60000);
        duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "useProxy") && duk_is_boolean(ctx, -1)) useProxy = duk_to_boolean(ctx, -1) != 0;
        duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "body") && !duk_is_undefined(ctx, -1) && !duk_is_null(ctx, -1)) {
            hasBody = true;
            if (duk_is_string(ctx, -1)) { bodyStr = duk_to_string(ctx, -1); }
            else { duk_dup(ctx, -1); const char* j = duk_json_encode(ctx, -1); bodyStr = j ? j : ""; duk_pop(ctx); }
        }
        duk_pop(ctx);
        if (duk_get_prop_string(ctx, 0, "headers") && duk_is_object(ctx, -1)) {
            duk_dup(ctx, -1);
            const char* h = duk_json_encode(ctx, -1);
            if (h) headersJson = h;
            duk_pop(ctx);
        }
        duk_pop(ctx);
    } else {
        if (!fixedMethod && duk_get_top(ctx) >= 2 && duk_is_string(ctx, 0) && duk_is_string(ctx, 1)) {
            method = duk_safe_to_string(ctx, 0);
            url = duk_safe_to_string(ctx, 1);
            bodyIdx = 2;
            optIdx = 3;
        } else {
            url = duk_get_string_default(ctx, urlIdx, "");
        }
        if (bodyIdx >= 0 && duk_get_top(ctx) > bodyIdx && !duk_is_undefined(ctx, bodyIdx) && !duk_is_null(ctx, bodyIdx)) {
            hasBody = true;
            if (duk_is_string(ctx, bodyIdx)) { bodyStr = duk_to_string(ctx, bodyIdx); }
            else { duk_dup(ctx, bodyIdx); const char* j = duk_json_encode(ctx, -1); bodyStr = j ? j : ""; duk_pop(ctx); }
        }
        if (optIdx >= 0 && duk_get_top(ctx) > optIdx && duk_is_object(ctx, optIdx)) {
            if (duk_get_prop_string(ctx, optIdx, "headers") && duk_is_object(ctx, -1)) {
                duk_dup(ctx, -1);
                const char* h = duk_json_encode(ctx, -1);
                if (h) headersJson = h;
                duk_pop_2(ctx);
            } else {
                duk_pop(ctx);
                duk_dup(ctx, optIdx);
                const char* h = duk_json_encode(ctx, -1);
                if (h) headersJson = h;
                duk_pop(ctx);
            }
            if (duk_get_prop_string(ctx, optIdx, "timeout") && duk_is_number(ctx, -1)) timeoutMs = std::clamp(duk_to_int(ctx, -1), 500, 60000);
            duk_pop(ctx);
            if (duk_get_prop_string(ctx, optIdx, "useProxy") && duk_is_boolean(ctx, -1)) useProxy = duk_to_boolean(ctx, -1) != 0;
            duk_pop(ctx);
        }
    }

    std::transform(method.begin(), method.end(), method.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (url.empty()) {
        duk_push_object(ctx);
        duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "ok");
        duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "status");
        duk_push_string(ctx, ""); duk_put_prop_string(ctx, -2, "body");
        duk_push_string(ctx, "Empty URL"); duk_put_prop_string(ctx, -2, "error");
        return 1;
    }

    int reqId = EM_ASM_INT({
        return (function(url, method, bodyStr, hasBody, headersRaw, timeoutMs, forceProxy) {
            window.__kryonHttpNextId = (window.__kryonHttpNextId || 0) + 1;
            window.__kryonHttpJobs = window.__kryonHttpJobs || {};
            var id = window.__kryonHttpNextId;
            var job = { done: false, ok: false, status: 0, body: "", headersJson: "{}", error: "" };
            window.__kryonHttpJobs[id] = job;

            var rawHdr = {};
            try { rawHdr = JSON.parse(headersRaw) || {}; } catch (e) {}
            var cleanHdr = {};
            var blocked = { "user-agent":1, "host":1, "content-length":1, "connection":1, "origin":1, "referer":1 };
            Object.keys(rawHdr).forEach(function(k) {
                if (!blocked[k.toLowerCase()] && rawHdr[k] !== undefined && rawHdr[k] !== null) cleanHdr[k] = String(rawHdr[k]);
            });

            var proxyBase = window.__kryonProxyUrl ? String(window.__kryonProxyUrl).trim() : "";
            var makeProxyUrl = function(p, u) {
                if (!p) return "";
                if (p.indexOf("{url}") !== -1) return p.split("{url}").join(encodeURIComponent(u));
                if (/[=?/]$/.test(p)) return p + encodeURIComponent(u);
                return p + "?url=" + encodeURIComponent(u);
            };
            var doFetch = async function(targetUrl) {
                var init = { method: method };
                if (Object.keys(cleanHdr).length > 0) init.headers = cleanHdr;
                if (hasBody && method !== "GET" && method !== "HEAD") init.body = bodyStr;
                var ctrl = (typeof AbortController !== "undefined") ? new AbortController() : null;
                var timer = ctrl ? setTimeout(function() { ctrl.abort(); }, timeoutMs) : null;
                if (ctrl) init.signal = ctrl.signal;
                try {
                    var resp = await fetch(targetUrl, init);
                    var txt = await resp.text();
                    var h = {};
                    try { resp.headers.forEach(function(v, k) { h[k] = v; }); } catch (e) {}
                    job.ok = resp.ok; job.status = resp.status; job.body = txt;
                    job.headersJson = JSON.stringify(h);
                    job.error = resp.ok ? "" : ("HTTP " + resp.status);
                    job.done = true;
                } finally {
                    if (timer) clearTimeout(timer);
                }
            };
            (async function() {
                try {
                    if (forceProxy && proxyBase) { await doFetch(makeProxyUrl(proxyBase, url)); }
                    else {
                        try { await doFetch(url); }
                        catch (directErr) {
                            if (proxyBase) await doFetch(makeProxyUrl(proxyBase, url));
                            else throw directErr;
                        }
                    }
                } catch (err) {
                    job.ok = false; job.status = 0; job.body = "";
                    job.error = (err && err.message) ? String(err.message) : "Network or CORS error";
                    job.done = true;
                }
            })();
            return id;
        })(UTF8ToString($0), UTF8ToString($1), UTF8ToString($2), ($3 !== 0), UTF8ToString($4), $5, ($6 !== 0));
    }, url.c_str(), method.c_str(), bodyStr.c_str(), hasBody ? 1 : 0, headersJson.c_str(), timeoutMs, useProxy ? 1 : 0);

    while (gSim && !gSim->quitRequested && !gSim->reloadRequested && !gSim->exitRequested) {
        int isDone = EM_ASM_INT({ var j = window.__kryonHttpJobs && window.__kryonHttpJobs[$0]; return (j && j.done) ? 1 : 0; }, reqId);
        if (isDone) break;
        gSim->pumpEvents();
        tickKryonSubsystems(ctx);
        gSim->render();
        emscripten_sleep(16);
    }

    if (gSim && (gSim->quitRequested || gSim->reloadRequested || gSim->exitRequested)) {
        EM_ASM({ if (window.__kryonHttpJobs) delete window.__kryonHttpJobs[$0]; }, reqId);
        checkAbort(ctx);
    }

    int ok = EM_ASM_INT({ var j = window.__kryonHttpJobs[$0]; return (j && j.ok) ? 1 : 0; }, reqId);
    int status = EM_ASM_INT({ var j = window.__kryonHttpJobs[$0]; return j ? (j.status | 0) : 0; }, reqId);
    auto takeJobStr = [&](const char* prop) -> std::string {
        char* p = reinterpret_cast<char*>(EM_ASM_PTR({
            var j = window.__kryonHttpJobs[$0];
            var k = UTF8ToString($1);
            var s = (j && j[k] !== undefined && j[k] !== null) ? String(j[k]) : "";
            var len = lengthBytesUTF8(s) + 1;
            var ptr = _malloc(len);
            stringToUTF8(s, ptr, len);
            return ptr;
        }, reqId, prop));
        std::string res = p ? p : "";
        if (p) std::free(p);
        return res;
    };
    std::string respBody = takeJobStr("body");
    std::string respHdrJson = takeJobStr("headersJson");
    std::string respErr = takeJobStr("error");
    EM_ASM({ if (window.__kryonHttpJobs) delete window.__kryonHttpJobs[$0]; }, reqId);

    if (!ok && status == 0 && gSim) {
        gSim->log("[Network] " + method + " failed (" + respErr + "). Set Cloudflare Proxy if blocked by CORS.");
    }

    duk_push_object(ctx);
    duk_push_boolean(ctx, ok); duk_put_prop_string(ctx, -2, "ok");
    duk_push_int(ctx, status); duk_put_prop_string(ctx, -2, "status");
    duk_push_lstring(ctx, respBody.data(), respBody.size()); duk_put_prop_string(ctx, -2, "body");
    duk_push_string(ctx, respErr.c_str()); duk_put_prop_string(ctx, -2, "error");
    duk_push_string(ctx, respHdrJson.c_str());
    if (duk_peval_string(ctx, "(function(s){ try { return JSON.parse(s); } catch(e) { return {}; } })") == 0) {
        duk_insert(ctx, -2);
        if (duk_pcall(ctx, 1) != 0) { duk_pop(ctx); duk_push_object(ctx); }
    } else { duk_pop_2(ctx); duk_push_object(ctx); }
    duk_put_prop_string(ctx, -2, "headers");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c);
        duk_get_prop_string(c, -1, "body");
        if (duk_peval_string(c, "(function(s){ try { return JSON.parse(s); } catch(e) { return null; } })") == 0) {
            duk_insert(c, -2);
            if (duk_pcall(c, 1) != 0) { duk_pop(c); duk_push_null(c); }
        } else { duk_pop_2(c); duk_push_null(c); }
        return 1;
    }, 0);
    duk_put_prop_string(ctx, -2, "json");
    return 1;
#endif
}

duk_ret_t jsNetGet(duk_context* ctx)     { return runHttpRequest(ctx, "GET", 0, -1, 1); }
duk_ret_t jsNetPost(duk_context* ctx)    { return runHttpRequest(ctx, "POST", 0, 1, 2); }
duk_ret_t jsNetPut(duk_context* ctx)     { return runHttpRequest(ctx, "PUT", 0, 1, 2); }
duk_ret_t jsNetDelete(duk_context* ctx)  { return runHttpRequest(ctx, "DELETE", 0, -1, 1); }
duk_ret_t jsNetRequest(duk_context* ctx) { return runHttpRequest(ctx, nullptr, 0, 2, 3); }

static void pollKryonWebSockets(duk_context* ctx) {
#ifdef __EMSCRIPTEN__
    duk_push_global_stash(ctx);
    if (duk_get_prop_string(ctx, -1, "__ws_list") && duk_is_array(ctx, -1)) {
        duk_size_t len = duk_get_length(ctx, -1);
        for (duk_size_t i = 0; i < len; ++i) {
            if (duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(i)) && duk_is_object(ctx, -1)) {
                duk_get_prop_string(ctx, -1, "_wsId");
                int id = duk_get_int_default(ctx, -1, 0);
                duk_pop(ctx);
                while (id > 0) {
                    int evType = EM_ASM_INT({
                        var s = window.__kryonSockets && window.__kryonSockets[$0];
                        if (!s || !s.queue || !s.queue.length) { window.__kryonTmpWsEv = null; return 0; }
                        var ev = s.queue.shift();
                        window.__kryonTmpWsEv = ev;
                        if (ev.type === "open") return 1;
                        if (ev.type === "message") return 2;
                        if (ev.type === "error") return 3;
                        if (ev.type === "close") return 4;
                        return 0;
                    }, id);
                    if (evType == 0) break;

                    int rs = EM_ASM_INT({
                        var s = window.__kryonSockets && window.__kryonSockets[$0];
                        return s ? (s.ws ? s.ws.readyState : s.readyState) : 3;
                    }, id);
                    duk_push_int(ctx, rs);
                    duk_put_prop_string(ctx, -2, "readyState");

                    if (evType == 1) {
                        if (duk_get_prop_string(ctx, -1, "onopen") && duk_is_function(ctx, -1)) {
                            duk_dup(ctx, -2); duk_push_object(ctx);
                            if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
                        } else { duk_pop(ctx); }
                    } else if (evType == 2) {
                        int isBin = EM_ASM_INT({ var ev = window.__kryonTmpWsEv; return (ev && ev.isBin) ? 1 : 0; });
                        if (duk_get_prop_string(ctx, -1, "onmessage") && duk_is_function(ctx, -1)) {
                            duk_dup(ctx, -2);
                            duk_push_object(ctx);
                            if (isBin) {
                                int blen = EM_ASM_INT({
                                    var ev = window.__kryonTmpWsEv;
                                    window.__kryonTmpBytes = (ev && ev.bytes) ? ev.bytes : new Uint8Array(0);
                                    return window.__kryonTmpBytes.length;
                                });
                                std::vector<uint8_t> tmp(static_cast<size_t>(std::max(0, blen)));
                                if (blen > 0) EM_ASM({ HEAPU8.set(window.__kryonTmpBytes, $0); window.__kryonTmpBytes = null; }, tmp.data());
                                else EM_ASM({ window.__kryonTmpBytes = null; });
                                pushUint8Array(ctx, tmp.data(), tmp.size());
                            } else {
                                char* txt = reinterpret_cast<char*>(EM_ASM_PTR({
                                    var ev = window.__kryonTmpWsEv;
                                    var s = (ev && ev.text !== undefined) ? String(ev.text) : "";
                                    var len = lengthBytesUTF8(s) + 1;
                                    var p = _malloc(len);
                                    stringToUTF8(s, p, len);
                                    return p;
                                }));
                                duk_push_string(ctx, txt ? txt : "");
                                if (txt) std::free(txt);
                            }
                            duk_put_prop_string(ctx, -2, "data");
                            if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
                        } else { duk_pop(ctx); }
                    } else if (evType == 3) {
                        char* msg = reinterpret_cast<char*>(EM_ASM_PTR({
                            var ev = window.__kryonTmpWsEv;
                            var s = (ev && ev.message) ? String(ev.message) : "WebSocket error";
                            var len = lengthBytesUTF8(s) + 1;
                            var p = _malloc(len);
                            stringToUTF8(s, p, len);
                            return p;
                        }));
                        if (duk_get_prop_string(ctx, -1, "onerror") && duk_is_function(ctx, -1)) {
                            duk_dup(ctx, -2); duk_push_object(ctx);
                            duk_push_string(ctx, msg ? msg : "WebSocket error");
                            duk_put_prop_string(ctx, -2, "message");
                            if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
                        } else { duk_pop(ctx); }
                        if (msg) std::free(msg);
                    } else if (evType == 4) {
                        int code = EM_ASM_INT({ var ev = window.__kryonTmpWsEv; return ev ? (ev.code || 1000) : 1000; });
                        int clean = EM_ASM_INT({ var ev = window.__kryonTmpWsEv; return (ev && ev.clean) ? 1 : 0; });
                        char* reason = reinterpret_cast<char*>(EM_ASM_PTR({
                            var ev = window.__kryonTmpWsEv;
                            var s = (ev && ev.reason) ? String(ev.reason) : "";
                            var len = lengthBytesUTF8(s) + 1;
                            var p = _malloc(len);
                            stringToUTF8(s, p, len);
                            return p;
                        }));
                        if (duk_get_prop_string(ctx, -1, "onclose") && duk_is_function(ctx, -1)) {
                            duk_dup(ctx, -2); duk_push_object(ctx);
                            duk_push_int(ctx, code); duk_put_prop_string(ctx, -2, "code");
                            duk_push_string(ctx, reason ? reason : ""); duk_put_prop_string(ctx, -2, "reason");
                            duk_push_boolean(ctx, clean); duk_put_prop_string(ctx, -2, "wasClean");
                            if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
                        } else { duk_pop(ctx); }
                        if (reason) std::free(reason);
                        EM_ASM({ if (window.__kryonSockets) delete window.__kryonSockets[$0]; }, id);
                    }
                    EM_ASM({ window.__kryonTmpWsEv = null; });
                }
            }
            duk_pop(ctx);
        }
    }
    duk_pop_2(ctx);
#else
    (void)ctx;
#endif
}

duk_ret_t jsNetDownloadFile(duk_context* ctx) {
#ifndef __EMSCRIPTEN__
    (void)ctx; duk_push_boolean(ctx, 0); return 1;
#else
    std::string url = duk_get_string_default(ctx, 0, "");
    std::string dest = duk_get_string_default(ctx, 1, "");
    fs::path host; std::string drive;
    if (url.empty() || !resolveVfsPath(dest, host, drive, true)) { duk_push_boolean(ctx, 0); return 1; }

    int id = EM_ASM_INT({
        return (function(url) {
            window.__kryonHttpNextId = (window.__kryonHttpNextId || 0) + 1;
            window.__kryonHttpJobs = window.__kryonHttpJobs || {};
            var id = window.__kryonHttpNextId;
            var job = { done: false, ok: false, bytes: null, error: "" };
            window.__kryonHttpJobs[id] = job;
            var proxy = window.__kryonProxyUrl ? String(window.__kryonProxyUrl).trim() : "";
            var pu = function(u) {
                if (proxy.indexOf("{url}") !== -1) return proxy.split("{url}").join(encodeURIComponent(u));
                if (/[=?/]$/.test(proxy)) return proxy + encodeURIComponent(u);
                return proxy + "?url=" + encodeURIComponent(u);
            };
            var fb = async function(t) {
                var r = await fetch(t);
                if (!r.ok) throw new Error("HTTP " + r.status);
                job.bytes = new Uint8Array(await r.arrayBuffer());
                job.ok = true;
                job.done = true;
            };
            (async function() {
                try {
                    try { await fb(url); }
                    catch (e) { if (proxy) await fb(pu(url)); else throw e; }
                } catch (e) {
                    job.ok = false;
                    job.error = (e && e.message) ? String(e.message) : "Download error";
                    job.done = true;
                }
            })();
            return id;
        })(UTF8ToString($0));
    }, url.c_str());

    while (gSim && !gSim->quitRequested && !gSim->reloadRequested && !gSim->exitRequested) {
        int done = EM_ASM_INT({ var j = window.__kryonHttpJobs && window.__kryonHttpJobs[$0]; return (j && j.done) ? 1 : 0; }, id);
        if (done) break;
        gSim->pumpEvents();
        tickKryonSubsystems(ctx);
        gSim->render();
        emscripten_sleep(16);
    }

    if (gSim && (gSim->quitRequested || gSim->reloadRequested || gSim->exitRequested)) {
        EM_ASM({ if (window.__kryonHttpJobs) delete window.__kryonHttpJobs[$0]; }, id);
        checkAbort(ctx);
    }

    int ok = EM_ASM_INT({ var j = window.__kryonHttpJobs[$0]; return (j && j.ok) ? 1 : 0; }, id);
    bool saved = false;
    if (ok) {
        int blen = EM_ASM_INT({
            var j = window.__kryonHttpJobs[$0];
            window.__kryonTmpBytes = (j && j.bytes) ? j.bytes : new Uint8Array(0);
            return window.__kryonTmpBytes.length;
        }, id);
        std::vector<uint8_t> data(static_cast<size_t>(std::max(0, blen)));
        if (blen > 0) EM_ASM({ HEAPU8.set(window.__kryonTmpBytes, $0); window.__kryonTmpBytes = null; }, data.data());
        else EM_ASM({ window.__kryonTmpBytes = null; });
        std::error_code ec;
        fs::create_directories(host.parent_path(), ec);
        std::ofstream f(host, std::ios::binary | std::ios::trunc);
        if (f) {
            if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            saved = f.good();
        }
    }
    EM_ASM({ if (window.__kryonHttpJobs) delete window.__kryonHttpJobs[$0]; }, id);
    duk_push_boolean(ctx, saved ? 1 : 0);
    return 1;
#endif
}

duk_ret_t jsWsCtor(duk_context* ctx) {
    if (!duk_is_constructor_call(ctx)) return DUK_RET_TYPE_ERROR;
    const char* url = duk_safe_to_string(ctx, 0);
    std::string proto = (duk_get_top(ctx) > 1 && duk_is_string(ctx, 1)) ? duk_to_string(ctx, 1) : "";
#ifdef __EMSCRIPTEN__
    int wsId = EM_ASM_INT({
        return (function(u, p) {
            window.__kryonWsNextId = (window.__kryonWsNextId || 0) + 1;
            window.__kryonSockets = window.__kryonSockets || {};
            var id = window.__kryonWsNextId;
            var entry = { ws: null, queue: [], readyState: 0 };
            window.__kryonSockets[id] = entry;
            try {
                var ws = p ? new WebSocket(u, p) : new WebSocket(u);
                ws.binaryType = "arraybuffer";
                entry.ws = ws;
                ws.onopen = function() { entry.readyState = ws.readyState; entry.queue.push({ type: "open" }); };
                ws.onmessage = function(ev) {
                    entry.readyState = ws.readyState;
                    if (typeof ev.data === "string") entry.queue.push({ type: "message", isBin: 0, text: ev.data });
                    else if (ev.data instanceof ArrayBuffer) entry.queue.push({ type: "message", isBin: 1, bytes: new Uint8Array(ev.data) });
                };
                ws.onerror = function() { entry.readyState = ws.readyState; entry.queue.push({ type: "error", message: "WebSocket error" }); };
                ws.onclose = function(ev) { entry.readyState = ws.readyState; entry.queue.push({ type: "close", code: ev.code || 1000, reason: ev.reason || "", clean: ev.wasClean ? 1 : 0 }); };
            } catch (e) {
                entry.readyState = 3;
                entry.queue.push({ type: "error", message: String(e && e.message ? e.message : e) });
                entry.queue.push({ type: "close", code: 1006, reason: "Connect failed", clean: 0 });
            }
            return id;
        })(UTF8ToString($0), UTF8ToString($1));
    }, url ? url : "", proto.c_str());
#else
    int wsId = 0;
#endif
    duk_push_this(ctx);
    duk_push_string(ctx, url ? url : ""); duk_put_prop_string(ctx, -2, "url");
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "readyState");
    duk_push_string(ctx, proto.c_str()); duk_put_prop_string(ctx, -2, "protocol");
    duk_push_int(ctx, wsId); duk_put_prop_string(ctx, -2, "_wsId");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
#ifdef __EMSCRIPTEN__
        duk_push_this(c); duk_get_prop_string(c, -1, "_wsId"); int id = duk_get_int_default(c, -1, 0); duk_pop_2(c);
        int sent = 0;
        if (duk_is_buffer_data(c, 0)) {
            duk_size_t len = 0;
            const uint8_t* ptr = static_cast<const uint8_t*>(duk_get_buffer_data(c, 0, &len));
            sent = EM_ASM_INT({
                var s = window.__kryonSockets && window.__kryonSockets[$0];
                if (!s || !s.ws || s.ws.readyState !== 1) return 0;
                s.ws.send(new Uint8Array(HEAPU8.subarray($1, $1 + $2)));
                return 1;
            }, id, reinterpret_cast<uintptr_t>(ptr), static_cast<int>(len));
        } else {
            const char* msg = duk_safe_to_string(c, 0);
            sent = EM_ASM_INT({
                var s = window.__kryonSockets && window.__kryonSockets[$0];
                if (!s || !s.ws || s.ws.readyState !== 1) return 0;
                s.ws.send(UTF8ToString($1));
                return 1;
            }, id, msg ? msg : "");
        }
        duk_push_boolean(c, sent);
        return 1;
#else
        (void)c; duk_push_boolean(c, 0); return 1;
#endif
    }, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "send");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c); duk_get_prop_string(c, -1, "_wsId"); int id = duk_get_int_default(c, -1, 0); duk_pop(c);
        duk_push_int(c, 2); duk_put_prop_string(c, -2, "readyState"); duk_pop(c);
#ifdef __EMSCRIPTEN__
        int code = duk_get_top(c) > 0 ? duk_to_int(c, 0) : 1000;
        const char* reason = duk_get_top(c) > 1 ? duk_safe_to_string(c, 1) : "";
        EM_ASM({
            var s = window.__kryonSockets && window.__kryonSockets[$0];
            if (s && s.ws) { try { s.ws.close($1, UTF8ToString($2)); } catch (e) { try { s.ws.close(); } catch (e2) {} } }
        }, id, code, reason ? reason : "");
#else
        (void)id;
#endif
        return 0;
    }, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "close");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t { pollKryonWebSockets(c); return 0; }, 0);
    duk_put_prop_string(ctx, -2, "poll");
    duk_push_global_stash(ctx);
    if (!duk_get_prop_string(ctx, -1, "__ws_list")) {
        duk_pop(ctx); duk_push_array(ctx); duk_dup(ctx, -1); duk_put_prop_string(ctx, -3, "__ws_list");
    }
    duk_uarridx_t idx = static_cast<duk_uarridx_t>(duk_get_length(ctx, -1));
    duk_dup(ctx, -3); duk_put_prop_index(ctx, -2, idx); duk_pop_2(ctx);
    return 0;
}

bool matchHttpPattern(const std::string& pattern, const std::string& path,
                      std::vector<std::pair<std::string, std::string>>& outParams) {
    outParams.clear();
    if (pattern == "*" || pattern == path) return true;
    auto split = [](const std::string& s) {
        std::vector<std::string> res;
        std::stringstream ss(s);
        std::string seg;
        while (std::getline(ss, seg, '/')) if (!seg.empty()) res.push_back(seg);
        return res;
    };
    auto pSegs = split(pattern), uSegs = split(path);
    for (size_t i = 0; i < pSegs.size(); ++i) {
        if (pSegs[i] == "*") return true;
        if (i >= uSegs.size()) return false;
        if (!pSegs[i].empty() && pSegs[i][0] == ':') {
            outParams.push_back({pSegs[i].substr(1), uSegs[i]});
        } else if (pSegs[i] != uSegs[i]) {
            return false;
        }
    }
    return pSegs.size() == uSegs.size();
}

duk_ret_t jsHttpListen(duk_context* ctx) {
    gHttp.port = duk_get_int_default(ctx, 0, 80);
    gHttp.running = true;
    if (gSim) gSim->log("[HttpServer] Listening on port " + std::to_string(gHttp.port) + " (simulated)");
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsHttpStop(duk_context* ctx) { (void)ctx; gHttp.running = false; duk_push_boolean(ctx, 1); return 1; }
duk_ret_t jsHttpIsRunning(duk_context* ctx) { duk_push_boolean(ctx, gHttp.running ? 1 : 0); return 1; }
duk_ret_t jsHttpGetPort(duk_context* ctx) { duk_push_int(ctx, gHttp.port); return 1; }
duk_ret_t jsHttpGetUrl(duk_context* ctx) {
    std::string u = "http://" + (gWifi.connected ? gWifi.ip : std::string("127.0.0.1")) + ":" + std::to_string(gHttp.port);
    duk_push_string(ctx, u.c_str());
    return 1;
}
duk_ret_t jsHttpGetStats(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_boolean(ctx, gHttp.running ? 1 : 0); duk_put_prop_string(ctx, -2, "running");
    duk_push_int(ctx, gHttp.port); duk_put_prop_string(ctx, -2, "port");
    duk_push_uint(ctx, gHttp.reqCount); duk_put_prop_string(ctx, -2, "requestsHandled");
    duk_push_uint(ctx, gHttp.reqCount); duk_put_prop_string(ctx, -2, "requests");
    duk_push_number(ctx, static_cast<double>(SDL_GetTicks())); duk_put_prop_string(ctx, -2, "uptimeMs");
    duk_push_int(ctx, static_cast<int>(gHttp.routes.size())); duk_put_prop_string(ctx, -2, "routes");
    return 1;
}
duk_ret_t jsHttpReset(duk_context* ctx) {
    gHttp = SimHttpState{};
    duk_push_global_stash(ctx);
    duk_del_prop_string(ctx, -1, "__http_routes");
    duk_del_prop_string(ctx, -1, "__http_notfound");
    duk_pop(ctx);
    return 0;
}
duk_ret_t jsHttpAddRoute(duk_context* ctx, const char* fixedMethod, bool isMw) {
    std::string method = fixedMethod ? fixedMethod : duk_get_string_default(ctx, 0, "GET");
    std::string pattern = fixedMethod ? duk_get_string_default(ctx, 0, "/") : duk_get_string_default(ctx, 1, "/");
    int cbIdx = fixedMethod ? 1 : 2;
    if (isMw && duk_is_function(ctx, 0)) { pattern = "*"; cbIdx = 0; }
    if (!duk_is_function(ctx, cbIdx)) return 0;

    int id = gHttp.nextRouteId++;
    gHttp.routes.push_back({id, method, pattern, isMw});
    duk_push_global_stash(ctx);
    if (!duk_get_prop_string(ctx, -1, "__http_routes")) {
        duk_pop(ctx);
        duk_push_object(ctx);
        duk_dup(ctx, -1);
        duk_put_prop_string(ctx, -3, "__http_routes");
    }
    duk_dup(ctx, cbIdx);
    duk_put_prop_index(ctx, -2, static_cast<duk_uarridx_t>(id));
    duk_pop_2(ctx);
    duk_push_this(ctx);
    return 1;
}
duk_ret_t jsHttpOn(duk_context* ctx) { return jsHttpAddRoute(ctx, nullptr, false); }
duk_ret_t jsHttpGet(duk_context* ctx) { return jsHttpAddRoute(ctx, "GET", false); }
duk_ret_t jsHttpPost(duk_context* ctx) { return jsHttpAddRoute(ctx, "POST", false); }
duk_ret_t jsHttpPut(duk_context* ctx) { return jsHttpAddRoute(ctx, "PUT", false); }
duk_ret_t jsHttpDel(duk_context* ctx) { return jsHttpAddRoute(ctx, "DELETE", false); }
duk_ret_t jsHttpPatch(duk_context* ctx) { return jsHttpAddRoute(ctx, "PATCH", false); }
duk_ret_t jsHttpOptions(duk_context* ctx) { return jsHttpAddRoute(ctx, "OPTIONS", false); }
duk_ret_t jsHttpUse(duk_context* ctx) { return jsHttpAddRoute(ctx, "*", true); }
duk_ret_t jsHttpNotFound(duk_context* ctx) {
    if (duk_is_function(ctx, 0)) {
        gHttp.hasNotFound = true;
        duk_push_global_stash(ctx);
        duk_dup(ctx, 0);
        duk_put_prop_string(ctx, -2, "__http_notfound");
        duk_pop(ctx);
    }
    duk_push_this(ctx);
    return 1;
}
duk_ret_t jsHttpServeStatic(duk_context* ctx) {
    gHttp.staticMounts.push_back({
        duk_get_string_default(ctx, 0, "/"),
        duk_get_string_default(ctx, 1, "/local")
    });
    duk_push_boolean(ctx, 1);
    return 1;
}
duk_ret_t jsHttpSimReq(duk_context* ctx) {
    std::string method = duk_get_string_default(ctx, 0, "GET");
    std::string fullUrl = duk_get_string_default(ctx, 1, "/");
    std::string body = duk_get_string_default(ctx, 2, "");
    gHttp.reqCount++;

    std::string path = fullUrl, queryStr;
    size_t qPos = fullUrl.find('?');
    if (qPos != std::string::npos) { path = fullUrl.substr(0, qPos); queryStr = fullUrl.substr(qPos + 1); }

    duk_push_object(ctx);
    duk_push_string(ctx, method.c_str()); duk_put_prop_string(ctx, -2, "method");
    duk_push_string(ctx, fullUrl.c_str()); duk_put_prop_string(ctx, -2, "url");
    duk_push_string(ctx, path.c_str()); duk_put_prop_string(ctx, -2, "path");
    duk_push_string(ctx, body.c_str()); duk_put_prop_string(ctx, -2, "body");
    duk_push_string(ctx, "127.0.0.1"); duk_put_prop_string(ctx, -2, "ip");
    duk_push_string(ctx, "127.0.0.1"); duk_put_prop_string(ctx, -2, "clientIP");
    duk_push_object(ctx); duk_put_prop_string(ctx, -2, "headers");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c);
        duk_get_prop_string(c, -1, "body");
        if (duk_peval_string(c, "(function(s){ try { return JSON.parse(s); } catch(e) { return {}; } })") == 0) {
            duk_insert(c, -2);
            if (duk_pcall(c, 1) != 0) { duk_pop(c); duk_push_object(c); }
        } else { duk_pop_2(c); duk_push_object(c); }
        return 1;
    }, 0); duk_put_prop_string(ctx, -2, "json");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        std::string key = duk_safe_to_string(c, 0);
        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
        duk_push_this(c);
        duk_get_prop_string(c, -1, "headers");
        duk_get_prop_string(c, -1, key.c_str());
        return 1;
    }, 1); duk_put_prop_string(ctx, -2, "getHeader");

    duk_push_object(ctx);
    std::stringstream qss(queryStr);
    std::string kv;
    while (std::getline(qss, kv, '&')) {
        size_t eq = kv.find('=');
        if (eq != std::string::npos) {
            duk_push_string(ctx, kv.substr(eq + 1).c_str());
            duk_put_prop_string(ctx, -2, kv.substr(0, eq).c_str());
        }
    }
    duk_put_prop_string(ctx, -2, "query");
    duk_push_object(ctx); duk_put_prop_string(ctx, -2, "params");

    duk_push_object(ctx);
    duk_push_int(ctx, 200); duk_put_prop_string(ctx, -2, "_status");
    duk_push_string(ctx, ""); duk_put_prop_string(ctx, -2, "_body");
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "_sent");
    duk_push_object(ctx); duk_put_prop_string(ctx, -2, "_headers");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c); duk_dup(c, 0); duk_put_prop_string(c, -2, "_status"); return 1;
    }, 1); duk_put_prop_string(ctx, -2, "status");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c);
        duk_get_prop_string(c, -1, "_headers");
        duk_dup(c, 0); duk_dup(c, 1); duk_put_prop(c, -3);
        duk_pop(c);
        return 1;
    }, 2); duk_put_prop_string(ctx, -2, "setHeader");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t { duk_push_this(c); return 1; }, 1);
    duk_put_prop_string(ctx, -2, "setHeaders");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c);
        duk_dup(c, 0); duk_put_prop_string(c, -2, "_body");
        duk_push_boolean(c, 1); duk_put_prop_string(c, -2, "_sent");
        return 1;
    }, DUK_VARARGS); duk_put_prop_string(ctx, -2, "send");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_push_this(c);
        if (duk_get_top(c) > 0 && !duk_is_undefined(c, 0)) {
            duk_dup(c, 0); duk_json_encode(c, -1);
        } else {
            duk_push_string(c, "null");
        }
        duk_put_prop_string(c, -2, "_body");
        duk_push_boolean(c, 1); duk_put_prop_string(c, -2, "_sent");
        return 1;
    }, 1); duk_put_prop_string(ctx, -2, "json");
    duk_get_prop_string(ctx, -1, "send"); duk_put_prop_string(ctx, -2, "html");
    duk_get_prop_string(ctx, -1, "send"); duk_put_prop_string(ctx, -2, "text");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        const char* p = duk_safe_to_string(c, 0);
        fs::path host; std::string drive;
        duk_push_this(c);
        if (resolveVfsPath(p ? p : "", host, drive)) {
            std::ifstream f(host, std::ios::binary);
            if (f) {
                std::ostringstream ss; ss << f.rdbuf();
                duk_push_string(c, ss.str().c_str()); duk_put_prop_string(c, -2, "_body");
                duk_push_boolean(c, 1); duk_put_prop_string(c, -2, "_sent");
                return 1;
            }
        }
        duk_push_int(c, 404); duk_put_prop_string(c, -2, "_status");
        duk_push_boolean(c, 1); duk_put_prop_string(c, -2, "_sent");
        return 1;
    }, DUK_VARARGS); duk_put_prop_string(ctx, -2, "sendFile");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        int code = duk_get_top(c) > 1 ? duk_to_int(c, 1) : 302;
        duk_push_this(c);
        duk_push_int(c, code); duk_put_prop_string(c, -2, "_status");
        duk_push_boolean(c, 1); duk_put_prop_string(c, -2, "_sent");
        return 1;
    }, DUK_VARARGS); duk_put_prop_string(ctx, -2, "redirect");
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t { duk_push_this(c); return 1; }, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "cors");

    for (const auto& r : gHttp.routes) {
        if (!r.isMiddleware && r.method != method && r.method != "ANY") continue;
        std::vector<std::pair<std::string, std::string>> params;
        if (!matchHttpPattern(r.pattern, path, params)) continue;

        duk_get_prop_string(ctx, -2, "params");
        for (const auto& p : params) {
            duk_push_string(ctx, p.second.c_str());
            duk_put_prop_string(ctx, -2, p.first.c_str());
        }
        duk_pop(ctx);

        duk_push_global_stash(ctx);
        if (duk_get_prop_string(ctx, -1, "__http_routes")) {
            if (duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(r.id)) && duk_is_function(ctx, -1)) {
                duk_dup(ctx, -5);
                duk_dup(ctx, -5);
                if (duk_pcall(ctx, 2) != 0) {
                    if (gSim) gSim->log(std::string("[HttpServer] Error: ") + duk_safe_to_string(ctx, -1));
                }
                duk_pop(ctx);
            } else {
                duk_pop(ctx);
            }
        }
        duk_pop_2(ctx);

        duk_get_prop_string(ctx, -1, "_sent");
        bool sent = duk_to_boolean(ctx, -1) != 0;
        duk_pop(ctx);
        if (sent) break;
    }

    duk_get_prop_string(ctx, -1, "_sent");
    bool anySent = duk_to_boolean(ctx, -1) != 0;
    duk_pop(ctx);
    if (!anySent && gHttp.hasNotFound) {
        duk_push_global_stash(ctx);
        if (duk_get_prop_string(ctx, -1, "__http_notfound") && duk_is_function(ctx, -1)) {
            duk_dup(ctx, -4);
            duk_dup(ctx, -4);
            if (duk_pcall(ctx, 2) != 0) duk_pop(ctx); else duk_pop(ctx);
        } else {
            duk_pop(ctx);
        }
        duk_pop(ctx);
    }

    duk_remove(ctx, -2);
    return 1;
}
} // namespace

static void pushColorConstants(duk_context* ctx) {
    struct ColDef { const char* name; uint32_t val; };
    static const ColDef defs[] = {
        {"COLOR_BLACK",   0x0000}, {"COLOR_WHITE",   0xFFFF},
        {"COLOR_BLUE",    0x001F}, {"COLOR_RED",     0xF800},
        {"COLOR_GREEN",   0x07E0}, {"COLOR_CYAN",    0x07FF},
        {"COLOR_MAGENTA", 0xF81F}, {"COLOR_YELLOW",  0xFFE0},
        {"COLOR_ORANGE",  0xFDA0}, {"COLOR_GRAY",    0x8410},
        {"TFT_BLACK",     0x0000}, {"TFT_WHITE",     0xFFFF},
        {"TFT_BLUE",      0x001F}, {"TFT_RED",       0xF800},
        {"TFT_GREEN",     0x07E0}, {"TFT_CYAN",      0x07FF},
        {"TFT_MAGENTA",   0xF81F}, {"TFT_YELLOW",    0xFFE0},
        {"TFT_ORANGE",    0xFDA0}, {"TFT_DARKGREY",  0x7BEF}
    };
    for (const auto& d : defs) {
        duk_push_uint(ctx, d.val);
        duk_put_prop_string(ctx, -2, d.name);
    }
}

static void pushGraphicsMethods(duk_context* ctx) {
    duk_push_c_function(ctx, jsWidth, 0);                  duk_put_prop_string(ctx, -2, "screenWidth");
    duk_push_c_function(ctx, jsHeight, 0);                 duk_put_prop_string(ctx, -2, "screenHeight");
    duk_push_c_function(ctx, jsWidth, 0);                  duk_put_prop_string(ctx, -2, "width");
    duk_push_c_function(ctx, jsHeight, 0);                 duk_put_prop_string(ctx, -2, "height");
    duk_push_c_function(ctx, jsFillScreen, 1);             duk_put_prop_string(ctx, -2, "fillScreen");
    duk_push_c_function(ctx, jsSetTextColor, DUK_VARARGS); duk_put_prop_string(ctx, -2, "setTextColor");
    duk_push_c_function(ctx, jsSetTextSize, 1);            duk_put_prop_string(ctx, -2, "setTextSize");
    duk_push_c_function(ctx, jsDrawString, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "drawString");
    duk_push_c_function(ctx, jsTextWidth, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "textWidth");
    duk_push_c_function(ctx, jsTextHeight, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "textHeight");
    duk_push_c_function(ctx, jsSysColor565, 3);            duk_put_prop_string(ctx, -2, "color565");
    duk_push_c_function(ctx, jsSysColor565, 3);            duk_put_prop_string(ctx, -2, "rgb565");
    duk_push_c_function(ctx, jsDisplaySetRotation, 1);     duk_put_prop_string(ctx, -2, "setRotation");
    duk_push_c_function(ctx, jsDisplayGetRotation, 0);     duk_put_prop_string(ctx, -2, "getRotation");
    duk_push_c_function(ctx, jsDisplaySetOrientation, 1);  duk_put_prop_string(ctx, -2, "setOrientation");
    duk_push_c_function(ctx, jsDisplayGetOrientation, 0);  duk_put_prop_string(ctx, -2, "getOrientation");
    duk_push_c_function(ctx, jsDrawPixel, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "drawPixel");
    duk_push_c_function(ctx, jsDrawLine, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "drawLine");
    duk_push_c_function(ctx, jsDrawRect, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "drawRect");
    duk_push_c_function(ctx, jsFillRect, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "fillRect");
    duk_push_c_function(ctx, jsDrawRoundRect, DUK_VARARGS);duk_put_prop_string(ctx, -2, "drawRoundRect");
    duk_push_c_function(ctx, jsFillRoundRect, DUK_VARARGS);duk_put_prop_string(ctx, -2, "fillRoundRect");
    duk_push_c_function(ctx, jsDrawCircle, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "drawCircle");
    duk_push_c_function(ctx, jsFillCircle, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "fillCircle");
    duk_push_c_function(ctx, jsDrawEllipse, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "drawEllipse");
    duk_push_c_function(ctx, jsFillEllipse, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "fillEllipse");
    duk_push_c_function(ctx, jsDrawTriangle, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawTriangle");
    duk_push_c_function(ctx, jsFillTriangle, DUK_VARARGS); duk_put_prop_string(ctx, -2, "fillTriangle");
    duk_push_c_function(ctx, jsCreateSprite, 2);           duk_put_prop_string(ctx, -2, "createSprite");
    duk_push_c_function(ctx, jsBindSprite, 1);             duk_put_prop_string(ctx, -2, "bindSprite");
    duk_push_c_function(ctx, jsPushSprite, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "pushSprite");
    duk_push_c_function(ctx, jsDeleteSprite, 0);           duk_put_prop_string(ctx, -2, "deleteSprite");
    duk_push_c_function(ctx, jsSysColor, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "color");
    duk_push_c_function(ctx, jsDrawFastHLine, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawFastHLine");
    duk_push_c_function(ctx, jsDrawFastVLine, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawFastVLine");
    duk_push_c_function(ctx, jsUiPrompt, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "prompt");
}

static void pushFastMathObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_number(ctx, KRYON_PI_D);                   duk_put_prop_string(ctx, -2, "PI");
    duk_push_number(ctx, KRYON_PI_D * 0.5);             duk_put_prop_string(ctx, -2, "HALF_PI");
    duk_push_number(ctx, KRYON_PI_D * 2.0);             duk_put_prop_string(ctx, -2, "TWO_PI");
    duk_push_number(ctx, KRYON_PI_D / 180.0);           duk_put_prop_string(ctx, -2, "DEG_TO_RAD");
    duk_push_number(ctx, 180.0 / KRYON_PI_D);           duk_put_prop_string(ctx, -2, "RAD_TO_DEG");
    duk_push_c_function(ctx, jsFmSin, 1);               duk_put_prop_string(ctx, -2, "sin");
    duk_push_c_function(ctx, jsFmCos, 1);               duk_put_prop_string(ctx, -2, "cos");
    duk_push_c_function(ctx, jsFmTan, 1);               duk_put_prop_string(ctx, -2, "tan");
    duk_push_c_function(ctx, jsFmAsin, 1);              duk_put_prop_string(ctx, -2, "asin");
    duk_push_c_function(ctx, jsFmAcos, 1);              duk_put_prop_string(ctx, -2, "acos");
    duk_push_c_function(ctx, jsFmAtan2, 2);             duk_put_prop_string(ctx, -2, "atan2");
    duk_push_c_function(ctx, jsFmSqrt, 1);              duk_put_prop_string(ctx, -2, "sqrt");
    duk_push_c_function(ctx, jsFmHypot, 2);             duk_put_prop_string(ctx, -2, "hypot");
    duk_push_c_function(ctx, jsFmClamp, 3);             duk_put_prop_string(ctx, -2, "clamp");
    duk_push_c_function(ctx, jsFmLerp, 3);              duk_put_prop_string(ctx, -2, "lerp");
    duk_push_c_function(ctx, jsFmMap, 5);               duk_put_prop_string(ctx, -2, "map");
    duk_push_c_function(ctx, jsFmDegToRad, 1);          duk_put_prop_string(ctx, -2, "degToRad");
    duk_push_c_function(ctx, jsFmRadToDeg, 1);          duk_put_prop_string(ctx, -2, "radToDeg");
    duk_push_c_function(ctx, jsFmFastSin, 1);           duk_put_prop_string(ctx, -2, "fastSin");
    duk_push_c_function(ctx, jsFmFastCos, 1);           duk_put_prop_string(ctx, -2, "fastCos");
    duk_push_c_function(ctx, jsFmRandom, 0);            duk_put_prop_string(ctx, -2, "random");
    duk_push_c_function(ctx, jsFmRandomRange, 2);       duk_put_prop_string(ctx, -2, "randomRange");
    duk_push_c_function(ctx, jsFmVec2Dist, 4);          duk_put_prop_string(ctx, -2, "vec2Distance");
    duk_push_c_function(ctx, jsFmVec3Dist, 6);          duk_put_prop_string(ctx, -2, "vec3Distance");
    duk_push_c_function(ctx, jsFmDot2, 4);              duk_put_prop_string(ctx, -2, "dot2");
    duk_push_c_function(ctx, jsFmDot3, 6);              duk_put_prop_string(ctx, -2, "dot3");
    duk_push_c_function(ctx, jsFmCross3, 6);            duk_put_prop_string(ctx, -2, "cross3");
    duk_push_c_function(ctx, jsFmNorm2, 2);             duk_put_prop_string(ctx, -2, "normalize2");
    duk_push_c_function(ctx, jsFmNorm3, 3);             duk_put_prop_string(ctx, -2, "normalize3");
    duk_push_c_function(ctx, jsFmArraySum, 1);          duk_put_prop_string(ctx, -2, "arraySum");
    duk_push_c_function(ctx, jsFmArrayMinMax, 1);       duk_put_prop_string(ctx, -2, "arrayMinMax");
    duk_push_c_function(ctx, jsFmArrayDot, 2);          duk_put_prop_string(ctx, -2, "arrayDot");
    duk_push_c_function(ctx, jsFmMat4Identity, 0);      duk_put_prop_string(ctx, -2, "mat4Identity");
    duk_push_c_function(ctx, jsFmMat4Multiply, 2);      duk_put_prop_string(ctx, -2, "mat4Multiply");
    duk_push_c_function(ctx, jsFmMat4Rotate, DUK_VARARGS); duk_put_prop_string(ctx, -2, "mat4Rotate");
    duk_push_c_function(ctx, jsFmMat4Perspective, 4);   duk_put_prop_string(ctx, -2, "mat4Perspective");
    duk_push_c_function(ctx, jsFmTransformVertices, DUK_VARARGS); duk_put_prop_string(ctx, -2, "transformVertices");
}

static void pushKryon3DObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, js3dBeginV3, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "begin");
    duk_push_c_function(ctx, js3dClear, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "clear");
    duk_push_c_function(ctx, js3dDirectDraw, 1);            duk_put_prop_string(ctx, -2, "directDraw");
    duk_push_c_function(ctx, js3dGetWidth, 0);              duk_put_prop_string(ctx, -2, "getWidth");
    duk_push_c_function(ctx, js3dGetHeight, 0);             duk_put_prop_string(ctx, -2, "getHeight");
    duk_push_c_function(ctx, js3dRender, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "render");
    duk_push_c_function(ctx, js3dRender, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "flush");
    duk_push_c_function(ctx, js3dEnd, 0);                   duk_put_prop_string(ctx, -2, "end");
    duk_push_c_function(ctx, js3dSetViewport, 4);           duk_put_prop_string(ctx, -2, "setViewport");
    duk_push_c_function(ctx, js3dSetCamera, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "setCamera");
    duk_push_c_function(ctx, js3dSetLightV3, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "setLight");
    duk_push_c_function(ctx, js3dSetFog, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "setFog");
    duk_push_c_function(ctx, js3dDrawLine, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "drawLine");
    duk_push_c_function(ctx, js3dDrawTriangle, DUK_VARARGS);duk_put_prop_string(ctx, -2, "drawTriangle");
    duk_push_c_function(ctx, js3dFillTriangle, DUK_VARARGS);duk_put_prop_string(ctx, -2, "fillTriangle");
    duk_push_c_function(ctx, js3dDrawCubeV3, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "drawCube");
    duk_push_c_function(ctx, js3dDrawBillboard, DUK_VARARGS);duk_put_prop_string(ctx, -2, "drawBillboard");
    duk_push_c_function(ctx, js3dDrawMesh, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "drawMesh");
}

static void pushCryptoObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsCryptoSha256, 1);               duk_put_prop_string(ctx, -2, "sha256");
    duk_push_c_function(ctx, jsCryptoHmacSha256, 2);           duk_put_prop_string(ctx, -2, "hmacSha256");
    duk_push_c_function(ctx, jsCryptoRandomBytes, 1);          duk_put_prop_string(ctx, -2, "randomBytes");
    duk_push_c_function(ctx, jsCryptoSha512, 1);               duk_put_prop_string(ctx, -2, "sha512");
    duk_push_c_function(ctx, jsCryptoAesEncrypt, DUK_VARARGS); duk_put_prop_string(ctx, -2, "aesEncrypt");
    duk_push_c_function(ctx, jsCryptoAesDecrypt, DUK_VARARGS); duk_put_prop_string(ctx, -2, "aesDecrypt");
    duk_push_c_function(ctx, jsCryptoRsaVerify, 3);            duk_put_prop_string(ctx, -2, "rsaVerify");
}

static void pushNotifyFunctionObject(duk_context* ctx) {
    duk_push_c_function(ctx, jsNotifyShow, DUK_VARARGS);
    duk_push_c_function(ctx, jsNotifyShow, DUK_VARARGS); duk_put_prop_string(ctx, -2, "show");
    duk_push_c_function(ctx, jsNotifyDismiss, 1);        duk_put_prop_string(ctx, -2, "dismiss");
    duk_push_c_function(ctx, jsNotifyClearAll, 0);       duk_put_prop_string(ctx, -2, "clearAll");
    duk_push_c_function(ctx, jsNotifyIsActive, 0);       duk_put_prop_string(ctx, -2, "isActive");
    duk_push_c_function(ctx, jsNotifyIsActive, 0);       duk_put_prop_string(ctx, -2, "hasActive");
    duk_push_c_function(ctx, jsUiPrompt, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "prompt");
}

static void pushPwmObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsPwmSetup, DUK_VARARGS); duk_put_prop_string(ctx, -2, "setup");
    duk_push_c_function(ctx, jsPwmWrite, 2);           duk_put_prop_string(ctx, -2, "write");
    duk_push_c_function(ctx, jsPwmWrite, 2);           duk_put_prop_string(ctx, -2, "setDuty");
    duk_push_c_function(ctx, jsPwmFreq, 2);            duk_put_prop_string(ctx, -2, "setFrequency");
    duk_push_c_function(ctx, jsPwmTone, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "setTone");
    duk_push_c_function(ctx, jsPwmNoopBool, 1);        duk_put_prop_string(ctx, -2, "stopTone");
    duk_push_c_function(ctx, jsPwmNoopBool, DUK_VARARGS); duk_put_prop_string(ctx, -2, "setServo");
    duk_push_c_function(ctx, jsPwmNoopBool, 1);        duk_put_prop_string(ctx, -2, "detach");
    duk_push_c_function(ctx, jsPwmGetChannel, 1);      duk_put_prop_string(ctx, -2, "getChannel");
    duk_push_c_function(ctx, jsPwmReset, 0);           duk_put_prop_string(ctx, -2, "reset");
}

static void pushI2cObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsI2cBegin, DUK_VARARGS); duk_put_prop_string(ctx, -2, "begin");
    duk_push_c_function(ctx, jsI2cEnd, 0);             duk_put_prop_string(ctx, -2, "end");
    duk_push_c_function(ctx, jsI2cScan, 0);            duk_put_prop_string(ctx, -2, "scan");
    duk_push_c_function(ctx, jsI2cPing, 1);            duk_put_prop_string(ctx, -2, "ping");
    duk_push_c_function(ctx, jsI2cReadReg, 2);         duk_put_prop_string(ctx, -2, "readReg");
    duk_push_c_function(ctx, jsI2cWriteBool, 3);       duk_put_prop_string(ctx, -2, "writeReg");
    duk_push_c_function(ctx, jsI2cReadReg, DUK_VARARGS); duk_put_prop_string(ctx, -2, "readReg16");
    duk_push_c_function(ctx, jsI2cWriteBool, DUK_VARARGS); duk_put_prop_string(ctx, -2, "writeReg16");
    duk_push_c_function(ctx, jsI2cReadBytes, 3);       duk_put_prop_string(ctx, -2, "readRegBytes");
    duk_push_c_function(ctx, jsI2cWriteBool, 2);       duk_put_prop_string(ctx, -2, "write");
    duk_push_c_function(ctx, jsI2cReadBytes, 2);       duk_put_prop_string(ctx, -2, "read");
    duk_push_c_function(ctx, jsI2cEnd, 0);             duk_put_prop_string(ctx, -2, "reset");
}

static void pushGpioObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "INPUT");
    duk_push_int(ctx, 1); duk_put_prop_string(ctx, -2, "OUTPUT");
    duk_push_int(ctx, 2); duk_put_prop_string(ctx, -2, "INPUT_PULLUP");
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "LOW");
    duk_push_int(ctx, 1); duk_put_prop_string(ctx, -2, "HIGH");
    duk_push_c_function(ctx, jsGpioPinMode, 2);         duk_put_prop_string(ctx, -2, "pinMode");
    duk_push_c_function(ctx, jsGpioDigitalWrite, 2);    duk_put_prop_string(ctx, -2, "digitalWrite");
    duk_push_c_function(ctx, jsGpioDigitalRead, 1);     duk_put_prop_string(ctx, -2, "digitalRead");
    duk_push_c_function(ctx, jsGpioAnalogRead, 1);      duk_put_prop_string(ctx, -2, "analogRead");
    duk_push_c_function(ctx, jsGpioAnalogWrite, 2);     duk_put_prop_string(ctx, -2, "analogWrite");
    duk_push_c_function(ctx, jsGpioPulseIn, DUK_VARARGS);duk_put_prop_string(ctx, -2, "pulseIn");
}

static void pushIpcObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsIpcGetLaunchArgsSafe, 0); duk_put_prop_string(ctx, -2, "getLaunchArgs");
    duk_push_c_function(ctx, jsIpcLaunch, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "launch");
    duk_push_c_function(ctx, jsIpcLaunch, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "openFile");
    duk_push_c_function(ctx, jsIpcSendV3, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "send");
    duk_push_c_function(ctx, jsIpcOnMessageV3, 1);       duk_put_prop_string(ctx, -2, "onMessage");
}

static void pushSpeakerObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsSpeakerPlay, 1);           duk_put_prop_string(ctx, -2, "play");
    duk_push_c_function(ctx, jsSpeakerPlay, 1);           duk_put_prop_string(ctx, -2, "playMp3");
    duk_push_c_function(ctx, jsSpeakerPlayWav, 1);        duk_put_prop_string(ctx, -2, "playWav");
    duk_push_c_function(ctx, jsSpeakerStopV3, 0);         duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsSpeakerStopV3, 1);         duk_put_prop_string(ctx, -2, "seek");
    duk_push_c_function(ctx, jsSpeakerSetVolume, 1);      duk_put_prop_string(ctx, -2, "setVolume");
    duk_push_c_function(ctx, jsSpeakerGetVolume, 0);      duk_put_prop_string(ctx, -2, "getVolume");
    duk_push_c_function(ctx, jsSpeakerBeep, DUK_VARARGS); duk_put_prop_string(ctx, -2, "beep");
    duk_push_c_function(ctx, jsSpeakerBeep, DUK_VARARGS); duk_put_prop_string(ctx, -2, "tone");
    duk_push_c_function(ctx, jsSpeakerBeep, DUK_VARARGS); duk_put_prop_string(ctx, -2, "playTone");
    duk_push_c_function(ctx, jsSpeakerPlayBeep, 1);       duk_put_prop_string(ctx, -2, "playBeep");
    duk_push_c_function(ctx, jsSpeakerMute, 1);           duk_put_prop_string(ctx, -2, "mute");
    duk_push_c_function(ctx, jsSpeakerIsMuted, 0);        duk_put_prop_string(ctx, -2, "isMuted");
    duk_push_c_function(ctx, jsSpeakerStopV3, 0);         duk_put_prop_string(ctx, -2, "stopTone");
    duk_push_c_function(ctx, jsSpeakerMelody, 1);         duk_put_prop_string(ctx, -2, "playMelody");
    duk_push_c_function(ctx, jsSpeakerIsPlaying, 0);      duk_put_prop_string(ctx, -2, "isPlaying");
    duk_push_c_function(ctx, jsSpeakerStopV3, 0);         duk_put_prop_string(ctx, -2, "pause");
    duk_push_c_function(ctx, jsSpeakerIsPlaying, 0);      duk_put_prop_string(ctx, -2, "resume");
    duk_push_c_function(ctx, jsSpeakerZero, 0);           duk_put_prop_string(ctx, -2, "getPosition");
    duk_push_c_function(ctx, jsSpeakerZero, 0);           duk_put_prop_string(ctx, -2, "getDuration");
}

static void pushAiObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsAiStatus, 0);              duk_put_prop_string(ctx, -2, "status");
    duk_push_c_function(ctx, jsAiChat, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "chat");
    duk_push_c_function(ctx, jsAiChat, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "ask");
    duk_push_c_function(ctx, jsAiStream, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "stream");
    duk_push_c_function(ctx, jsAiExtract, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "extract");
    duk_push_c_function(ctx, jsAiVision, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "vision");
    duk_push_c_function(ctx, jsIpcNoop, 1);               duk_put_prop_string(ctx, -2, "setModel");
    duk_push_c_function(ctx, jsIpcNoop, 1);               duk_put_prop_string(ctx, -2, "setApiKey");
    duk_push_c_function(ctx, jsAiChat, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "prompt");
}

static void pushLocalAiMethodsOntoTop(duk_context* ctx) {
    duk_push_c_function(ctx, jsLocalAiAvail, 0);          duk_put_prop_string(ctx, -2, "isAvailable");
    duk_push_c_function(ctx, jsLocalAiLoaded, 0);         duk_put_prop_string(ctx, -2, "isModelLoaded");
    duk_push_c_function(ctx, jsLocalAiLoad, DUK_VARARGS); duk_put_prop_string(ctx, -2, "loadModel");
    duk_push_c_function(ctx, jsLocalAiUnload, 0);         duk_put_prop_string(ctx, -2, "unloadModel");
    duk_push_c_function(ctx, jsLocalAiClasses, 0);        duk_put_prop_string(ctx, -2, "getClasses");
    duk_push_c_function(ctx, jsLocalAiGen, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "generateImage");
    // v3.0.0 LocalAI API
    duk_push_c_function(ctx, jsLocalAiLoadObj, 1);        duk_put_prop_string(ctx, -2, "load");
    duk_push_c_function(ctx, jsLocalAiUnload, 0);         duk_put_prop_string(ctx, -2, "unload");
    duk_push_c_function(ctx, jsLocalAiLoaded, 0);         duk_put_prop_string(ctx, -2, "isLoaded");
    duk_push_c_function(ctx, jsLocalAiGetInfo, 0);        duk_put_prop_string(ctx, -2, "getInfo");
    duk_push_c_function(ctx, jsLocalAiStep, 1);           duk_put_prop_string(ctx, -2, "step");
    duk_push_c_function(ctx, jsLocalAiEncode, 1);         duk_put_prop_string(ctx, -2, "encode");
    duk_push_c_function(ctx, jsLocalAiDecode, 1);         duk_put_prop_string(ctx, -2, "decode");
    duk_push_c_function(ctx, jsLocalAiGenerateV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "generate");
    duk_push_c_function(ctx, jsLocalAiBlitFrame, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "blitFrame");
    duk_push_c_function(ctx, jsLocalAiSetParam, 2);       duk_put_prop_string(ctx, -2, "setParam");
    duk_push_c_function(ctx, jsLocalAiReset, 0);          duk_put_prop_string(ctx, -2, "reset");
    duk_push_c_function(ctx, jsLocalAiGetLastError, 0);   duk_put_prop_string(ctx, -2, "getLastError");
    duk_push_c_function(ctx, jsLocalAiCreateSample, 1);   duk_put_prop_string(ctx, -2, "createSampleModel");
}

static void pushLocalAiObject(duk_context* ctx) {
    duk_push_object(ctx);
    pushLocalAiMethodsOntoTop(ctx);
}

static void pushGpsObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsGpsIsAvailable, 0);        duk_put_prop_string(ctx, -2, "isAvailable");
    duk_push_c_function(ctx, jsGpsIsEnabled, 0);          duk_put_prop_string(ctx, -2, "isEnabled");
    duk_push_c_function(ctx, jsGpsStart, 0);              duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsGpsStart, 0);              duk_put_prop_string(ctx, -2, "enable");
    duk_push_c_function(ctx, jsGpsStop, 0);               duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsGpsStop, 0);               duk_put_prop_string(ctx, -2, "disable");
    duk_push_c_function(ctx, jsGpsHasFix, 0);             duk_put_prop_string(ctx, -2, "hasFix");
    duk_push_c_function(ctx, jsGpsIsValid, 0);            duk_put_prop_string(ctx, -2, "isValid");
    duk_push_c_function(ctx, jsGpsGetLocation, 0);        duk_put_prop_string(ctx, -2, "getLocation");
    duk_push_c_function(ctx, jsGpsGetLastLocation, 0);    duk_put_prop_string(ctx, -2, "getLastKnownLocation");
    duk_push_c_function(ctx, jsGpsGetSatellites, 0);      duk_put_prop_string(ctx, -2, "getSatellites");
    duk_push_c_function(ctx, jsGpsGetStatus, 0);          duk_put_prop_string(ctx, -2, "getStatus");
    duk_push_c_function(ctx, jsGpsGetTime, 0);            duk_put_prop_string(ctx, -2, "getTime");
    duk_push_c_function(ctx, jsGpsSyncTime, 0);           duk_put_prop_string(ctx, -2, "syncSystemTime");
    duk_push_c_function(ctx, jsGpsGetNMEA, 0);            duk_put_prop_string(ctx, -2, "getNMEA");
    duk_push_c_function(ctx, jsGpsSetBaud, 1);            duk_put_prop_string(ctx, -2, "setBaud");
    duk_push_c_function(ctx, jsGpsGetBaud, 0);            duk_put_prop_string(ctx, -2, "getBaud");
    duk_push_c_function(ctx, jsGpsSetUpdateRate, 1);      duk_put_prop_string(ctx, -2, "setUpdateRate");
    duk_push_c_function(ctx, jsGpsSetUpdateRate, 1);      duk_put_prop_string(ctx, -2, "setRate");
    duk_push_c_function(ctx, jsGpsDistance, 4);           duk_put_prop_string(ctx, -2, "distanceBetween");
    duk_push_c_function(ctx, jsGpsCourseTo, 4);           duk_put_prop_string(ctx, -2, "courseTo");
    duk_push_c_function(ctx, jsGpsIsInsideCircle, 5);     duk_put_prop_string(ctx, -2, "isInsideCircle");
    duk_push_c_function(ctx, jsGpsWatch, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "watchPosition");
    duk_push_c_function(ctx, jsGpsClearWatch, 1);         duk_put_prop_string(ctx, -2, "clearWatch");
    duk_push_c_function(ctx, jsGpsHasPermission, 0);      duk_put_prop_string(ctx, -2, "hasPermission");
    duk_push_c_function(ctx, jsGpsRequestPermission, 0);  duk_put_prop_string(ctx, -2, "requestPermission");
    duk_push_c_function(ctx, jsGpsSetMock, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "_setMockLocation");
}

static void pushBluetoothObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleEnable, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "enable");
    duk_push_c_function(ctx, jsBleDisable, 0);            duk_put_prop_string(ctx, -2, "disable");
    duk_push_c_function(ctx, jsBleIsEnabled, 0);          duk_put_prop_string(ctx, -2, "isEnabled");
    duk_push_c_function(ctx, jsBleGetState, 0);           duk_put_prop_string(ctx, -2, "getState");
    duk_push_c_function(ctx, jsBleGetCapabilities, 0);    duk_put_prop_string(ctx, -2, "getCapabilities");
    duk_push_c_function(ctx, jsBleHasFeature, 1);         duk_put_prop_string(ctx, -2, "hasFeature");
    duk_push_c_function(ctx, jsBleGetName, 0);            duk_put_prop_string(ctx, -2, "getName");
    duk_push_c_function(ctx, jsBleGetName, 0);            duk_put_prop_string(ctx, -2, "getDeviceName");
    duk_push_c_function(ctx, jsBleSetName, 1);            duk_put_prop_string(ctx, -2, "setName");
    duk_push_c_function(ctx, jsBleSetName, 1);            duk_put_prop_string(ctx, -2, "setDeviceName");
    duk_push_c_function(ctx, jsBleGetAddress, 0);         duk_put_prop_string(ctx, -2, "getAddress");
    duk_push_c_function(ctx, jsBleGetAddress, 0);         duk_put_prop_string(ctx, -2, "getMacAddress");
    duk_push_c_function(ctx, jsBleSetTxPower, 1);         duk_put_prop_string(ctx, -2, "setTxPower");
    duk_push_c_function(ctx, jsBleGetTxPower, 0);         duk_put_prop_string(ctx, -2, "getTxPower");
    duk_push_c_function(ctx, jsIpcNoop, 0);               duk_put_prop_string(ctx, -2, "poll");
    duk_push_c_function(ctx, jsBleGetDevices, 0);         duk_put_prop_string(ctx, -2, "scan");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleParseBeacon, 1); duk_put_prop_string(ctx, -2, "parseBeacon");
    duk_put_prop_string(ctx, -2, "Utils");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleGattConnect, DUK_VARARGS); duk_put_prop_string(ctx, -2, "connect");
    duk_push_c_function(ctx, jsEmptyArray, 0); duk_put_prop_string(ctx, -2, "getConnectedDevices");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleScanStart, DUK_VARARGS); duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsBleScanStop, 0);            duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsBleScanIsScanning, 0);      duk_put_prop_string(ctx, -2, "isScanning");
    duk_push_c_function(ctx, jsBleScanOn, 2);              duk_put_prop_string(ctx, -2, "on");
    duk_push_c_function(ctx, jsBleScanOff, 1);             duk_put_prop_string(ctx, -2, "off");
    duk_push_c_function(ctx, jsBleGetDevices, 0);          duk_put_prop_string(ctx, -2, "getDevices");
    duk_put_prop_string(ctx, -2, "Scanner");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleCreateService, 1); duk_put_prop_string(ctx, -2, "createService");
    duk_push_c_function(ctx, jsBleSrvStart, 0);      duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsBleSrvStop, 0);       duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsBleBoolTrue, DUK_VARARGS); duk_put_prop_string(ctx, -2, "addService");
    duk_put_prop_string(ctx, -2, "Server");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleAdvStart, DUK_VARARGS); duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsBleAdvStart, DUK_VARARGS); duk_put_prop_string(ctx, -2, "startExtended");
    duk_push_c_function(ctx, jsBleAdvStop, 0);            duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsBleAdvIsAdv, 0);           duk_put_prop_string(ctx, -2, "isAdvertising");
    duk_push_c_function(ctx, jsBleAdvSetName, 1);         duk_put_prop_string(ctx, -2, "setName");
    duk_put_prop_string(ctx, -2, "Advertiser");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleHidBegin, DUK_VARARGS); duk_put_prop_string(ctx, -2, "begin");
    duk_push_c_function(ctx, jsBleHidBegin, DUK_VARARGS); duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsBleHidEnd, 0);             duk_put_prop_string(ctx, -2, "end");
    duk_push_c_function(ctx, jsBleHidEnd, 0);             duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsBleHidIsConn, 0);          duk_put_prop_string(ctx, -2, "isConnected");
    duk_push_c_function(ctx, jsBleHidWrite, 1);           duk_put_prop_string(ctx, -2, "write");
    duk_push_c_function(ctx, jsBleHidWrite, 1);           duk_put_prop_string(ctx, -2, "press");
    duk_push_c_function(ctx, jsBleBoolTrue, 1);           duk_put_prop_string(ctx, -2, "release");
    duk_push_c_function(ctx, jsBleBoolTrue, 0);           duk_put_prop_string(ctx, -2, "releaseAll");
    duk_push_c_function(ctx, jsBleBoolTrue, DUK_VARARGS); duk_put_prop_string(ctx, -2, "sendKey");
    duk_push_c_function(ctx, jsBleHidSpecial, 1);         duk_put_prop_string(ctx, -2, "sendSpecial");
    duk_push_c_function(ctx, jsBleHidSpecial, 1);         duk_put_prop_string(ctx, -2, "sendMedia");
    duk_put_prop_string(ctx, -2, "Keyboard");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "sync");
    duk_push_c_function(ctx, jsIpcNoop, DUK_VARARGS); duk_put_prop_string(ctx, -2, "on");
    duk_put_prop_string(ctx, -2, "Periodic");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "listen");
    duk_put_prop_string(ctx, -2, "L2CAP");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsBleBoolTrue, 1);   duk_put_prop_string(ctx, -2, "setPairingMode");
    duk_push_c_function(ctx, jsBleBoolTrue, 1);   duk_put_prop_string(ctx, -2, "setStaticPasskey");
    duk_push_c_function(ctx, jsEmptyArray, 0);    duk_put_prop_string(ctx, -2, "getBondedDevices");
    duk_push_c_function(ctx, jsBleBoolTrue, 1);   duk_put_prop_string(ctx, -2, "removeBond");
    duk_put_prop_string(ctx, -2, "Security");
    duk_put_prop_string(ctx, -2, "BLE");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "init");
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "startProvisioning");
    duk_push_c_function(ctx, jsFalse, 0);           duk_put_prop_string(ctx, -2, "isProvisioned");
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "send");
    duk_push_c_function(ctx, jsIpcNoop, 0);         duk_put_prop_string(ctx, -2, "reset");
    duk_put_prop_string(ctx, -2, "Mesh");

   duk_push_object(ctx);
    duk_push_boolean(ctx, 0); duk_put_prop_string(ctx, -2, "isSupported");
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "start");
    duk_push_c_function(ctx, jsFalse, 0);           duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsIpcNoop, DUK_VARARGS); duk_put_prop_string(ctx, -2, "on");
    duk_put_prop_string(ctx, -2, "Discovery");
    duk_push_object(ctx);
    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        duk_eval_string(c, "Promise.reject(new Error('UnsupportedHardwareError'))");
        return 1;
    }, DUK_VARARGS); duk_put_prop_string(ctx, -2, "connect");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "listen");
    duk_put_prop_string(ctx, -2, "Serial");
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, 0); duk_put_prop_string(ctx, -2, "startSink");
    duk_push_c_function(ctx, jsFalse, 0); duk_put_prop_string(ctx, -2, "stopSink");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "startSource");
    duk_push_c_function(ctx, jsFalse, 0); duk_put_prop_string(ctx, -2, "stopSource");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "sendControl");
    duk_put_prop_string(ctx, -2, "Audio");
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, DUK_VARARGS); duk_put_prop_string(ctx, -2, "init");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "connect");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "dial");
    duk_push_c_function(ctx, jsFalse, 0); duk_put_prop_string(ctx, -2, "answer");
    duk_push_c_function(ctx, jsFalse, 0); duk_put_prop_string(ctx, -2, "hangup");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "setSpeakerVolume");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "setMicVolume");
    duk_put_prop_string(ctx, -2, "Telephony");
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "connectHost");
    duk_push_c_function(ctx, jsFalse, 1); duk_put_prop_string(ctx, -2, "startDevice");
    duk_push_c_function(ctx, jsFalse, 2); duk_put_prop_string(ctx, -2, "sendReport");
    duk_put_prop_string(ctx, -2, "HID");
    duk_put_prop_string(ctx, -2, "Classic");
}

static void pushNetworkObject(duk_context* ctx) {
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsNetIsConn, 0);              duk_put_prop_string(ctx, -2, "isConnected");
    duk_push_c_function(ctx, jsNetHasInet, 0);             duk_put_prop_string(ctx, -2, "hasInternet");
    duk_push_c_function(ctx, jsNetGetIP, 0);               duk_put_prop_string(ctx, -2, "getIP");
    duk_push_c_function(ctx, jsNetGetSSID, 0);             duk_put_prop_string(ctx, -2, "getSSID");
    duk_push_c_function(ctx, jsNetGetRSSI, 0);             duk_put_prop_string(ctx, -2, "getRSSI");
    duk_push_c_function(ctx, jsNetScan, 0);                duk_put_prop_string(ctx, -2, "scanNetworks");
    duk_push_c_function(ctx, jsNetConnect, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "connect");
    duk_push_c_function(ctx, jsNetConnect, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "showWiFiPrompt");
    duk_push_c_function(ctx, jsNetDisconnect, 0);          duk_put_prop_string(ctx, -2, "disconnect");
    duk_push_c_function(ctx, jsNetGet, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "get");
    duk_push_c_function(ctx, jsNetPost, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "post");
    duk_push_c_function(ctx, jsNetPut, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "put");
    duk_push_c_function(ctx, jsNetDelete, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "delete");
    duk_push_c_function(ctx, jsNetDelete, DUK_VARARGS);    duk_put_prop_string(ctx, -2, "del");
    duk_push_c_function(ctx, jsNetRequest, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "request");
    duk_push_c_function(ctx, jsNetDownloadFile, DUK_VARARGS);duk_put_prop_string(ctx,-2,"downloadFile");
    duk_push_c_function(ctx, jsNetSetProxy, 1);            duk_put_prop_string(ctx, -2, "setProxy");
    duk_push_c_function(ctx, jsNetGetProxy, 0);            duk_put_prop_string(ctx, -2, "getProxy");
}

static void pushHttpServerMethods(duk_context* ctx) {
    duk_push_c_function(ctx, jsHttpListen, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "listen");
    duk_push_c_function(ctx, jsHttpStop, 0);               duk_put_prop_string(ctx, -2, "stop");
    duk_push_c_function(ctx, jsHttpIsRunning, 0);          duk_put_prop_string(ctx, -2, "isRunning");
    duk_push_c_function(ctx, jsHttpGetPort, 0);            duk_put_prop_string(ctx, -2, "getPort");
    duk_push_c_function(ctx, jsHttpGetUrl, 0);             duk_put_prop_string(ctx, -2, "getURL");
    duk_push_c_function(ctx, jsHttpGetStats, 0);           duk_put_prop_string(ctx, -2, "getStats");
    duk_push_c_function(ctx, jsIpcNoop, 0);                duk_put_prop_string(ctx, -2, "poll");
    duk_push_c_function(ctx, jsHttpReset, 0);              duk_put_prop_string(ctx, -2, "reset");
    duk_push_c_function(ctx, jsHttpOn, 3);                 duk_put_prop_string(ctx, -2, "on");
    duk_push_c_function(ctx, jsHttpGet, 2);                duk_put_prop_string(ctx, -2, "get");
    duk_push_c_function(ctx, jsHttpPost, 2);               duk_put_prop_string(ctx, -2, "post");
    duk_push_c_function(ctx, jsHttpPut, 2);                duk_put_prop_string(ctx, -2, "put");
    duk_push_c_function(ctx, jsHttpDel, 2);                duk_put_prop_string(ctx, -2, "delete");
    duk_push_c_function(ctx, jsHttpDel, 2);                duk_put_prop_string(ctx, -2, "del");
    duk_push_c_function(ctx, jsHttpPatch, 2);              duk_put_prop_string(ctx, -2, "patch");
    duk_push_c_function(ctx, jsHttpOptions, 2);            duk_put_prop_string(ctx, -2, "options");
    duk_push_c_function(ctx, jsHttpUse, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "use");
    duk_push_c_function(ctx, jsHttpNotFound, 1);           duk_put_prop_string(ctx, -2, "notFound");
    duk_push_c_function(ctx, jsHttpServeStatic, 2);        duk_put_prop_string(ctx, -2, "serveStatic");
    duk_push_c_function(ctx, jsHttpSimReq, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "_simulateRequest");
}

void resetKryonSubsystems() {
    cleanupWebNet();
    gGps = SimGpsState{};
    gBle = SimBleState{};
    gWifi = SimWifiState{};
#ifdef __EMSCRIPTEN__
    gWifi.connected = true;
    gWifi.hasInternet = true;
    gWifi.ssid = "KryonWeb-Net";
    gWifi.ip = "192.168.1.42";
#endif
    gHttp = SimHttpState{};
    gLocalAi = SimLocalAiState{};
    gIpcInbox.clear();
    gInTick = false;
    g3dDirectDraw = false;
    gNextNotifId = 1;
    gSpeakerMuted = false;
}

void tickKryonSubsystems(duk_context* ctx) {
    if (!ctx || !gSim || gInTick) return;
    gInTick = true;
    Uint32 now = SDL_GetTicks();

    if (gGps.running && !gGps.watchIds.empty()) {
        Uint32 intervalMs = static_cast<Uint32>(1000 / std::max(1, gGps.rateHz));
        if (now - gGps.lastWatchTickMs >= intervalMs) {
            gGps.lastWatchTickMs = now;
            duk_push_global_stash(ctx);
            if (duk_get_prop_string(ctx, -1, "__gps_watches")) {
                for (int id : gGps.watchIds) {
                    if (duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(id)) && duk_is_function(ctx, -1)) {
                        pushGpsLocationObj(ctx);
                        if (duk_pcall(ctx, 1) != 0) {
                            gSim->log(std::string("[GPS watch error] ") + duk_safe_to_string(ctx, -1));
                        }
                    }
                    duk_pop(ctx);
                }
            }
            duk_pop_2(ctx);
        }
    }

    if (gBle.scanning && now - gBle.lastScanTickMs >= 1000) {
        gBle.lastScanTickMs = now;
        duk_push_global_stash(ctx);
        if (duk_get_prop_string(ctx, -1, "__ble_scan_cb") && duk_is_function(ctx, -1)) {
            pushMockBleDevices(ctx);
            if (duk_pcall(ctx, 1) != 0) duk_pop(ctx);
            else duk_pop(ctx);
        } else {
            duk_pop(ctx);
        }
        duk_pop(ctx);

        duk_push_global_stash(ctx);
        if (duk_get_prop_string(ctx, -1, "__ble_discover_cb") && duk_is_function(ctx, -1)) {
            pushMockBleDevices(ctx);
            duk_size_t dn = duk_get_length(ctx, -1);
            for (duk_size_t i = 0; i < dn; ++i) {
                duk_dup(ctx, -2);
                duk_get_prop_index(ctx, -2, static_cast<duk_uarridx_t>(i));
                if (duk_pcall(ctx, 1) != 0) duk_pop(ctx); else duk_pop(ctx);
            }
            duk_pop(ctx);
        }
        duk_pop_2(ctx);
    }

   #ifdef __EMSCRIPTEN__
    pollKryonWebSockets(ctx);
 #else
    duk_push_global_stash(ctx);
    if (duk_get_prop_string(ctx, -1, "__ws_list") && duk_is_array(ctx, -1)) {
        duk_size_t len = duk_get_length(ctx, -1);
        for (duk_size_t i = 0; i < len; ++i) {
            if (duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(i)) && duk_is_object(ctx, -1)) {
                duk_get_prop_string(ctx, -1, "readyState");
                int st = duk_get_int_default(ctx, -1, 3);
                duk_pop(ctx);
                if (st == 0) {
                    duk_push_int(ctx, 3);
                    duk_put_prop_string(ctx, -2, "readyState");
                    if (duk_get_prop_string(ctx, -1, "onerror") && duk_is_function(ctx, -1)) {
                        duk_dup(ctx, -2);
                        duk_push_object(ctx);
                        duk_push_string(ctx, "Offline simulator");
                        duk_put_prop_string(ctx, -2, "message");
                        if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx);
                        else duk_pop(ctx);
                    } else {
                        duk_pop(ctx);
                    }
                    if (duk_get_prop_string(ctx, -1, "onclose") && duk_is_function(ctx, -1)) {
                        duk_dup(ctx, -2);
                        duk_push_object(ctx);
                        duk_push_int(ctx, 1006);
                        duk_put_prop_string(ctx, -2, "code");
                        duk_push_string(ctx, "Offline simulator");
                        duk_put_prop_string(ctx, -2, "reason");
                        duk_push_boolean(ctx, 0);
                        duk_put_prop_string(ctx, -2, "wasClean");
                        if (duk_pcall_method(ctx, 1) != 0) duk_pop(ctx);
                        else duk_pop(ctx);
                    } else {
                        duk_pop(ctx);
                    }
                }
            }
            duk_pop(ctx);
        }
    }
    duk_pop_2(ctx);
 #endif

    while (!gIpcInbox.empty()) {
        SimIpcMsg msg = gIpcInbox.front();
        gIpcInbox.pop_front();
        duk_push_global_stash(ctx);
        if (duk_get_prop_string(ctx, -1, "__ipc_cbs") && duk_is_array(ctx, -1)) {
            duk_size_t n = duk_get_length(ctx, -1);
            for (duk_size_t i = 0; i < n; ++i) {
                if (duk_get_prop_index(ctx, -1, static_cast<duk_uarridx_t>(i)) && duk_is_function(ctx, -1)) {
                    duk_push_string(ctx, msg.from.c_str());
                    duk_push_string(ctx, msg.action.c_str());
                    duk_push_string(ctx, msg.jsonPayload.c_str());
                    if (duk_peval_string(ctx, "(function(s){ try { return JSON.parse(s); } catch(e) { return s; } })") == 0) {
                        duk_insert(ctx, -2);
                        if (duk_pcall(ctx, 1) != 0) { duk_pop(ctx); duk_push_string(ctx, msg.jsonPayload.c_str()); }
                    } else {
                        duk_pop(ctx);
                    }
                    if (duk_pcall(ctx, 3) != 0) duk_pop(ctx); else duk_pop(ctx);
                } else {
                    duk_pop(ctx);
                }
            }
        }
        duk_pop_2(ctx);
    }
    gInTick = false;
}

// jsRequire: ফোল্ডারে থাকা অতিরিক্ত .js ফাইল (e.g. require("./utils")) লোড করার জন্য
duk_ret_t jsRequire(duk_context* ctx) {
    const char* rawId = duk_safe_to_string(ctx, 0);
    std::string id = rawId ? rawId : "";
    std::replace(id.begin(), id.end(), '\\', '/');
    if (id.rfind("./", 0) == 0) id = id.substr(2);

    std::vector<std::string> candidates = { id };
    if (id.size() < 3 || id.substr(id.size() - 3) != ".js") {
        candidates.push_back(id + ".js");
        candidates.push_back(id + "/index.js");
    }

    fs::path foundHost;
    std::string foundVfs;
    std::error_code ec;
    for (const auto& cand : candidates) {
        fs::path h; std::string drv;
        if (resolveVfsPath(cand, h, drv) && fs::is_regular_file(h, ec)) {
            foundHost = h;
            std::string p = cand;
            if (p.rfind("/local/", 0) != 0 && p.rfind("/sd/", 0) != 0) {
                if (!p.empty() && p[0] == '/') p.erase(p.begin());
                foundVfs = drv + "/" + p;
            } else {
                foundVfs = p;
            }
            break;
        }
    }

    if (foundHost.empty()) {
        duk_error(ctx, DUK_ERR_ERROR, "Cannot find module '%s'", id.c_str());
        return 0;
    }

    duk_push_global_stash(ctx);
    if (!duk_get_prop_string(ctx, -1, "__require_cache")) {
        duk_pop(ctx);
        duk_push_object(ctx);
        duk_dup(ctx, -1);
        duk_put_prop_string(ctx, -3, "__require_cache");
    }
    if (duk_get_prop_string(ctx, -1, foundVfs.c_str()) && duk_is_object(ctx, -1)) {
        duk_get_prop_string(ctx, -1, "exports");
        duk_remove(ctx, -2);
        duk_remove(ctx, -2);
        duk_remove(ctx, -2);
        return 1;
    }
    duk_pop(ctx);

    std::ifstream mf(foundHost, std::ios::binary);
    if (!mf) {
        duk_pop_2(ctx);
        duk_error(ctx, DUK_ERR_ERROR, "Cannot open module '%s'", foundVfs.c_str());
        return 0;
    }
    std::ostringstream ss;
    ss << mf.rdbuf();

    duk_push_object(ctx);
    duk_push_object(ctx);
    duk_put_prop_string(ctx, -2, "exports");
    duk_dup(ctx, -1);
    duk_put_prop_string(ctx, -3, foundVfs.c_str());

    std::string wrapped = "(function(exports, require, module, __filename, __dirname){\n" + ss.str() + "\n})";
    if (duk_peval_lstring(ctx, wrapped.data(), wrapped.size()) != 0) {
        duk_del_prop_string(ctx, -3, foundVfs.c_str());
        duk_throw(ctx);
        return 0;
    }

    duk_get_prop_string(ctx, -2, "exports");
    duk_get_global_string(ctx, "require");
    duk_dup(ctx, -4);
    duk_push_string(ctx, foundVfs.c_str());
    size_t sl = foundVfs.find_last_of('/');
    std::string dirName = (sl != std::string::npos && sl > 0) ? foundVfs.substr(0, sl) : "/local";
    duk_push_string(ctx, dirName.c_str());

    if (duk_pcall(ctx, 5) != 0) {
        duk_del_prop_string(ctx, -3, foundVfs.c_str());
        duk_throw(ctx);
        return 0;
    }

    duk_pop(ctx);
    duk_get_prop_string(ctx, -1, "exports");
    duk_remove(ctx, -2);
    duk_remove(ctx, -2);
    duk_remove(ctx, -2);
    return 1;
}

void registerKryonApis(duk_context* ctx) {
    ensureFsDirs();

 duk_peval_string(ctx,
        "if (typeof Promise === 'undefined') {"
        "  (function(g) {"
        "    function Promise(executor) {"
        "      var self = this;"
        "      self._state = 0; self._val = undefined; self._cbs = [];"
        "      function settle(st, v) {"
        "        if (self._state !== 0) return;"
        "        if (st === 1 && v && (typeof v === 'object' || typeof v === 'function') && typeof v.then === 'function') {"
        "          try { v.then(function(x){ settle(1, x); }, function(e){ settle(2, e); }); }"
        "          catch (err) { settle(2, err); }"
        "          return;"
        "        }"
        "        self._state = st; self._val = v;"
        "        for (var i = 0; i < self._cbs.length; i++) handle(self._cbs[i]);"
        "        self._cbs = [];"
        "      }"
        "      function handle(cb) {"
        "        if (self._state === 0) { self._cbs.push(cb); return; }"
        "        var fn = (self._state === 1) ? cb.ok : cb.err;"
        "        if (typeof fn !== 'function') { (self._state === 1 ? cb.res : cb.rej)(self._val); return; }"
        "        try { cb.res(fn(self._val)); } catch (e) { cb.rej(e); }"
        "      }"
        "      self.then = function(ok, err) {"
        "        return new Promise(function(res, rej) { handle({ ok: ok, err: err, res: res, rej: rej }); });"
        "      };"
        "      self['catch'] = function(err) { return self.then(null, err); };"
        "      try { executor(function(v){ settle(1, v); }, function(e){ settle(2, e); }); }"
        "      catch (ex) { settle(2, ex); }"
        "    }"
        "    Promise.resolve = function(v) { return new Promise(function(r){ r(v); }); };"
        "    Promise.reject = function(e) { return new Promise(function(_, rj){ rj(e); }); };"
        "    Promise.all = function(arr) {"
        "      return new Promise(function(res, rej) {"
        "        if (!arr || !arr.length) { res([]); return; }"
        "        var out = [], rem = arr.length;"
        "        for (var i = 0; i < arr.length; i++) (function(idx) {"
        "          Promise.resolve(arr[idx]).then(function(v) { out[idx] = v; if (--rem === 0) res(out); }, rej);"
        "        })(i);"
        "      });"
        "    };"
        "    g.Promise = Promise;"
        "  })(this);"
        "}"
    );
    duk_pop(ctx);

    // --- System ---
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);            duk_put_prop_string(ctx, -2, "print");
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);            duk_put_prop_string(ctx, -2, "println");
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);            duk_put_prop_string(ctx, -2, "log");
    duk_push_c_function(ctx, jsConsoleInfo, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "info");
    duk_push_c_function(ctx, jsConsoleWarn, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "warn");
    duk_push_c_function(ctx, jsConsoleError, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "error");
    duk_push_c_function(ctx, jsConsoleDebug, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "debug");
    duk_push_c_function(ctx, jsDelay, 1);                      duk_put_prop_string(ctx, -2, "delay");
    duk_push_c_function(ctx, jsDelayMicroseconds, 1);          duk_put_prop_string(ctx, -2, "delayMicroseconds");
    duk_push_c_function(ctx, jsExit, 0);                       duk_put_prop_string(ctx, -2, "exit");
    duk_push_c_function(ctx, jsSysRestart, 0);                 duk_put_prop_string(ctx, -2, "restart");
    duk_push_c_function(ctx, jsMillis, 0);                     duk_put_prop_string(ctx, -2, "millis");
    duk_push_c_function(ctx, jsMicros, 0);                     duk_put_prop_string(ctx, -2, "micros");
    duk_push_c_function(ctx, jsMillis, 0);                     duk_put_prop_string(ctx, -2, "uptime");
    duk_push_c_function(ctx, jsSysTemp, 0);                    duk_put_prop_string(ctx, -2, "getTemperature");
    duk_push_c_function(ctx, jsSysHasTemp, 0);                 duk_put_prop_string(ctx, -2, "hasTemperatureSensor");
    duk_push_c_function(ctx, jsSysGetInfo, 0);                 duk_put_prop_string(ctx, -2, "getInfo");
    duk_push_c_function(ctx, jsNetGetIP, 0);                   duk_put_prop_string(ctx, -2, "getIPAddress");
    duk_push_c_function(ctx, jsNetIsConn, 0);                  duk_put_prop_string(ctx, -2, "isWiFiActive");
    duk_push_c_function(ctx, jsSysGetTime, 0);                 duk_put_prop_string(ctx, -2, "getTime");
    duk_push_c_function(ctx, jsSysGetSeconds, 0);              duk_put_prop_string(ctx, -2, "getSeconds");
    duk_push_c_function(ctx, jsSysGetDate, 0);                 duk_put_prop_string(ctx, -2, "getDate");
    duk_push_c_function(ctx, jsSysGetYear, 0);                 duk_put_prop_string(ctx, -2, "getYear");
    duk_push_c_function(ctx, jsSysGetMonth, 0);                duk_put_prop_string(ctx, -2, "getMonth");
    duk_push_c_function(ctx, jsSysGetDay, 0);                  duk_put_prop_string(ctx, -2, "getDay");
    duk_push_c_function(ctx, jsSysGetTimezone, 0);             duk_put_prop_string(ctx, -2, "getTimezone");
    duk_push_c_function(ctx, jsSysVersion, 0);                 duk_put_prop_string(ctx, -2, "getOSVersion");
    duk_push_c_function(ctx, jsSysApiLevel, 0);                duk_put_prop_string(ctx, -2, "getAPILevel");
    duk_push_c_function(ctx, jsSysBoard, 0);                   duk_put_prop_string(ctx, -2, "getBoard");
    duk_push_c_function(ctx, jsSysGc, 0);                      duk_put_prop_string(ctx, -2, "gc");
    duk_push_c_function(ctx, jsSysRandom, DUK_VARARGS);        duk_put_prop_string(ctx, -2, "random");
    duk_push_c_function(ctx, jsFreeHeap, 0);                   duk_put_prop_string(ctx, -2, "getFreeHeap");
    duk_push_c_function(ctx, jsFreeHeap, 0);                   duk_put_prop_string(ctx, -2, "freeMemory");
    duk_push_c_function(ctx, jsIsRunning, 0);                  duk_put_prop_string(ctx, -2, "isRunning");
    duk_push_c_function(ctx, jsTouchRead, 0);                  duk_put_prop_string(ctx, -2, "getTouch");
    duk_push_c_function(ctx, jsTouchPressed, 0);               duk_put_prop_string(ctx, -2, "isTouched");
    duk_push_c_function(ctx, jsTouchX, 0);                     duk_put_prop_string(ctx, -2, "touchX");
    duk_push_c_function(ctx, jsTouchY, 0);                     duk_put_prop_string(ctx, -2, "touchY");
    duk_push_c_function(ctx, jsFsPickFile, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "pickFile");
    duk_push_c_function(ctx, jsFsPickDir, DUK_VARARGS);        duk_put_prop_string(ctx, -2, "pickDir");
    pushGraphicsMethods(ctx);
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "drawImage");
    duk_push_c_function(ctx, jsDrawBMP, DUK_VARARGS);          duk_put_prop_string(ctx, -2, "drawBMP");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "drawPNG");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "drawJPG");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS);      duk_put_prop_string(ctx, -2, "drawJPEG");
    duk_push_c_function(ctx, jsGetImageInfo, 1);               duk_put_prop_string(ctx, -2, "getImageInfo");
    pushColorConstants(ctx);
    pushGpioObject(ctx);           duk_put_prop_string(ctx, -2, "gpio");
    pushPwmObject(ctx);            duk_put_prop_string(ctx, -2, "pwm");
    pushI2cObject(ctx);            duk_put_prop_string(ctx, -2, "i2c");
    pushFastMathObject(ctx);       duk_put_prop_string(ctx, -2, "math");
    pushKryon3DObject(ctx);        duk_put_prop_string(ctx, -2, "graphics3d");
    pushCryptoObject(ctx);         duk_put_prop_string(ctx, -2, "crypto");
    pushNotifyFunctionObject(ctx); duk_put_prop_string(ctx, -2, "notify");
    pushIpcObject(ctx);            duk_put_prop_string(ctx, -2, "ipc");
    pushSpeakerObject(ctx);        duk_put_prop_string(ctx, -2, "speaker");
    pushAiObject(ctx);
    pushLocalAiMethodsOntoTop(ctx);
    duk_put_prop_string(ctx, -2, "ai");
    pushGpsObject(ctx);            duk_put_prop_string(ctx, -2, "gps");
    pushBluetoothObject(ctx);      duk_put_prop_string(ctx, -2, "bluetooth");
    pushNetworkObject(ctx);        duk_put_prop_string(ctx, -2, "network");
    pushLocalAiObject(ctx);        duk_put_prop_string(ctx, -2, "localAI");
    duk_put_global_string(ctx, "System");

    // --- Graphics / Display / Screen ---
    auto pushDisplayObj = [&](const char* globalName) {
        duk_push_object(ctx);
        pushGraphicsMethods(ctx);
        pushColorConstants(ctx);
        duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawImage");
        duk_push_c_function(ctx, jsDrawBMP, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "drawBMP");
        duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawPNG");
        duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawJPG");
        duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawJPEG");
        duk_push_c_function(ctx, jsGetImageInfo, 1);          duk_put_prop_string(ctx, -2, "getImageInfo");
        duk_put_global_string(ctx, globalName);
    };
    pushDisplayObj("Graphics");
    pushDisplayObj("Display");
    pushDisplayObj("Screen");

    // --- Global drawing & print aliases ---
    duk_push_global_object(ctx);
    pushGraphicsMethods(ctx);
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawImage");
    duk_push_c_function(ctx, jsDrawBMP, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "drawBMP");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawPNG");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawJPG");
    duk_push_c_function(ctx, jsDrawImageV3, DUK_VARARGS); duk_put_prop_string(ctx, -2, "drawJPEG");
    duk_push_c_function(ctx, jsGetImageInfo, 1);          duk_put_prop_string(ctx, -2, "getImageInfo");
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "print");
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);       duk_put_prop_string(ctx, -2, "println");
    duk_pop(ctx);

    // --- FS ---
    duk_push_object(ctx);
    duk_push_c_function(ctx, jsFsExists, 1);              duk_put_prop_string(ctx, -2, "exists");
    duk_push_c_function(ctx, jsFsReadFile, 1);            duk_put_prop_string(ctx, -2, "readFile");
    duk_push_c_function(ctx, jsFsReadFile, 1);            duk_put_prop_string(ctx, -2, "readTextFile");
    duk_push_c_function(ctx, jsFsWriteFile, 2);           duk_put_prop_string(ctx, -2, "writeFile");
    duk_push_c_function(ctx, jsFsWriteFile, 2);           duk_put_prop_string(ctx, -2, "writeTextFile");
    duk_push_c_function(ctx, jsFsAppendFile, 2);          duk_put_prop_string(ctx, -2, "appendFile");
    duk_push_c_function(ctx, jsFsAppendFile, 2);          duk_put_prop_string(ctx, -2, "appendTextFile");
    duk_push_c_function(ctx, jsFsDeleteFile, 1);          duk_put_prop_string(ctx, -2, "deleteFile");
    duk_push_c_function(ctx, jsFsRenameFile, 2);          duk_put_prop_string(ctx, -2, "renameFile");
    duk_push_c_function(ctx, jsFsCopyFile, 2);            duk_put_prop_string(ctx, -2, "copyFile");
    duk_push_c_function(ctx, jsFsGetFileSize, 1);         duk_put_prop_string(ctx, -2, "getFileSize");
    duk_push_c_function(ctx, jsFsIsDir, 1);               duk_put_prop_string(ctx, -2, "isDirectory");
    duk_push_c_function(ctx, jsFsIsFile, 1);              duk_put_prop_string(ctx, -2, "isFile");
    duk_push_c_function(ctx, jsFsGetFileMD5, 1);          duk_put_prop_string(ctx, -2, "getFileMD5");
    duk_push_c_function(ctx, jsFsMkdir, 1);               duk_put_prop_string(ctx, -2, "mkdir");
    duk_push_c_function(ctx, jsFsRmdir, DUK_VARARGS);     duk_put_prop_string(ctx, -2, "rmdir");
    duk_push_c_function(ctx, jsFsListDir, 1);             duk_put_prop_string(ctx, -2, "listDir");
    duk_push_c_function(ctx, jsFsReadChunk, DUK_VARARGS); duk_put_prop_string(ctx, -2, "readChunk");
    duk_push_c_function(ctx, jsFsReadBinary, 1);          duk_put_prop_string(ctx, -2, "readBinary");
    duk_push_c_function(ctx, jsFsReadBinary, 1);          duk_put_prop_string(ctx, -2, "readBytes");
    duk_push_c_function(ctx, jsFsWriteFile, 2);           duk_put_prop_string(ctx, -2, "writeBinary");
    duk_push_c_function(ctx, jsFsWriteFile, 2);           duk_put_prop_string(ctx, -2, "writeBytes");
    duk_push_c_function(ctx, jsFsStat, 1);                duk_put_prop_string(ctx, -2, "stat");
    duk_push_c_function(ctx, jsFsIsSDMounted, 0);         duk_put_prop_string(ctx, -2, "isSDMounted");
    duk_push_c_function(ctx, jsFsIsSDMounted, 0);         duk_put_prop_string(ctx, -2, "mountSD");
    duk_push_c_function(ctx, jsFsIsSDMounted, 0);         duk_put_prop_string(ctx, -2, "unmountSD");
    duk_push_c_function(ctx, jsFsFreeSpace, DUK_VARARGS); duk_put_prop_string(ctx, -2, "getFreeSpace");
    duk_push_c_function(ctx, jsFsTotalSpace, DUK_VARARGS);duk_put_prop_string(ctx, -2, "getTotalSpace");
    duk_push_c_function(ctx, jsFsUsedSpace, DUK_VARARGS); duk_put_prop_string(ctx, -2, "getUsedSpace");
    duk_push_c_function(ctx, jsFsPickFile, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "pick");
    duk_push_c_function(ctx, jsFsPickFile, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "pickFile");
    duk_push_c_function(ctx, jsFsPickDir, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "pickDir");
    duk_push_c_function(ctx, jsFsPickDir, DUK_VARARGS);   duk_put_prop_string(ctx, -2, "pickFolder");
    duk_push_c_function(ctx, jsFsPickDirWithResources, DUK_VARARGS); duk_put_prop_string(ctx, -2, "pickDirWithResources");
    duk_push_c_function(ctx, jsFsPickDirWithResources, DUK_VARARGS); duk_put_prop_string(ctx, -2, "pickFolderWithResources");
    duk_put_global_string(ctx, "FS");

    pushFastMathObject(ctx);       duk_put_global_string(ctx, "FastMath");
    pushKryon3DObject(ctx);        duk_put_global_string(ctx, "Kryon3D");
    pushCryptoObject(ctx);         duk_put_global_string(ctx, "Crypto");
    pushNotifyFunctionObject(ctx); duk_put_global_string(ctx, "Notification");
    pushIpcObject(ctx);            duk_put_global_string(ctx, "IPC");
    pushPwmObject(ctx);            duk_put_global_string(ctx, "PWM");
    pushI2cObject(ctx);            duk_put_global_string(ctx, "I2C");

    duk_push_object(ctx);
    pushAiObject(ctx);             duk_put_prop_string(ctx, -2, "ai");
    pushLocalAiObject(ctx);        duk_put_prop_string(ctx, -2, "localAI");
    duk_put_global_string(ctx, "Kryon");

    pushAiObject(ctx);
    pushLocalAiObject(ctx);        duk_put_prop_string(ctx, -2, "local");
    duk_put_global_string(ctx, "AI");
    pushLocalAiObject(ctx);        duk_put_global_string(ctx, "LocalAI");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsTouchRead, 0);    duk_put_prop_string(ctx, -2, "read");
    duk_push_c_function(ctx, jsTouchRead, 0);    duk_put_prop_string(ctx, -2, "getTouch");
    duk_push_c_function(ctx, jsTouchPressed, 0); duk_put_prop_string(ctx, -2, "isTouched");
    duk_push_c_function(ctx, jsTouchX, 0);       duk_put_prop_string(ctx, -2, "getX");
    duk_push_c_function(ctx, jsTouchY, 0);       duk_put_prop_string(ctx, -2, "getY");
    duk_put_global_string(ctx, "Touch");

    // --- Keyboard ---
    auto pushKeyboardObj = [&]() {
        duk_push_object(ctx);
        duk_push_c_function(ctx, jsKeyAvailable, 0);      duk_put_prop_string(ctx, -2, "available");
        duk_push_c_function(ctx, jsKeyAvailable, 0);      duk_put_prop_string(ctx, -2, "hasKey");
        duk_push_c_function(ctx, jsKeyAvailable, 0);      duk_put_prop_string(ctx, -2, "isPressed");
        duk_push_c_function(ctx, jsKeyRead, 0);           duk_put_prop_string(ctx, -2, "read");
        duk_push_c_function(ctx, jsKeyGetChar, 0);        duk_put_prop_string(ctx, -2, "getKey");
        duk_push_c_function(ctx, jsKeyGetEvent, 0);       duk_put_prop_string(ctx, -2, "getEvent");
        duk_push_c_function(ctx, jsKeyGetModifiers, 0);   duk_put_prop_string(ctx, -2, "getModifiers");
        duk_push_c_function(ctx, jsKeyGetChar, 0);        duk_put_prop_string(ctx, -2, "readChar");
        duk_push_c_function(ctx, jsKeyClear, 0);          duk_put_prop_string(ctx, -2, "clear");
        duk_push_c_function(ctx, jsKeySetBl, 1);          duk_put_prop_string(ctx, -2, "setBacklight");
        duk_push_c_function(ctx, jsKeyGetBl, 0);          duk_put_prop_string(ctx, -2, "getBacklight");
        duk_push_c_function(ctx, jsKeySetBl, 1);          duk_put_prop_string(ctx, -2, "setBacklightLevel");
        duk_push_c_function(ctx, jsKeyGetBl, 0);          duk_put_prop_string(ctx, -2, "getBacklightLevel");
        duk_push_c_function(ctx, jsUiPrompt, DUK_VARARGS);duk_put_prop_string(ctx, -2, "prompt");
        duk_push_c_function(ctx, jsUiPrompt, DUK_VARARGS);duk_put_prop_string(ctx, -2, "input");
        duk_push_c_function(ctx, jsKeyIsPressed, DUK_VARARGS); duk_put_prop_string(ctx, -2, "isPressed");
    };
    pushKeyboardObj(); duk_put_global_string(ctx, "Keyboard");

    // --- Trackball ---
    auto pushTrackballObj = [&]() {
        duk_push_object(ctx);
        duk_push_c_function(ctx, jsTrackballRead, 0);    duk_put_prop_string(ctx, -2, "read");
        duk_push_c_function(ctx, jsTrackballRead, 0);    duk_put_prop_string(ctx, -2, "getState");
        duk_push_c_function(ctx, jsTrackballDelta, 0);   duk_put_prop_string(ctx, -2, "getDelta");
        duk_push_c_function(ctx, jsTrackballClicked, 0); duk_put_prop_string(ctx, -2, "isClicked");
        duk_push_c_function(ctx, jsTrackballClicked, 0); duk_put_prop_string(ctx, -2, "isPressed");
        duk_push_c_function(ctx, jsTrackballRaw, 0);     duk_put_prop_string(ctx, -2, "getRawCounts");
        duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
            (void)c;
            if (gSim) gSim->trackball = TrackballState{};
            return 0;
        }, 0); duk_put_prop_string(ctx, -2, "reset");
    };
    pushTrackballObj(); duk_put_global_string(ctx, "Trackball");

    // --- Device ---
    auto pushDeviceObj = [&]() {
        duk_push_object(ctx);
        duk_push_c_function(ctx, jsSysBoard, 0);              duk_put_prop_string(ctx, -2, "getName");
        duk_push_c_function(ctx, jsDeviceName, 0);            duk_put_prop_string(ctx, -2, "getBoardName");
        duk_push_c_function(ctx, jsDeviceChip, 0);            duk_put_prop_string(ctx, -2, "getChipModel");
        duk_push_c_function(ctx, jsDeviceBattery, 0);         duk_put_prop_string(ctx, -2, "getBatteryLevel");
        duk_push_c_function(ctx, jsDeviceBattery, 0);         duk_put_prop_string(ctx, -2, "getBatteryPercent");
        duk_push_c_function(ctx, jsDevVoltage, 0);            duk_put_prop_string(ctx, -2, "getBatteryVoltage");
        duk_push_c_function(ctx, jsDeviceCharging, 0);        duk_put_prop_string(ctx, -2, "isCharging");
        duk_push_c_function(ctx, jsDevZero, 0);               duk_put_prop_string(ctx, -2, "getChargeTimeRemaining");
        duk_push_c_function(ctx, jsDevDischargeMin, 0);       duk_put_prop_string(ctx, -2, "getDischargeTimeRemaining");
        duk_push_c_function(ctx, jsDeviceGetBrightness, 0);   duk_put_prop_string(ctx, -2, "getBrightness");
        duk_push_c_function(ctx, jsDeviceSetBrightness, 1);   duk_put_prop_string(ctx, -2, "setBrightness");
        duk_push_c_function(ctx, jsWidth, 0);                 duk_put_prop_string(ctx, -2, "getScreenWidth");
        duk_push_c_function(ctx, jsHeight, 0);                duk_put_prop_string(ctx, -2, "getScreenHeight");
        duk_push_c_function(ctx, jsSysVersion, 0);            duk_put_prop_string(ctx, -2, "getOSVersion");
        duk_push_c_function(ctx, jsSysApiLevel, 0);           duk_put_prop_string(ctx, -2, "getAPILevel");
        duk_push_c_function(ctx, jsFreeHeap, 0);              duk_put_prop_string(ctx, -2, "getFreeHeap");
        duk_push_c_function(ctx, jsDevTotalHeap, 0);          duk_put_prop_string(ctx, -2, "getTotalHeap");
        duk_push_c_function(ctx, jsDevFreePsram, 0);          duk_put_prop_string(ctx, -2, "getFreePSRAM");
        duk_push_c_function(ctx, jsDevTotalPsram, 0);         duk_put_prop_string(ctx, -2, "getTotalPSRAM");
        duk_push_c_function(ctx, jsDevCpuFreq, 0);            duk_put_prop_string(ctx, -2, "getCPUFreq");
        duk_push_c_function(ctx, jsDevMac, 0);                duk_put_prop_string(ctx, -2, "getMacAddress");
        duk_push_c_function(ctx, jsDisplayGetOrientation, 0); duk_put_prop_string(ctx, -2, "getOrientation");
        duk_push_c_function(ctx, jsDisplayGetRotation, 0);    duk_put_prop_string(ctx, -2, "getRotation");
        duk_push_c_function(ctx, jsDevHasKbd, 0);             duk_put_prop_string(ctx, -2, "hasKeyboard");
        duk_push_c_function(ctx, jsDevHasTrackball, 0);       duk_put_prop_string(ctx, -2, "hasTrackball");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasBattery");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasTouch");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasGPS");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasBluetooth");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasSpeaker");
        duk_push_c_function(ctx, jsDevBoolTrue, 0);           duk_put_prop_string(ctx, -2, "hasSD");
    };
    pushDeviceObj(); duk_put_global_string(ctx, "Device");

    // --- System.keyboard / System.trackball / System.device ---
    duk_get_global_string(ctx, "System");
    pushKeyboardObj();  duk_put_prop_string(ctx, -2, "keyboard");
    pushTrackballObj(); duk_put_prop_string(ctx, -2, "trackball");
    pushDeviceObj();    duk_put_prop_string(ctx, -2, "device");
    duk_pop(ctx);

    pushSpeakerObject(ctx); duk_put_global_string(ctx, "Speaker");
    pushSpeakerObject(ctx); duk_put_global_string(ctx, "Audio");

    duk_push_object(ctx);
    duk_push_c_function(ctx, jsPrint, DUK_VARARGS);        duk_put_prop_string(ctx, -2, "log");
    duk_push_c_function(ctx, jsConsoleInfo, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "info");
    duk_push_c_function(ctx, jsConsoleWarn, DUK_VARARGS);  duk_put_prop_string(ctx, -2, "warn");
    duk_push_c_function(ctx, jsConsoleError, DUK_VARARGS); duk_put_prop_string(ctx, -2, "error");
    duk_push_c_function(ctx, jsConsoleDebug, DUK_VARARGS); duk_put_prop_string(ctx, -2, "debug");
    duk_put_global_string(ctx, "console");

    pushNetworkObject(ctx);   duk_put_global_string(ctx, "Network");
    pushBluetoothObject(ctx); duk_put_global_string(ctx, "Bluetooth");
    pushGpsObject(ctx);       duk_put_global_string(ctx, "GPS");

    duk_push_c_function(ctx, jsWsCtor, DUK_VARARGS);
    duk_push_int(ctx, 0); duk_put_prop_string(ctx, -2, "CONNECTING");
    duk_push_int(ctx, 1); duk_put_prop_string(ctx, -2, "OPEN");
    duk_push_int(ctx, 2); duk_put_prop_string(ctx, -2, "CLOSING");
    duk_push_int(ctx, 3); duk_put_prop_string(ctx, -2, "CLOSED");
    duk_put_global_string(ctx, "WebSocket");

    duk_push_c_function(ctx, [](duk_context* c) -> duk_ret_t {
        if (!duk_is_constructor_call(c)) return DUK_RET_TYPE_ERROR;
        duk_push_this(c);
        pushHttpServerMethods(c);
        return 0;
    }, 0);
    pushHttpServerMethods(ctx);
    duk_put_global_string(ctx, "HttpServer");

    duk_push_c_function(ctx, jsUiPrompt, DUK_VARARGS);
    duk_put_global_string(ctx, "prompt");
    duk_push_c_function(ctx, jsRequire, 1);
    duk_put_global_string(ctx, "require");
}


static void tryLoadManifest(const fs::path& manifestPath, std::string& outName, std::string& outVer) {
    std::ifstream mf(manifestPath, std::ios::binary);
    if (!mf) return;
    std::ostringstream ss; ss << mf.rdbuf();
    std::string json = ss.str();

    duk_context* tmp = duk_create_heap_default();
    if (!tmp) return;
    if (duk_peval_string(tmp, "(function(s){ try { return JSON.parse(s); } catch(e) { return null; } })") == 0) {
        duk_push_string(tmp, json.c_str());
        if (duk_pcall(tmp, 1) == 0 && duk_is_object(tmp, -1)) {
            duk_get_prop_string(tmp, -1, "name");
            if (duk_is_string(tmp, -1)) outName = duk_to_string(tmp, -1);
            duk_pop(tmp);
            duk_get_prop_string(tmp, -1, "version");
            if (duk_is_string(tmp, -1)) outVer = duk_to_string(tmp, -1);
            duk_pop(tmp);
        }
    }
    duk_destroy_heap(tmp);
}


static size_t stageAppResources(const fs::path& appDir, const std::string& fsRoot) {
    std::error_code ec;
    if (appDir.empty() || !fs::is_directory(appDir, ec)) return 0;

    fs::path localRoot = fs::absolute(fs::path(fsRoot) / "local").lexically_normal();
    fs::path sdRoot    = fs::absolute(fs::path(fsRoot) / "sd").lexically_normal();
    fs::path fsAbsRoot = fs::absolute(fs::path(fsRoot)).lexically_normal();
    fs::create_directories(localRoot, ec);

    fs::path canonApp    = fs::weakly_canonical(appDir, ec);
    fs::path canonLocal  = fs::weakly_canonical(localRoot, ec);
    fs::path canonSd     = fs::weakly_canonical(sdRoot, ec);
    fs::path canonFsRoot = fs::weakly_canonical(fsAbsRoot, ec);
    if (canonApp == canonLocal || canonApp == canonSd) return 0;

    size_t count = 0;
    for (auto it = fs::recursive_directory_iterator(
             appDir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) continue;
        std::string fname = it->path().filename().string();
        if (it->is_directory(ec)) {
            fs::path canonCur = fs::weakly_canonical(it->path(), ec);
            if (fname == ".git" || fname == "node_modules" || canonCur == canonFsRoot) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        fs::path rel = fs::relative(it->path(), appDir, ec);
        if (ec || rel.empty()) continue;
        fs::path dst = localRoot / rel;
        fs::create_directories(dst.parent_path(), ec);
        if (fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, ec)) {
            ++count;
        }
    }
    return count;
}

bool Simulator::runApp(const std::string& path) {
    currentAppPath = path;
    appName.clear();
    appVersion.clear();

   // Replace the path-resolution block at the top of Simulator::runApp(...)
    fs::path inputPath(path);
    fs::path scriptPath = inputPath;
    fs::path appDir;
    std::error_code ec;
    if (fs::is_directory(inputPath, ec)) {
        appDir = inputPath;
        tryLoadManifest(appDir / "app.json", appName, appVersion);
        scriptPath = appDir / "main.js";
    } else if (inputPath.filename() == "app.json") {
        appDir = inputPath.parent_path();
        tryLoadManifest(inputPath, appName, appVersion);
        scriptPath = appDir / "main.js";
    } else {
        fs::path parent = inputPath.parent_path();
        if (!parent.empty()) {
            appDir = parent;
            if (fs::exists(appDir / "app.json", ec)) {
                tryLoadManifest(appDir / "app.json", appName, appVersion);
            }
        }
    }

    size_t stagedCount = stageAppResources(appDir, fsRoot);
    if (stagedCount > 0) {
        log("Staged " + std::to_string(stagedCount) + " resource(s) to /local");
    }



    std::ifstream f(scriptPath, std::ios::binary);
    if (!f) {
        status = "Cannot open app: " + scriptPath.string();
        log(status);
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();

    if (ctx) { duk_destroy_heap(ctx); ctx = nullptr; }

    exitRequested = false;
    reloadRequested = false;
    abortTriggered = false;
    keyboardBacklight = 0;
    audioPlaying = false;
    audioStopMs = 0;
    currentAudioFile.clear();
    resetKryonSubsystems();
    texts.clear();
    notifications.clear();
    keyQueue.clear();
    gpioPins.clear();
    trackball = TrackballState{};
    spriteBuffer.clear();
    spriteWidth = 0;
    spriteHeight = 0;
    spriteBound = false;
    r3d = Render3DState{};
    r3d.vpW = logicalWidth;
    r3d.vpH = logicalHeight;

    background = SDL_Color{0, 0, 0, 255};
    textColor = SDL_Color{255, 255, 255, 255};
    fgColorARGB = 0xFFFFFFFFu;
    bgColorARGB = 0xFF000000u;
    textHasBg = false;
    textSize = 1;

    ensureBuffers();
    fbFill(frameBuffer, logicalWidth, logicalHeight, 0xFF000000u);
    fbFill(frameBuffer3D, logicalWidth, logicalHeight, 0xFF000000u);

    ctx = duk_create_heap_default();
    if (!ctx) {
        status = "Duktape heap creation failed";
        log(status);
        return false;
    }
    registerKryonApis(ctx);

    std::string label = !appName.empty() ? appName : scriptPath.filename().string();
    status = "Running: " + label;
    log("Launching " + scriptPath.string());

  
if (duk_peval_string(ctx, ss.str().c_str()) != 0) {
        std::string errStr;
        if (duk_is_object(ctx, -1)) {
            duk_get_prop_string(ctx, -1, "stack");
            if (duk_is_string(ctx, -1)) {
                const char* st = duk_get_string(ctx, -1);
                if (st) errStr = st;
            }
            duk_pop(ctx);
        }
        if (errStr.empty()) {
            const char* err = duk_safe_to_string(ctx, -1);
            errStr = err ? err : "unknown";
        }
        duk_pop(ctx);
        if (errStr == ABORT_TOKEN) {
            if (exitRequested) {
                status = "Exited: " + label + " (F5 to restart)";
                log(status);
            }
            return true;
        }
        status = "JS ERROR: " + errStr;
        log(status);
        return false;
    }
    duk_pop(ctx);
    if (!exitRequested) {
        status = "Done: " + label + " (F5 reload)";
    }
    log("Finished executing: " + label);
    return true;
}

void Simulator::log(const std::string& message) {
    std::cout << message << std::endl;
    logLines.push_back(message);
    while (logLines.size() > 18) logLines.pop_front();
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.onKryonLog) window.onKryonLog(UTF8ToString($0)); }, message.c_str());
#endif
}

void Simulator::pushNotification(const std::string& msg, const std::string& type, int durationMs) {
    ToastNotification n;
    n.message = msg;
    n.type = type;
    n.startMs = SDL_GetTicks();
    n.durationMs = static_cast<Uint32>(std::max(300, durationMs));
    notifications.push_back(std::move(n));
    log("[NOTIFY:" + type + "] " + msg);
}