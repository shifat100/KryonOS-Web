#pragma once

#include <SDL.h>
#include <duktape.h>

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

struct DrawText {
    std::string value;
    int x = 0;
    int y = 0;
    int scale = 1;
    SDL_Color color{255, 255, 255, 255};
};

struct GpioPinState {
    int mode = 0;       // 0=INPUT, 1=OUTPUT, 2=INPUT_PULLUP
    int digitalVal = 0; // 0 or 1
    int analogVal = 0;  // 0..4095
    int pwmFreq = 0;
    int pwmDuty = 0;
};

struct ToastNotification {
    std::string message;
    std::string type; // info, warning, error, success
    Uint32 startMs = 0;
    Uint32 durationMs = 2500;
};

struct KeyEvent {
    int code = 0;
    char ch = 0;
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
};

struct TrackballState {
    int dx = 0;
    int dy = 0;
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool clicked = false;
};

struct Render3DState {
    bool active = false;
    int vpX = 0;
    int vpY = 0;
    int vpW = 240;
    int vpH = 320;
    float camX = 0.0f, camY = 0.0f, camZ = -5.0f;
    float tgtX = 0.0f, tgtY = 0.0f, tgtZ = 0.0f;
    float fov = 60.0f;
    float lightX = 0.4f, lightY = -0.8f, lightZ = -0.5f;
    float ambient = 0.25f;
    bool fogEnabled = false;
    uint32_t fogColor = 0xFF000000u;
    float fogNear = 2.0f;
    float fogFar = 20.0f;
    float diffuse = 1.0f;
};

struct Simulator {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* screen = nullptr;
    duk_context* ctx = nullptr;

    int logicalWidth = 240;
    int logicalHeight = 320;

    std::string status = "Ready";
    std::string currentAppPath;
    std::string appName;
    std::string appVersion;
    std::string fsRoot = "sim_fs";
    std::string launchArgsJson = "{}";

    SDL_Color background{0, 0, 0, 255};
    SDL_Color textColor{255, 255, 255, 255};
    uint32_t fgColorARGB = 0xFFFFFFFFu;
    uint32_t bgColorARGB = 0xFF000000u;
    bool textHasBg = false;
    int textSize = 1;

    // Legacy compatibility + framebuffer/double-buffer/sprite targets
    std::vector<DrawText> texts;
    std::vector<uint32_t> frameBuffer;
    std::vector<uint32_t> frameBuffer3D;
    std::vector<float> zBuffer;
    std::vector<uint32_t> spriteBuffer;
    int spriteWidth = 0;
    int spriteHeight = 0;
    bool spriteBound = false;

    Render3DState r3d;

    // Input & simulated hardware state
    bool touchPressed = false;
    int touchX = 0;
    int touchY = 0;
    SDL_Rect lastDeviceRect{0, 0, 240, 320};

    std::deque<KeyEvent> keyQueue;
    TrackballState trackball;
    std::map<int, GpioPinState> gpioPins;
    std::deque<ToastNotification> notifications;
    std::deque<std::string> logLines;

    int brightness = 255;
    int volume = 80;
    bool quitRequested = false;
    bool reloadRequested = false;
    bool exitRequested = false;

    bool init();
    void resizeScreen(int w, int h);
    void ensureBuffers();
    std::vector<uint32_t>& activeBuffer(int& outW, int& outH);
    void pumpEvents();
    void render();
    void shutdown();
    bool runApp(const std::string& path);
    void log(const std::string& message);
    void pushNotification(const std::string& msg, const std::string& type = "info", int durationMs = 2500);


int rotation = 0;
std::string boardProfile = "ESP32-S3 / CYD";
int keyboardBacklight = 0;
bool audioPlaying = false;
Uint32 audioStopMs = 0;
std::string currentAudioFile;
bool abortTriggered = false;
};

extern Simulator* gSim;

void registerKryonApis(duk_context* ctx);

// Color & UI text rendering (SDL_Renderer + framebuffer)
uint32_t decodeKryonColor(uint32_t c);

void drawBitmapText(SDL_Renderer* renderer, const DrawText& t, float sx, float sy, bool scalePos = true);
bool fbDrawPNGFile(std::vector<uint32_t>& dst, int dw, int dh,
                   const std::string& hostPath, int x, int y, int downscale, std::string& errOut);
bool fbDrawImageFile(std::vector<uint32_t>& dst, int dw, int dh,
                     const std::string& hostPath, int x, int y, int downscale, std::string& errOut);
void r3dDrawBox(Simulator& sim, float cx, float cy, float cz,
                float sx, float sy, float sz,
                float rx, float ry, float rz, uint32_t argb, bool filled);
void resetKryonSubsystems();
void tickKryonSubsystems(duk_context* ctx);

// 2D Framebuffer rasterizer
void fbSetPixel(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, uint32_t argb);
void fbFill(std::vector<uint32_t>& buf, int bw, int bh, uint32_t argb);
void fbDrawLine(std::vector<uint32_t>& buf, int bw, int bh, int x0, int y0, int x1, int y1, uint32_t argb);
void fbDrawRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, uint32_t argb);
void fbFillRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, uint32_t argb);
void fbDrawRoundRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, int r, uint32_t argb);
void fbFillRoundRect(std::vector<uint32_t>& buf, int bw, int bh, int x, int y, int w, int h, int r, uint32_t argb);
void fbDrawCircle(std::vector<uint32_t>& buf, int bw, int bh, int cx, int cy, int r, uint32_t argb);
void fbFillCircle(std::vector<uint32_t>& buf, int bw, int bh, int cx, int cy, int r, uint32_t argb);
void fbDrawTriangle(std::vector<uint32_t>& buf, int bw, int bh, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb);
void fbFillTriangle(std::vector<uint32_t>& buf, int bw, int bh, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb);
void fbDrawString(std::vector<uint32_t>& buf, int bw, int bh, const std::string& text, int x, int y, int scale, uint32_t fg, uint32_t bg, bool useBg);
int fbTextWidth(const std::string& text, int scale);
int fbTextHeight(int scale);
void fbBlitSprite(std::vector<uint32_t>& dst, int dw, int dh, const std::vector<uint32_t>& src, int sw, int sh, int dx, int dy, bool hasTransparent, uint32_t transparentArgb);

// Image helpers (BMP native decode + BMP/PNG/JPG header inspection)
bool fbDrawBMPFile(std::vector<uint32_t>& dst, int dw, int dh, const std::string& hostPath, int x, int y, std::string& errOut);
bool inspectImageFile(const std::string& hostPath, int& w, int& h, int& bpp, std::string& fmt, bool& hasAlpha);

// Kryon3D software rasterizer
void r3dClear(Simulator& sim, uint32_t argb);
void r3dDrawLine(Simulator& sim, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t argb);
void r3dDrawTriangle(Simulator& sim, float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, uint32_t argb, bool filled);
void r3dDrawCube(Simulator& sim, float cx, float cy, float cz, float size, float rx, float ry, float rz, uint32_t argb, bool wireframe);
void r3dDrawBillboard(Simulator& sim, float x, float y, float z, float w, float h, uint32_t argb);