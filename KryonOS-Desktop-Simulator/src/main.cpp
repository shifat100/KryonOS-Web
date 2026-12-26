#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include "Simulator.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifndef __EMSCRIPTEN__
static std::string openNativeFolderDialog() {
#ifdef _WIN32
    const char* cmd =
        "powershell -NoProfile -STA -Command \""
        "Add-Type -AssemblyName System.Windows.Forms; "
        "$f = New-Object System.Windows.Forms.Form -Property @{TopMost=$true}; "
        "$d = New-Object System.Windows.Forms.FolderBrowserDialog; "
        "$d.Description = 'Select KryonOS App Folder (with all resources)'; "
        "$d.ShowNewFolderButton = $false; "
        "if ($d.ShowDialog($f) -eq [System.Windows.Forms.DialogResult]::OK) { "
        "Write-Output $d.SelectedPath }; "
        "$f.Dispose()\"";
    FILE* pipe = _popen(cmd, "r");
#elif defined(__APPLE__)
    const char* cmd =
        "osascript -e 'try' "
        "-e 'POSIX path of (choose folder with prompt \"Select KryonOS App Folder\")' "
        "-e 'end try' 2>/dev/null";
    FILE* pipe = popen(cmd, "r");
#else
    const char* cmd =
        "(zenity --file-selection --directory --title=\"Select KryonOS App Folder\" 2>/dev/null) "
        "|| (kdialog --getexistingdirectory . 2>/dev/null)";
    FILE* pipe = popen(cmd, "r");
#endif
    if (!pipe) return "";
    char buf[1024];
    std::string result;
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        result += buf;
    }
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
        result.pop_back();
    }
    return result;
}
#endif

bool Simulator::init() {
    SDL_SetMainReady();
#ifdef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, "#canvas");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return false;
    }
#ifdef __EMSCRIPTEN__
    window = SDL_CreateWindow("KryonOS Web Simulator",
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              560, 440, SDL_WINDOW_SHOWN);
#else
    window = SDL_CreateWindow("KryonOS Desktop Simulator",
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              980, 680,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
#endif
    if (!window) {
        std::cerr << SDL_GetError() << "\n";
        return false;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        std::cerr << SDL_GetError() << "\n";
        return false;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_StartTextInput();

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(fsRoot) / "local", ec);
    std::filesystem::create_directories(std::filesystem::path(fsRoot) / "sd", ec);

    ensureBuffers();
    return true;
}

void Simulator::ensureBuffers() {
    size_t sz = static_cast<size_t>(logicalWidth) * logicalHeight;
    if (frameBuffer.size() != sz) frameBuffer.assign(sz, 0xFF000000u);
    if (frameBuffer3D.size() != sz) frameBuffer3D.assign(sz, 0xFF000000u);
    if (zBuffer.size() != sz) zBuffer.assign(sz, 1e9f);
}

std::vector<uint32_t>& Simulator::activeBuffer(int& outW, int& outH) {
    ensureBuffers();
    if (spriteBound && !spriteBuffer.empty()) {
        outW = spriteWidth;
        outH = spriteHeight;
        return spriteBuffer;
    }
    if (r3d.active) {
        outW = logicalWidth;
        outH = logicalHeight;
        return frameBuffer3D;
    }
    outW = logicalWidth;
    outH = logicalHeight;
    return frameBuffer;
}

void Simulator::resizeScreen(int w, int h) {
    logicalWidth = std::clamp(w, 64, 1200);
    logicalHeight = std::clamp(h, 64, 1200);
    if (screen) {
        SDL_DestroyTexture(screen);
        screen = nullptr;
    }
    ensureBuffers();
    r3d.vpX = 0;
    r3d.vpY = 0;
    r3d.vpW = logicalWidth;
    r3d.vpH = logicalHeight;
}

void Simulator::pumpEvents() {
    if (audioPlaying && audioStopMs > 0 && SDL_GetTicks() >= audioStopMs) {
        audioPlaying = false;
        audioStopMs = 0;
    }

    int winW = 1, winH = 1, outW = 1, outH = 1;
#ifdef __EMSCRIPTEN__
    while (true) {
        int cmdType = EM_ASM_INT({
            if (!window.__kryonQueue || window.__kryonQueue.length === 0) return 0;
            var cmd = window.__kryonQueue[0];
            if (cmd.type === 'run') return 1;
            if (cmd.type === 'stop') { window.__kryonQueue.shift(); return 2; }
            if (cmd.type === 'reload') { window.__kryonQueue.shift(); return 3; }
            if (cmd.type === 'resize') return 4;
            if (cmd.type === 'runFolder') return 5;
            window.__kryonQueue.shift();
            return 0;
        });
        if (cmdType == 0) break;
        if (cmdType == 1) {
            char* codePtr = reinterpret_cast<char*>(EM_ASM_PTR({
                var cmd = window.__kryonQueue.shift();
                var s = (cmd && cmd.code) ? cmd.code : "";
                var len = lengthBytesUTF8(s) + 1;
                var ptr = _malloc(len);
                stringToUTF8(s, ptr, len);
                return ptr;
            }));
            if (codePtr) {
                std::filesystem::path liveDir = std::filesystem::path(fsRoot) / "local";
                std::error_code ec;
                std::filesystem::create_directories(liveDir, ec);
                std::filesystem::path livePath = liveDir / "__live_app.js";
                {
                    std::ofstream out(livePath, std::ios::binary | std::ios::trunc);
                    out << codePtr;
                }
                std::free(codePtr);
                currentAppPath = livePath.string();
                reloadRequested = true;
            }
        } else if (cmdType == 2) {
            exitRequested = true;
            status = "Stopped by user";
        } else if (cmdType == 3) {
            if (!currentAppPath.empty()) reloadRequested = true;
        } else if (cmdType == 4) {
            int nw = EM_ASM_INT({ return window.__kryonQueue[0].w || 240; });
            int nh = EM_ASM_INT({
                var cmd = window.__kryonQueue.shift();
                return (cmd && cmd.h) ? cmd.h : 320;
            });
            resizeScreen(nw, nh);
            if (!currentAppPath.empty()) reloadRequested = true;
        } else if (cmdType == 5) {
            char* entryPtr = reinterpret_cast<char*>(EM_ASM_PTR({
                var cmd = window.__kryonQueue[0];
                var s = (cmd && cmd.entry) ? String(cmd.entry) : 'main.js';
                var len = lengthBytesUTF8(s) + 1;
                var ptr = _malloc(len);
                stringToUTF8(s, ptr, len);
                return ptr;
            }));
            std::string entryRel = entryPtr ? entryPtr : "main.js";
            if (entryPtr) std::free(entryPtr);

           bool clearLocal = EM_ASM_INT({
    var cmd = window.__kryonQueue[0];
    return (cmd && cmd.clear) ? 1 : 0;
}) != 0;

            int fileCount = EM_ASM_INT({
                var cmd = window.__kryonQueue[0];
                return (cmd && Array.isArray(cmd.files)) ? cmd.files.length : 0;
            });

            std::filesystem::path liveDir = std::filesystem::path(fsRoot) / "local";
            std::error_code ec;
            if (clearLocal) {
    std::filesystem::remove_all(liveDir, ec);
    std::filesystem::create_directories(liveDir, ec);
}
            std::filesystem::create_directories(liveDir, ec);

            auto sanitizeRel = [](const std::string& raw) {
                std::filesystem::path out;
                size_t start = 0;
                while (start < raw.size()) {
                    size_t end = raw.find_first_of("/\\", start);
                    std::string seg = (end == std::string::npos) ? raw.substr(start)
                                                                 : raw.substr(start, end - start);
                    if (!seg.empty() && seg != "." && seg != "..") {
                        out /= seg;
                    }
                    if (end == std::string::npos) break;
                    start = end + 1;
                }
                return out;
            };

            for (int i = 0; i < fileCount; ++i) {
                char* relPtr = reinterpret_cast<char*>(EM_ASM_PTR({
                    var f = window.__kryonQueue[0].files[$0];
                    var s = (f && f.path) ? String(f.path) : "";
                    var len = lengthBytesUTF8(s) + 1;
                    var ptr = _malloc(len);
                    stringToUTF8(s, ptr, len);
                    return ptr;
                }, i));
                std::string rawRel = relPtr ? relPtr : "";
                if (relPtr) std::free(relPtr);

                int byteLen = EM_ASM_INT({
                    var f = window.__kryonQueue[0].files[$0];
                    var d = f ? f.data : null;
                    var bytes;
                    if (typeof d === 'string') bytes = new TextEncoder().encode(d);
                    else if (d instanceof Uint8Array) bytes = d;
                    else if (d instanceof ArrayBuffer) bytes = new Uint8Array(d);
                    else if (Array.isArray(d)) bytes = new Uint8Array(d);
                    else bytes = new Uint8Array(0);
                    window.__kryonTmpBytes = bytes;
                    return bytes.length;
                }, i);

                std::vector<uint8_t> buf(static_cast<size_t>(std::max(0, byteLen)));
                if (byteLen > 0) {
                    EM_ASM({
                        HEAPU8.set(window.__kryonTmpBytes, $0);
                        window.__kryonTmpBytes = null;
                    }, buf.data());
                } else {
                    EM_ASM({ window.__kryonTmpBytes = null; });
                }

                std::filesystem::path cleanRel = sanitizeRel(rawRel);
                if (!cleanRel.empty()) {
                    std::filesystem::path dst = liveDir / cleanRel;
                    std::filesystem::create_directories(dst.parent_path(), ec);
                    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
                    if (!buf.empty()) {
                        out.write(reinterpret_cast<const char*>(buf.data()),
                                  static_cast<std::streamsize>(buf.size()));
                    }
                }
            }

            EM_ASM({ window.__kryonQueue.shift(); });
            std::filesystem::path cleanEntry = sanitizeRel(entryRel);
            if (cleanEntry.empty()) cleanEntry = "main.js";
            std::filesystem::path entryPath = liveDir / cleanEntry;
            if (!std::filesystem::exists(entryPath, ec)) {
                for (const auto& it : std::filesystem::directory_iterator(liveDir, ec)) {
                    if (it.is_directory(ec) && std::filesystem::exists(it.path() / cleanEntry, ec)) {
                        entryPath = it.path() / cleanEntry;
                        break;
                    }
                }
            }
            currentAppPath = entryPath.string();
            reloadRequested = true;
            log("Loaded folder bundle (" + std::to_string(fileCount) + " file(s))");
        }
    }
#endif

    if (window) SDL_GetWindowSize(window, &winW, &winH);
    if (renderer) SDL_GetRendererOutputSize(renderer, &outW, &outH);
    float dpiX = static_cast<float>(outW) / static_cast<float>(std::max(1, winW));
    float dpiY = static_cast<float>(outH) / static_cast<float>(std::max(1, winH));

    auto updateTouch = [&](int wx, int wy) {
        int rx = static_cast<int>(wx * dpiX);
        int ry = static_cast<int>(wy * dpiY);
        if (lastDeviceRect.w > 0 && lastDeviceRect.h > 0 &&
            rx >= lastDeviceRect.x && rx < lastDeviceRect.x + lastDeviceRect.w &&
            ry >= lastDeviceRect.y && ry < lastDeviceRect.y + lastDeviceRect.h) {
            touchX = (rx - lastDeviceRect.x) * logicalWidth / lastDeviceRect.w;
            touchY = (ry - lastDeviceRect.y) * logicalHeight / lastDeviceRect.h;
            touchX = std::clamp(touchX, 0, logicalWidth - 1);
            touchY = std::clamp(touchY, 0, logicalHeight - 1);
            return true;
        }
        return false;
    };

    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            quitRequested = true;
        } else if (e.type == SDL_TEXTINPUT) {
            Uint16 mod = SDL_GetModState();
            bool shift = (mod & KMOD_SHIFT) != 0;
            bool ctrl = (mod & KMOD_CTRL) != 0;
            bool alt = (mod & KMOD_ALT) != 0;
            for (const char* p = e.text.text; *p != '\0'; ++p) {
                unsigned char uc = static_cast<unsigned char>(*p);
                if (uc >= 32 && uc < 127) {
                    if (keyQueue.size() < 64) {
                        keyQueue.push_back({static_cast<int>(uc), static_cast<char>(uc), shift, ctrl, alt});
                    }
                }
            }
        } else if (e.type == SDL_KEYDOWN) {
            SDL_Keycode sym = e.key.keysym.sym;
            Uint16 mod = e.key.keysym.mod;
            bool shift = (mod & KMOD_SHIFT) != 0;
            bool ctrl = (mod & KMOD_CTRL) != 0;
            bool alt = (mod & KMOD_ALT) != 0;

            if (sym == SDLK_ESCAPE) {
#ifndef __EMSCRIPTEN__
                quitRequested = true;
#else
                if (keyQueue.size() < 64) keyQueue.push_back({27, 27, shift, ctrl, alt});
#endif
            } else if (sym == SDLK_F5 && !currentAppPath.empty()) {
                reloadRequested = true;
            } else if (sym == SDLK_F1) {
                boardProfile = "ESP32-S3 / CYD"; rotation = 0;
                resizeScreen(240, 320);
                if (!currentAppPath.empty()) reloadRequested = true;
                log("Preset: ILI9341 / CYD (240x320)");
            } else if (sym == SDLK_F2) {
                boardProfile = "LilyGO T-Deck Plus"; rotation = 1;
                resizeScreen(320, 240);
                if (!currentAppPath.empty()) reloadRequested = true;
                log("Preset: T-Deck Plus (320x240)");
            } else if (sym == SDLK_F3) {
                boardProfile = "M5Stack Cardputer"; rotation = 1;
                resizeScreen(240, 135);
                if (!currentAppPath.empty()) reloadRequested = true;
                log("Preset: M5Cardputer (240x135)");
            } else if (sym == SDLK_F4) {
                boardProfile = "LilyGO T-HMI"; rotation = 0;
                resizeScreen(240, 320);
                if (!currentAppPath.empty()) reloadRequested = true;
                log("Preset: LilyGO T-HMI (240x320)");
            } else if (sym == SDLK_F6) {
                rotation = (rotation + 1) % 4;
                resizeScreen(logicalHeight, logicalWidth);
                if (!currentAppPath.empty()) reloadRequested = true;
                log("Orientation toggled: " + std::to_string(logicalWidth) + "x" + std::to_string(logicalHeight));
#ifndef __EMSCRIPTEN__
            } else if (sym == SDLK_F7) {
                std::string folder = openNativeFolderDialog();
                if (!folder.empty()) {
                    currentAppPath = folder;
                    reloadRequested = true;
                    log("Selected folder: " + folder);
                }
#endif
            } else if (ctrl && sym >= SDLK_a && sym <= SDLK_z) {
                int ctrlCode = static_cast<int>(sym - SDLK_a) + 1;
                if (keyQueue.size() < 64) keyQueue.push_back({ctrlCode, 0, shift, true, alt});
            } else if (sym == SDLK_UP) {
                trackball.up = true; trackball.dy -= 1;
                if (keyQueue.size() < 64) keyQueue.push_back({17, 0, shift, ctrl, alt});
            } else if (sym == SDLK_DOWN) {
                trackball.down = true; trackball.dy += 1;
                if (keyQueue.size() < 64) keyQueue.push_back({18, 0, shift, ctrl, alt});
            } else if (sym == SDLK_LEFT) {
                trackball.left = true; trackball.dx -= 1;
                if (keyQueue.size() < 64) keyQueue.push_back({19, 0, shift, ctrl, alt});
            } else if (sym == SDLK_RIGHT) {
                trackball.right = true; trackball.dx += 1;
                if (keyQueue.size() < 64) keyQueue.push_back({20, 0, shift, ctrl, alt});
            } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) {
                trackball.clicked = true;
                if (keyQueue.size() < 64) keyQueue.push_back({13, '\n', shift, ctrl, alt});
            } else if (sym == SDLK_BACKSPACE) {
                if (keyQueue.size() < 64) keyQueue.push_back({8, '\b', shift, ctrl, alt});
            } else if (sym == SDLK_TAB) {
                if (keyQueue.size() < 64) keyQueue.push_back({9, '\t', shift, ctrl, alt});
            } else if (sym == SDLK_DELETE) {
                if (keyQueue.size() < 64) keyQueue.push_back({127, 0, shift, ctrl, alt});
            } else if (sym == SDLK_HOME) {
                if (keyQueue.size() < 64) keyQueue.push_back({1, 0, shift, ctrl, alt});
            } else if (sym == SDLK_END) {
                if (keyQueue.size() < 64) keyQueue.push_back({4, 0, shift, ctrl, alt});
            }
#ifndef __EMSCRIPTEN__
        } else if (e.type == SDL_DROPFILE) {
            if (e.drop.file) {
                currentAppPath = e.drop.file;
                SDL_free(e.drop.file);
                reloadRequested = true;
                log("Dropped: " + currentAppPath);
            }
#endif
        } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
#ifndef __EMSCRIPTEN__
            int rx = static_cast<int>(e.button.x * dpiX);
            int ry = static_cast<int>(e.button.y * dpiY);
            SDL_Rect openBtn{std::max(10, outW - 134), 7, 120, 28};
            if (rx >= openBtn.x && rx < openBtn.x + openBtn.w &&
                ry >= openBtn.y && ry < openBtn.y + openBtn.h) {
                std::string folder = openNativeFolderDialog();
                if (!folder.empty()) {
                    currentAppPath = folder;
                    reloadRequested = true;
                    log("Selected folder: " + folder);
                }
                continue;
            }
#endif
            if (updateTouch(e.button.x, e.button.y)) touchPressed = true;
        } else if (e.type == SDL_MOUSEMOTION && (e.motion.state & SDL_BUTTON_LMASK)) {
            if (updateTouch(e.motion.x, e.motion.y)) touchPressed = true;
        } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
            touchPressed = false;
        }
    }
}

void Simulator::render() {
    int ww = 0, wh = 0;
    SDL_GetRendererOutputSize(renderer, &ww, &wh);

#ifdef __EMSCRIPTEN__
    SDL_SetRenderDrawColor(renderer, 241, 245, 249, 255);
    SDL_RenderClear(renderer);

    float scale = std::min(static_cast<float>(ww) / logicalWidth,
                           static_cast<float>(wh) / logicalHeight);
    int dw = std::max(1, static_cast<int>(logicalWidth * scale));
    int dh = std::max(1, static_cast<int>(logicalHeight * scale));
    SDL_Rect device{(ww - dw) / 2, (wh - dh) / 2, dw, dh};
    lastDeviceRect = device;

    SDL_Rect bezel{device.x - 2, device.y - 2, device.w + 4, device.h + 4};
    SDL_SetRenderDrawColor(renderer, 203, 213, 225, 255);
    SDL_RenderFillRect(renderer, &bezel);
#else
    SDL_SetRenderDrawColor(renderer, 22, 26, 33, 255);
    SDL_RenderClear(renderer);

    SDL_Rect header{0, 0, ww, 42};
    SDL_SetRenderDrawColor(renderer, 35, 43, 54, 255);
    SDL_RenderFillRect(renderer, &header);

    SDL_Rect openBtn{std::max(10, ww - 134), 7, 120, 28};
    std::string hdrText = "KRYONOS SIMULATOR  |  " + status;
    size_t maxHdrChars = static_cast<size_t>(std::max(8, (openBtn.x - 24) / 12));
    if (hdrText.size() > maxHdrChars) hdrText = hdrText.substr(0, maxHdrChars - 2) + "..";
    DrawText hdr{hdrText, 14, 14, 2, SDL_Color{226, 232, 240, 255}};
    drawBitmapText(renderer, hdr, 1.0f, 1.0f);

    SDL_SetRenderDrawColor(renderer, 37, 99, 235, 255);
    SDL_RenderFillRect(renderer, &openBtn);
    SDL_SetRenderDrawColor(renderer, 147, 197, 253, 255);
    SDL_RenderDrawRect(renderer, &openBtn);
    drawBitmapText(renderer, DrawText{"OPEN FOLDER", openBtn.x + 27, openBtn.y + 10, 1, SDL_Color{255, 255, 255, 255}},
                   1.0f, 1.0f);

    const int panelW = std::max(280, ww / 3);
    const int availW = std::max(100, ww - panelW - 40);
    const int availH = std::max(100, wh - 90);
    float scale = std::min(static_cast<float>(availW) / logicalWidth,
                           static_cast<float>(availH) / logicalHeight);
    int dw = std::max(1, static_cast<int>(logicalWidth * scale));
    int dh = std::max(1, static_cast<int>(logicalHeight * scale));
    SDL_Rect device{20 + (availW - dw) / 2, 55 + (availH - dh) / 2, dw, dh};
    lastDeviceRect = device;

    SDL_Rect bezel{device.x - 3, device.y - 3, device.w + 6, device.h + 6};
    SDL_SetRenderDrawColor(renderer, 65, 78, 96, 255);
    SDL_RenderFillRect(renderer, &bezel);
#endif

    ensureBuffers();
    if (!screen) {
        screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING, logicalWidth, logicalHeight);
    }
    if (screen) {
        SDL_UpdateTexture(screen, nullptr, frameBuffer.data(),
                          logicalWidth * static_cast<int>(sizeof(uint32_t)));
        SDL_RenderCopy(renderer, screen, nullptr, &device);
    }

    Uint32 now = SDL_GetTicks();
    while (!notifications.empty() && (now - notifications.front().startMs) > notifications.front().durationMs) {
        notifications.pop_front();
    }
    if (!notifications.empty()) {
        const auto& n = notifications.front();
        Uint32 age = now - n.startMs;
        float yOff = 8.0f;
        if (age < 180) {
            yOff = -32.0f + 40.0f * (static_cast<float>(age) / 180.0f);
        } else if (age + 180 > n.durationMs) {
            float t = static_cast<float>(n.durationMs - age) / 180.0f;
            yOff = -32.0f + 40.0f * std::clamp(t, 0.0f, 1.0f);
        }

        SDL_RenderSetViewport(renderer, &device);
        SDL_Rect pill{8, static_cast<int>(yOff * scale), std::max(40, device.w - 16), std::max(18, static_cast<int>(24 * scale))};
        SDL_Color accent{59, 130, 246, 235};
        if (n.type == "success") accent = SDL_Color{34, 197, 94, 235};
        else if (n.type == "warning") accent = SDL_Color{234, 179, 8, 235};
        else if (n.type == "error") accent = SDL_Color{239, 68, 68, 235};

        SDL_SetRenderDrawColor(renderer, 18, 24, 34, 230);
        SDL_RenderFillRect(renderer, &pill);
        SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, 255);
        SDL_RenderDrawRect(renderer, &pill);

        float fontScale = std::max(1.0f, scale);
        DrawText nt{n.message, pill.x + 8, pill.y + std::max(4, (pill.h - static_cast<int>(7 * fontScale)) / 2),
                    1, SDL_Color{248, 250, 252, 255}};
        drawBitmapText(renderer, nt, fontScale, fontScale, false);
        SDL_RenderSetViewport(renderer, nullptr);
    }

#ifdef __EMSCRIPTEN__
    static std::string lastWebStatus;
    if (status != lastWebStatus) {
        lastWebStatus = status;
        EM_ASM({ if (window.onKryonStatus) window.onKryonStatus(UTF8ToString($0)); }, status.c_str());
    }
    static int prevTouchX = -1, prevTouchY = -1;
    static bool prevTouch = false;
    if (touchPressed != prevTouch || touchX != prevTouchX || touchY != prevTouchY) {
        prevTouch = touchPressed; prevTouchX = touchX; prevTouchY = touchY;
        EM_ASM({ if (window.onKryonTouch) window.onKryonTouch($0, $1, $2); },
               touchPressed ? 1 : 0, touchX, touchY);
    }
#else
    SDL_Rect side{ww - panelW, 50, panelW - 15, wh - 65};
    SDL_SetRenderDrawColor(renderer, 31, 38, 48, 255);
    SDL_RenderFillRect(renderer, &side);
    SDL_SetRenderDrawColor(renderer, 55, 65, 81, 255);
    SDL_RenderDrawRect(renderer, &side);

    int sx = side.x + 12;
    int sy = side.y + 12;
    auto line = [&](const std::string& txt, SDL_Color col, int sc = 1) {
        if (sy + 14 > side.y + side.h - 8) return;
        drawBitmapText(renderer, DrawText{txt, sx, sy, sc, col}, 1.0f, 1.0f);
        sy += 12 * sc + 3;
    };

    line("DEVICE TELEMETRY", SDL_Color{147, 197, 253, 255}, 1);
    line("BOARD: " + boardProfile + "  ROT:" + std::to_string(rotation), SDL_Color{203, 213, 225, 255});
    line("RES: " + std::to_string(logicalWidth) + "X" + std::to_string(logicalHeight) + "  F1-F4 F6", SDL_Color{203, 213, 225, 255});
    line("KEYS: F5=RELOAD F7=FOLDER ESC=QUIT", SDL_Color{148, 163, 184, 255});
    line(std::string("TOUCH: ") + (touchPressed ? "DOWN (" : "UP (") + std::to_string(touchX) + "," + std::to_string(touchY) + ")",
         touchPressed ? SDL_Color{74, 222, 128, 255} : SDL_Color{203, 213, 225, 255});
    line("SPRITE: " + (spriteBuffer.empty() ? std::string("NONE") :
         (std::to_string(spriteWidth) + "X" + std::to_string(spriteHeight) + (spriteBound ? " [BOUND]" : ""))),
         SDL_Color{203, 213, 225, 255});
    line(std::string("3D MODE: ") + (r3d.active ? "ACTIVE" : "IDLE") + "  BRI:" + std::to_string(brightness),
         SDL_Color{203, 213, 225, 255});

    sy += 6;
    if (!gpioPins.empty()) {
        line("GPIO / PWM PINS", SDL_Color{253, 224, 71, 255});
        int shown = 0;
        for (const auto& kv : gpioPins) {
            if (shown++ >= 5) break;
            line("PIN " + std::to_string(kv.first) + " D=" + std::to_string(kv.second.digitalVal) +
                 " A=" + std::to_string(kv.second.analogVal) + " PWM=" + std::to_string(kv.second.pwmDuty),
                 SDL_Color{203, 213, 225, 255});
        }
        sy += 6;
    }

    line("CONSOLE LOG", SDL_Color{147, 197, 253, 255});
    for (const auto& l : logLines) {
        std::string trimmed = l.size() > 38 ? l.substr(0, 38) + ".." : l;
        line("> " + trimmed, SDL_Color{226, 232, 240, 255});
    }
#endif

    SDL_RenderPresent(renderer);
}

void Simulator::shutdown() {
    SDL_StopTextInput();
    if (ctx) { duk_destroy_heap(ctx); ctx = nullptr; }
    if (screen) { SDL_DestroyTexture(screen); screen = nullptr; }
    if (renderer) { SDL_DestroyRenderer(renderer); renderer = nullptr; }
    if (window) { SDL_DestroyWindow(window); window = nullptr; }
    SDL_Quit();
}

int main(int argc, char** argv) {
    Simulator sim;
    gSim = &sim;
    if (!sim.init()) {
        sim.shutdown();
        return 1;
    }
    if (argc > 1) {
        sim.runApp(argv[1]);
    } else {
#ifdef __EMSCRIPTEN__
        sim.runApp("/samples/hello_world/main.js");
#else
        sim.status = "Ready - F7 / OPEN FOLDER / drop dir";
#endif
    }

    while (!sim.quitRequested) {
        if (sim.reloadRequested && !sim.currentAppPath.empty()) {
            sim.reloadRequested = false;
            sim.runApp(sim.currentAppPath);
        }
        sim.pumpEvents();
        sim.render();
#ifdef __EMSCRIPTEN__
        emscripten_sleep(16);
#else
        SDL_Delay(16);
#endif
    }

    sim.shutdown();
    return 0;
}