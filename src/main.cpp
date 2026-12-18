// main.cpp — Lemonade Tycoon (native SDL2 rewrite, 2026).
// Game rules and look re-implemented from the 2002 Hexacto PC release used as reference.
#include <SDL.h>
#include <SDL_ttf.h>
#include <png.h>
#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "data.h"
#include "game.h"

namespace fs = std::filesystem;
using namespace lt;

// ---------------------------------------------------------------- globals
static SDL_Window* WIN = nullptr;
static SDL_Renderer* R = nullptr;
static int gMX = 0, gMY = 0;
static bool gClick = false;
static SDL_Keycode gKey = SDLK_UNKNOWN;
static bool gQuit = false;
static Uint32 gNow = 0;
static std::string gTextInput;
static std::string gOverrideSprite;
static int gAssetScale = 1;
static int gRenderScale = 1;
static int gEventDiv = 1;

static const SDL_Color C_CREAM = {250, 246, 230, 255};
static const SDL_Color C_PANEL = {255, 253, 245, 255};
static const SDL_Color C_GREEN = {30, 107, 52, 255};
static const SDL_Color C_GREEN_D = {17, 66, 34, 255};
static const SDL_Color C_LIME = {143, 209, 79, 255};
static const SDL_Color C_YELLOW = {255, 210, 63, 255};
static const SDL_Color C_DARK = {28, 42, 30, 255};
static const SDL_Color C_RED = {192, 57, 43, 255};
static const SDL_Color C_WHITE = {255, 255, 255, 255};
static const SDL_Color C_GREY = {125, 130, 120, 255};
static const SDL_Color C_LIGHTG = {228, 235, 218, 255};
static const SDL_Color C_ORANGE = {222, 132, 30, 255};

enum Screen { SCR_TITLE, SCR_SLOTS, SCR_NAME, SCR_MAIN, SCR_DAY, SCR_RESULTS, SCR_BANKRUPT };

struct SlotInfo { bool exists = false; std::string name; int day = 0; double cash = 0; };

struct App {
    GameState g;
    int screen = SCR_TITLE;
    int tab = 0;
    int slotSel = 0;
    std::string nameInput;
    std::string saveDir, assetsDir;
    std::string toast;
    Uint32 toastUntil = 0;
    DayResult result;
    double animT = 0;
    bool manualTime = false;
    bool slotsFromMain = false;
    bool loadMode = false;
    SlotInfo slots[3];
};
static App A;

// ---------------------------------------------------------------- assets
static std::map<std::string, std::string> gSpriteFiles;   // key -> path
static std::map<std::string, SDL_Texture*> gTexCache;
static std::map<std::pair<int, bool>, TTF_Font*> gFonts;

static std::string exeDir() {
    char* p = SDL_GetBasePath();
    std::string s = p ? p : ".";
    SDL_free(p);
    return s;
}

static std::string findAssetsDir() {
    const char* env = SDL_getenv("LT_ASSETS");
    if (env && fs::exists(env)) return env;
    std::vector<std::string> cands = {"assets", exeDir() + "assets", exeDir() + "../assets", exeDir() + "../../assets"};
    for (auto& c : cands) if (fs::exists(c + "/sprites")) return c;
    return "assets";
}

static int readAssetScale(const std::string& dir) {
    std::ifstream f(dir + "/scale.txt");
    int s = 1;
    if (f >> s && s >= 1 && s <= 8) return s;
    return 1;
}

static void scanSprites() {
    std::string dir = A.assetsDir + "/sprites";
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        std::string fn = e.path().filename().string();
        if (fn.size() < 4 || fn.substr(fn.size() - 4) != ".png") continue;
        std::string key = fn.substr(0, fn.find('_'));
        gSpriteFiles[key] = e.path().string();
    }
}

static SDL_Surface* loadPngSurface(const std::string& path) {
    png_image image;
    std::memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path.c_str())) return nullptr;
    image.format = PNG_FORMAT_RGBA;
    std::vector<unsigned char> buf(PNG_IMAGE_SIZE(image));
    if (!png_image_finish_read(&image, nullptr, buf.data(), 0, nullptr)) {
        png_image_free(&image);
        return nullptr;
    }
    SDL_Surface* out = SDL_CreateRGBSurfaceWithFormat(0, image.width, image.height, 32, SDL_PIXELFORMAT_ABGR8888);
    if (out) {
        for (int y = 0; y < image.height; y++)
            std::memcpy((char*)out->pixels + y * out->pitch, buf.data() + (size_t)y * image.width * 4, (size_t)image.width * 4);
        // Magenta (255,0,255) is the original game's transparent colour.
        for (int y = 0; y < image.height; y++) {
            unsigned char* row = (unsigned char*)out->pixels + y * out->pitch;
            for (int x = 0; x < image.width; x++) {
                unsigned char* p = row + x * 4;
                if (p[0] >= 248 && p[1] <= 8 && p[2] >= 248) { p[0] = p[1] = p[2] = 0; p[3] = 0; }
            }
        }
    }
    png_image_free(&image);
    return out;
}

static SDL_Texture* tex(const std::string& key) {
    auto it = gTexCache.find(key);
    if (it != gTexCache.end()) return it->second;
    SDL_Texture* t = nullptr;
    auto fit = gSpriteFiles.find(key);
    if (fit != gSpriteFiles.end()) {
        SDL_Surface* s = loadPngSurface(fit->second);
        if (s) {
            t = SDL_CreateTextureFromSurface(R, s);
            SDL_FreeSurface(s);
        }
    }
    gTexCache[key] = t;
    return t;
}

static void getSpriteSize(const std::string& key, int& w, int& h) {
    SDL_Texture* t = tex(key);
    if (!t) { w = h = 0; return; }
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
}

// Draw sprite fitted (aspect preserved) inside the box, centred.
static void drawSpriteFit(const std::string& key, int x, int y, int w, int h, double alpha = 1.0) {
    SDL_Texture* t = tex(key);
    if (!t) return;
    int tw, th;
    SDL_QueryTexture(t, nullptr, nullptr, &tw, &th);
    if (tw <= 0 || th <= 0) return;
    double sx = (double)w / tw, sy = (double)h / th;
    double s = std::min(sx, sy);
    int dw = (int)(tw * s), dh = (int)(th * s);
    SDL_Rect dst{x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
    SDL_SetTextureAlphaMod(t, (Uint8)(alpha * 255));
    SDL_RenderCopy(R, t, nullptr, &dst);
    SDL_SetTextureAlphaMod(t, 255);
}

// Draw sprite filling the box exactly (used for 640x480 backdrops).
static void drawSpriteFill(const std::string& key, int x, int y, int w, int h) {
    SDL_Texture* t = tex(key);
    if (!t) return;
    SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(R, t, nullptr, &dst);
}

// ---------------------------------------------------------------- original day animation replay
// The original game draws its day simulation at a fixed 640x480 pixel-art canvas.
// The capture in assets/day_replay.bin stores one base frame plus tile deltas;
// replaying it reproduces the original walking, queueing and counter animation exactly.
struct DayReplay {
    bool tried = false, ok = false;
    int width = 0, height = 0, nframes = 0;
    std::vector<uint32_t> timesMs;
    std::vector<size_t> offsets;
    std::vector<uint32_t> lengths;
    std::vector<unsigned char> file;
    std::vector<unsigned char> cur, tmp;
    int curIdx = -1;
    SDL_Texture* tex = nullptr;

    static uint16_t rd16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
    static uint32_t rd32(const unsigned char* p) {
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }

    void open() {
        if (tried) return;
        tried = true;
        // The upscaled asset directory shares the original's day replay file.
        std::string path = A.assetsDir + "/day_replay.bin";
        if (!fs::exists(path)) path = A.assetsDir + "/../day_replay.bin";
        std::ifstream in(path, std::ios::binary);
        if (!in) { std::fprintf(stderr, "[day] missing %s\n", path.c_str()); return; }
        file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        if (file.size() < 37 || std::memcmp(file.data(), "LTDAYRPL1", 9) != 0) return;
        const unsigned char* h = file.data();
        width = (int)rd32(h + 9); height = (int)rd32(h + 13); nframes = (int)rd32(h + 17);
        uint32_t baseLen = rd32(h + 21), tsBytes = rd32(h + 25);
        size_t p = 29 + tsBytes;
        for (int i = 0; i < nframes; i++) timesMs.push_back(rd32(h + 29 + (size_t)i * 4));
        if (p + baseLen > file.size()) return;
        cur.assign((size_t)width * height * 3, 0);
        uLongf outLen = (uLongf)cur.size();
        if (uncompress(cur.data(), &outLen, file.data() + p, baseLen) != Z_OK || outLen != cur.size()) return;
        p += baseLen;
        for (int i = 1; i < nframes; i++) {
            if (p + 4 > file.size()) return;
            uint32_t len = rd32(file.data() + p);
            if (p + 4 + len > file.size()) return;
            offsets.push_back(p + 4); lengths.push_back(len); p += 4 + len;
        }
        tmp.resize((size_t)1024 * 1024);
        tex = SDL_CreateTexture(R, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!tex) return;
        curIdx = 0; ok = true;
    }

    void resetBase() {
        size_t p = 29 + timesMs.size() * 4;
        uint32_t baseLen = rd32(file.data() + 21);
        uLongf outLen = (uLongf)cur.size();
        uncompress(cur.data(), &outLen, file.data() + p, baseLen);
        curIdx = 0;
    }

    bool gotoFrame(int idx) {
        if (!ok) return false;
        if (idx < 0) idx = 0;
        if (idx >= nframes) idx = nframes - 1;
        if (idx < curIdx) resetBase();
        const int cols = width / 16;
        while (curIdx < idx) {
            size_t off = offsets[curIdx];
            uLongf len = (uLongf)tmp.size();
            if (uncompress(tmp.data(), &len, file.data() + off, lengths[curIdx]) != Z_OK) return false;
            if (len >= 2) {
                int n = rd16(tmp.data());
                size_t pos = 2;
                for (int i = 0; i < n && pos + 2 + 768 <= len; i++, pos += 770) {
                    int tile = rd16(tmp.data() + pos);
                    int tx = tile % cols, ty = tile / cols;
                    const unsigned char* src = tmp.data() + pos + 2;
                    for (int row = 0; row < 16; row++) {
                        std::memcpy(cur.data() + ((size_t)(ty * 16 + row) * width + tx * 16) * 3, src + row * 48, 48);
                    }
                }
            }
            curIdx++;
        }
        return true;
    }

    int frameAt(double sec) const {
        if (timesMs.empty()) return 0;
        uint32_t ms = sec <= 0 ? 0 : (uint32_t)std::lround(sec * 1000.0);
        auto it = std::upper_bound(timesMs.begin(), timesMs.end(), ms);
        int idx = (int)(it - timesMs.begin()) - 1;
        return std::clamp(idx, 0, (int)timesMs.size() - 1);
    }

    double duration() const { return timesMs.empty() ? 0.0 : timesMs.back() / 1000.0; }

    bool draw(double sec) {
        open();
        if (!ok) return false;
        if (!gotoFrame(frameAt(sec))) return false;
        SDL_UpdateTexture(tex, nullptr, cur.data(), width * 3);
        SDL_Rect dst{0, 0, width, height};
        SDL_RenderCopy(R, tex, nullptr, &dst);
        return true;
    }
};
static DayReplay gDayReplay;

// ---------------------------------------------------------------- drawing primitives
static void setCol(SDL_Color c, int a = 255) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, (Uint8)a); }
static void fillRect(int x, int y, int w, int h, SDL_Color c) { setCol(c); SDL_Rect r{x, y, w, h}; SDL_RenderFillRect(R, &r); }
static void drawFrame(int x, int y, int w, int h, SDL_Color c) { setCol(c); SDL_Rect r{x, y, w, h}; SDL_RenderDrawRect(R, &r); }
static void drawFrameThick(int x, int y, int w, int h, SDL_Color c, int t = 2) {
    fillRect(x, y, w, t, c); fillRect(x, y + h - t, w, t, c);
    fillRect(x, y, t, h, c); fillRect(x + w - t, y, t, h, c);
}
static void fillCircle(int cx, int cy, int r, SDL_Color c) {
    setCol(c);
    for (int y = -r; y <= r; y++) {
        int dx = (int)std::sqrt((double)(r * r - y * y));
        SDL_Rect rr{cx - dx, cy + y, 2 * dx + 1, 1};
        SDL_RenderFillRect(R, &rr);
    }
}

static TTF_Font* getFont(int size, bool bold) {
    auto key = std::make_pair(size, bold);
    auto it = gFonts.find(key);
    if (it != gFonts.end()) return it->second;
    std::string path = A.assetsDir + "/fonts/" + (bold ? "LiberationSans-Bold.ttf" : "LiberationSans-Regular.ttf");
    TTF_Font* f = TTF_OpenFont(path.c_str(), size * gRenderScale);
    if (!f) {
        TTF_Font* fb = TTF_OpenFont((A.assetsDir + "/fonts/LiberationSans-Regular.ttf").c_str(), size * gRenderScale);
        f = fb;
    }
    gFonts[key] = f;
    return f;
}

// align: 0 left, 1 centre, 2 right. Returns drawn width.
static int drawText(const std::string& s, int x, int y, int size, SDL_Color c, int align = 0, bool bold = false) {
    TTF_Font* f = getFont(size, bold);
    if (!f || s.empty()) return 0;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(f, s.c_str(), c);
    if (!surf) return 0;
    SDL_Texture* t = SDL_CreateTextureFromSurface(R, surf);
    int w = surf->w / gRenderScale, h = surf->h / gRenderScale;
    int dx = x;
    if (align == 1) dx = x - w / 2;
    else if (align == 2) dx = x - w;
    SDL_Rect dst{dx, y, w, h};
    SDL_RenderCopy(R, t, nullptr, &dst);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(surf);
    return w;
}

static int textW(const std::string& s, int size, bool bold = false) {
    TTF_Font* f = getFont(size, bold);
    if (!f) return 0;
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s.c_str(), &w, &h);
    return w / gRenderScale;
}

static std::string money(double v, bool sign = false) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f", std::fabs(v));
    std::string s(buf);
    size_t dot = s.find('.');
    std::string ip = s.substr(0, dot);
    std::string fp = s.substr(dot);
    std::string out;
    for (size_t i = 0; i < ip.size(); i++) {
        if (i > 0 && (ip.size() - i) % 3 == 0) out += ",";
        out += ip[i];
    }
    std::string pfx = v < -0.004 ? "-$" : (sign ? (v > 0.004 ? "+$" : "$") : "$");
    return pfx + out + fp;
}

// ---------------------------------------------------------------- immediate-mode widgets
static bool hovering(int x, int y, int w, int h) { return gMX >= x && gMX < x + w && gMY >= y && gMY < y + h; }

// style: 0 cream, 1 green primary, 2 yellow, 3 red, 4 flat tab, 5 dark bar
static bool uiButton(int x, int y, int w, int h, const std::string& label, bool enabled = true, int style = 0,
                     const std::string& sub = "", bool activeTab = false) {
    bool hover = enabled && hovering(x, y, w, h);
    SDL_Color bg = C_CREAM, fg = C_DARK, bd = C_GREEN;
    switch (style) {
        case 0: bg = hover ? C_LIGHTG : C_PANEL; fg = C_DARK; bd = C_GREEN; break;
        case 1: bg = hover ? SDL_Color{46, 140, 72, 255} : C_GREEN; fg = C_WHITE; bd = C_GREEN_D; break;
        case 2: bg = hover ? SDL_Color{255, 228, 120, 255} : C_YELLOW; fg = C_DARK; bd = SDL_Color{170, 130, 20, 255}; break;
        case 3: bg = hover ? SDL_Color{215, 80, 65, 255} : C_RED; fg = C_WHITE; bd = SDL_Color{130, 30, 20, 255}; break;
        case 4: bg = activeTab ? C_YELLOW : (hover ? C_WHITE : SDL_Color{236, 240, 222, 255}); fg = C_DARK; bd = activeTab ? SDL_Color{150, 115, 15, 255} : SDL_Color{185, 195, 170, 255}; break;
        default: bg = C_PANEL; fg = C_DARK; break;
    }
    if (!enabled) { bg = SDL_Color{226, 224, 216, 255}; fg = SDL_Color{165, 165, 158, 255}; bd = SDL_Color{195, 195, 188, 255}; }
    fillRect(x, y, w, h, bg);
    drawFrameThick(x, y, w, h, bd, 1);
    int size = h >= 30 ? 15 : 13;
    if (sub.empty()) {
        drawText(label, x + w / 2, y + (h - (size + 3)) / 2, size, fg, 1, style == 1 || activeTab);
    } else {
        drawText(label, x + w / 2, y + h / 2 - size - 1, size, fg, 1, true);
        drawText(sub, x + w / 2, y + h / 2 + 2, 12, enabled ? fg : SDL_Color{165, 165, 158, 255}, 1, false);
    }
    if (hover && gClick) { gClick = false; return true; }
    return false;
}

static bool hit(int x, int y, int w, int h) {
    if (hovering(x, y, w, h) && gClick) { gClick = false; return true; }
    return false;
}

static void msg(const std::string& s) {
    A.toast = s;
    A.toastUntil = gNow + 3000;
}

// ---------------------------------------------------------------- save slots
static void refreshSlots() {
    for (int i = 0; i < 3; i++) {
        std::string p = A.saveDir + "/slot" + std::to_string(i + 1) + ".sav";
        SlotInfo si;
        si.exists = GameState::readMeta(p, si.name, si.day, si.cash);
        A.slots[i] = si;
    }
}

static void ensureDataDir() {
    std::error_code ec;
    fs::create_directories(A.saveDir, ec);
}

static void doSave(int slot) {
    ensureDataDir();
    std::string p = A.saveDir + "/slot" + std::to_string(slot + 1) + ".sav";
    if (A.g.save(p)) { A.slotSel = slot; refreshSlots(); msg("Saved to slot " + std::to_string(slot + 1)); }
    else msg("Could not write save file!");
}

static void startNewCareer(const std::string& name, uint64_t seedVal) {
    A.g.reset(name, seedVal);
    A.tab = 0;
    A.screen = SCR_MAIN;
    A.animT = 0;
}

static void startDay() {
    if (!A.g.valid) return;
    if (A.g.producibleCups() <= 0 && A.g.inv[CUPS] <= 0) msg("No stock to sell! Visit Supplies first.");
    A.result = A.g.runDay();
    A.animT = 0;
    A.manualTime = false;
    A.screen = SCR_DAY;
}

static void nextDay() {
    A.g.advanceDay();
    if (A.g.bankrupt()) { A.screen = SCR_BANKRUPT; return; }
    A.tab = 0;
    A.screen = SCR_MAIN;
}

// ---------------------------------------------------------------- vector icons for supplies & staff
static void drawSupplyIcon(int kind, int x, int y, int s) {
    if (kind == LEMONS) {
        fillCircle(x + s / 2, y + s / 2 + 2, s / 3, SDL_Color{250, 215, 40, 255});
        fillCircle(x + s / 2 - 3, y + s / 2 - 2, s / 6, SDL_Color{255, 240, 130, 255});
        fillCircle(x + s / 2 + s / 4, y + s / 5, s / 8, SDL_Color{70, 150, 60, 255});
    } else if (kind == SUGAR) {
        fillRect(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{250, 250, 246, 255});
        drawFrameThick(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{150, 120, 80, 255}, 2);
        drawText("S", x + s / 2, y + s / 4 + 4, (int)(s * 0.3), SDL_Color{150, 120, 80, 255}, 1, true);
    } else if (kind == ICE) {
        fillRect(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{130, 200, 245, 255});
        drawFrameThick(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{60, 130, 190, 255}, 2);
        fillRect(x + s / 4 + 4, y + s / 4 + 4, s / 8, s / 8, SDL_Color{235, 250, 255, 255});
    } else {
        // paper cup with straw
        fillRect(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{250, 250, 255, 255});
        drawFrameThick(x + s / 4, y + s / 4, s / 2, s / 2, SDL_Color{60, 100, 170, 255}, 2);
        fillRect(x + s / 4, y + s / 3, s / 2, 5, SDL_Color{60, 140, 210, 255});
        fillRect(x + s / 2 + 4, y + s / 6, 3, s / 4, SDL_Color{210, 60, 50, 255});
    }
}

static void drawStaffAvatar(int idx, int x, int y, int s) {
    SDL_Color face = SDL_Color{245, 205, 165, 255};
    if (idx == 0) {
        // Martine: brown hair, green apron
        fillCircle(x + s / 2, y + s / 3, s / 4, SDL_Color{110, 70, 40, 255});
        fillCircle(x + s / 2, y + s / 2 - 2, s / 5, face);
        fillCircle(x + s / 2 - 7, y + s / 2 - 4, 2, C_DARK);
        fillCircle(x + s / 2 + 7, y + s / 2 - 4, 2, C_DARK);
        fillRect(x + s / 2 - 6, y + s / 2 + 4, 12, 2, SDL_Color{170, 70, 60, 255});
        fillRect(x + s / 5, y + s * 2 / 3, s * 3 / 5, s / 3, C_GREEN);
    } else {
        // Simon the Lemon: a lemon with sunglasses
        fillCircle(x + s / 2, y + s / 2, s * 2 / 5, SDL_Color{250, 215, 40, 255});
        fillRect(x + s / 2 - s / 5, y + s / 2 - 8, s / 4, 8, C_DARK);
        fillRect(x + s / 2 + 2, y + s / 2 - 8, s / 4, 8, C_DARK);
        fillRect(x + s / 2 - 3, y + s / 2 - 6, 6, 2, C_DARK);
        fillRect(x + s / 2 - 8, y + s / 2 + 10, 16, 3, SDL_Color{170, 70, 60, 255});
        fillCircle(x + s / 2 + s / 4, y + s / 6, s / 10, SDL_Color{70, 150, 60, 255});
    }
}

// ---------------------------------------------------------------- weather icon
static void drawWeatherIcon(int x, int y, int w, int weather, int temp) {
    if (weather == 3) {  // rain
        fillCircle(x + 20, y + 26, 12, SDL_Color{150, 160, 170, 255});
        fillCircle(x + 34, y + 24, 14, SDL_Color{170, 180, 190, 255});
        fillCircle(x + 48, y + 27, 11, SDL_Color{150, 160, 170, 255});
        for (int i = 0; i < 3; i++) fillRect(x + 18 + i * 12, y + 40, 3, 8, SDL_Color{70, 130, 200, 255});
    } else if (weather == 2) {  // cloudy
        fillCircle(x + 18, y + 30, 12, SDL_Color{220, 225, 230, 255});
        fillCircle(x + 32, y + 24, 15, SDL_Color{240, 242, 246, 255});
        fillCircle(x + 46, y + 30, 12, SDL_Color{220, 225, 230, 255});
    } else {  // sun / hot
        SDL_Color sun = weather == 1 ? SDL_Color{255, 120, 40, 255} : SDL_Color{255, 205, 40, 255};
        for (int i = 0; i < 8; i++) {
            double a = i * 3.14159 / 4;
            int cx = x + 34, cy = y + 30;
            fillCircle(cx + (int)(std::cos(a) * 18), cy + (int)(std::sin(a) * 18), 3, sun);
        }
        fillCircle(x + 34, y + 30, 12, sun);
    }
    (void)w; (void)temp;
}

// ---------------------------------------------------------------- shared chrome
static void drawTopBar() {
    fillRect(0, 0, W, 30, C_GREEN_D);
    fillRect(0, 30, W, 2, C_YELLOW);
    drawText(A.g.company, 12, 6, 15, C_WHITE, 0, true);
    drawText("Day " + std::to_string(A.g.day), 250, 6, 15, C_YELLOW, 0, true);
    drawText("at " + std::string(locations()[A.g.location].name), 316, 6, 15, C_WHITE);
    drawWeatherIcon(436, 0, 30, A.g.weather, A.g.temp);
    drawText(std::string(weatherName(A.g.weather)) + " " + std::to_string(A.g.temp) + "C", 478, 6, 14, C_WHITE);
    drawText(money(A.g.cash), 632, 5, 17, A.g.cash < 0 ? SDL_Color{255, 130, 120, 255} : SDL_Color{190, 255, 160, 255}, 2, true);
}

static const char* kTabs[7] = {"Supplies", "Recipe", "Upgrades", "Staff", "Location", "Stats", "Menu"};

static void drawTabs() {
    for (int i = 0; i < 7; i++) {
        int x = 3 + i * 90;
        if (uiButton(x, 34, 88, 28, kTabs[i], true, 4, "", A.tab == i)) A.tab = i;
    }
}

static void drawPanel(int x, int y, int w, int h, SDL_Color fill = C_PANEL) {
    fillRect(x, y, w, h, fill);
    drawFrameThick(x, y, w, h, C_GREEN, 2);
}

// ---------------------------------------------------------------- TITLE
static void drawTitle() {
    fillRect(0, 0, W, H, C_DARK);
    drawSpriteFill("148", 0, 0, W, H);
    // translucent footer
    setCol(SDL_Color{10, 30, 15, 255}, 190);
    SDL_Rect r{0, 398, W, 82};
    SDL_RenderFillRect(R, &r);
    double pulse = 0.6 + 0.4 * std::sin(gNow / 350.0);
    SDL_Color pc{(Uint8)255, (Uint8)240, (Uint8)150, 255};
    drawText("Lemonade Tycoon", W / 2, 406, 30, SDL_Color{255, 255, 255, 255}, 1, true);
    drawText("Press ENTER or click to start", W / 2, 446, 17, pc, 1, true);
    (void)pulse;
    drawText("native rewrite - private reference build", W / 2, 466, 11, SDL_Color{200, 220, 200, 255}, 1);
}

// ---------------------------------------------------------------- SLOTS
static void drawSlots() {
    fillRect(0, 0, W, H, C_GREEN_D);
    fillRect(0, 52, W, 3, C_YELLOW);
    drawText("Lemonade Tycoon", 20, 12, 26, C_WHITE, 0, true);
    drawText(A.loadMode ? "Load a saved company" : "Choose a company slot", W - 20, 20, 16, C_YELLOW, 2);

    for (int i = 0; i < 3; i++) {
        int x = 40, y = 82 + i * 100, w = 560, h = 86;
        bool hov = hovering(x, y, w, h);
        fillRect(x, y, w, h, hov ? SDL_Color{255, 250, 225, 255} : C_PANEL);
        drawFrameThick(x, y, w, h, hov ? C_YELLOW : C_GREEN, 2);
        fillRect(x, y, 74, h, C_GREEN);
        drawText("SLOT", x + 37, y + 16, 13, C_LIME, 1, true);
        drawText(std::to_string(i + 1), x + 37, y + 34, 32, C_WHITE, 1, true);
        const SlotInfo& si = A.slots[i];
        if (si.exists) {
            drawText(si.name, x + 92, y + 14, 20, C_DARK, 0, true);
            drawText("Day " + std::to_string(si.day) + "   Cash " + money(si.cash), x + 92, y + 46, 15, C_GREY);
            // delete button
            if (uiButton(x + w - 88, y + 26, 74, 32, "Delete", true, 3)) {
                std::string p = A.saveDir + "/slot" + std::to_string(i + 1) + ".sav";
                std::error_code ec;
                fs::remove(p, ec);
                refreshSlots();
                msg("Slot " + std::to_string(i + 1) + " cleared");
            }
        } else {
            drawText("Empty - click to start a new career", x + 92, y + 30, 17, C_GREY);
        }
        if (hit(x, y, w - (si.exists ? 92 : 0), h)) {
            if (si.exists) {
                if (A.g.load(A.saveDir + "/slot" + std::to_string(i + 1) + ".sav")) {
                    A.slotSel = i; A.tab = 0; A.screen = SCR_MAIN; A.loadMode = false;
                    msg("Loaded " + A.g.company);
                } else msg("Failed to load save");
            } else if (!A.loadMode) {
                A.slotSel = i;
                A.nameInput.clear();
                A.screen = SCR_NAME;
            }
        }
    }
    if (uiButton(40, 414, 140, 34, A.slotsFromMain ? "< Back to game" : "< Back to title", true, 0)) {
        A.screen = A.slotsFromMain ? SCR_MAIN : SCR_TITLE;
        A.slotsFromMain = false; A.loadMode = false;
    }
    drawText(A.loadMode ? "Pick a slot to load it." : "Pick a saved company to continue, or an empty slot to start fresh.", 200, 420, 13, SDL_Color{210, 230, 210, 255});
}

// ---------------------------------------------------------------- NAME ENTRY
static void drawNameEntry() {
    fillRect(0, 0, W, H, C_GREEN_D);
    drawPanel(120, 110, 400, 250);
    drawText("Name your lemonade company", W / 2, 132, 20, C_GREEN_D, 1, true);
    drawText("Slot " + std::to_string(A.slotSel + 1), W / 2, 160, 13, C_GREY, 1);

    int bx = 150, by = 194, bw = 340, bh = 44;
    fillRect(bx, by, bw, bh, C_WHITE);
    drawFrameThick(bx, by, bw, bh, C_GREEN, 2);
    std::string shown = A.nameInput;
    if (((gNow / 450) % 2) == 0 || shown.empty()) shown += "|";
    drawText(shown, bx + 12, by + 9, 22, C_DARK, 0, true);
    drawText("Starter kit: 24 lemons, 24 sugar, 50 ice, 75 cups, $50 cash", W / 2, 252, 12, C_GREY, 1);

    if (uiButton(170, 292, 140, 36, "Start!", !A.nameInput.empty(), 1)) {
        startNewCareer(A.nameInput, (uint64_t)gNow * 2654435761ULL + 12345);
        doSave(A.slotSel);
    }
    if (uiButton(330, 292, 140, 36, "Cancel", true, 0)) A.screen = SCR_SLOTS;
}

// ---------------------------------------------------------------- MAIN tab: Supplies
static void drawSupplies(int x, int y, int w, int h) {
    drawText("Supplies", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    drawText("Stock for tomorrow - packs are added (and paid for) instantly.", x + 110, y + 16, 12, C_GREY);
    for (int k = 0; k < NKINDS; k++) {
        const SupplyDef& sd = supplies()[k];
        int ry = y + 48 + k * 74;
        drawPanel(x + 8, ry, w - 16, 68);
        // icon
        fillRect(x + 16, ry + 6, 56, 56, C_LIGHTG);
        drawFrame(x + 16, ry + 6, 56, 56, C_GREEN);
        drawSupplyIcon(k, x + 16, ry + 6, 56);
        drawText(sd.name, x + 82, ry + 8, 16, C_DARK, 0, true);
        drawText("In stock: " + std::to_string(A.g.inv[k]) + " / " + std::to_string(sd.cap), x + 82, ry + 30, 12, C_GREY);
        // stock bar
        int barW = 128, barX = x + 82, barY = ry + 48;
        fillRect(barX, barY, barW, 9, SDL_Color{220, 220, 210, 255});
        int fill = (int)(barW * std::min(1.0, (double)A.g.inv[k] / sd.cap));
        fillRect(barX, barY, fill, 9, A.g.inv[k] * 3 >= sd.cap * 2 ? C_RED : C_LIME);
        drawFrame(barX, barY, barW, 9, C_GREEN);
        // packs
        for (size_t j = 0; j < sd.packs.size(); j++) {
            const Pack& p = sd.packs[j];
            int px = x + 248 + (int)j * 116;
            bool fits = A.g.inv[k] + p.qty <= sd.cap;
            bool afford = A.g.cash + 1e-9 >= p.price;
            bool ok = fits && afford;
            std::string sub = !fits ? std::string("cap reached") : money(p.price);
            if (uiButton(px, ry + 8, 112, 52, std::to_string(p.qty), ok, 2, sub)) {
                if (A.g.buyPack(k, (int)j)) msg("Bought " + std::to_string(p.qty) + " " + sd.name + " for " + money(p.price));
            }
        }
    }
}

// ---------------------------------------------------------------- MAIN tab: Recipe
static void drawRecipe(int x, int y, int w, int h) {
    drawText("Recipe", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    drawText("Tune one pitcher: more lemons = more cups; sugar & ice change taste.", x + 96, y + 16, 12, C_GREY);

    // Left card: ingredients
    int lx = x + 8, ly = y + 44, lw = 292, lh = 318;
    drawPanel(lx, ly, lw, lh);
    drawText("Per pitcher", lx + 14, ly + 10, 16, C_GREEN_D, 0, true);
    const char* inames[3] = {"Lemons", "Sugar", "Ice"};
    int lo[3] = {1, 0, 0}, hi[3] = {10, 10, 10};
    for (int i = 0; i < 3; i++) {
        int ry = ly + 38 + i * 50;
        drawText(inames[i], lx + 16, ry + 8, 16, C_DARK, 0, true);
        if (uiButton(lx + 112, ry, 34, 34, "-", A.g.recipe[i] > lo[i], 0)) A.g.recipe[i]--;
        fillRect(lx + 150, ry, 54, 34, C_WHITE);
        drawFrame(lx + 150, ry, 54, 34, C_GREEN);
        drawText(std::to_string(A.g.recipe[i]), lx + 177, ry + 4, 22, C_DARK, 1, true);
        if (uiButton(lx + 208, ry, 34, 34, "+", A.g.recipe[i] < hi[i], 0)) A.g.recipe[i]++;
        if (i == 2) drawText("(ice want depends on heat)", lx + 16, ry + 37, 11, C_GREY);
    }
    int infoY = ly + 186;
    fillRect(lx + 12, infoY, lw - 24, 1, SDL_Color{200, 210, 190, 255});
    double cpp = A.g.cupsPerPitcher();
    drawText(std::to_string((int)cpp) + " cups per pitcher", lx + 14, infoY + 8, 16, C_GREEN_D, 0, true);
    drawText("Cost per cup: " + money(A.g.costPerCup()), lx + 14, infoY + 30, 15, C_DARK);
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%d lemons + %d sugar + %d ice", A.g.recipe[0], A.g.recipe[1], A.g.recipe[2]);
    drawText(buf, lx + 14, infoY + 52, 12, C_GREY);
    std::snprintf(buf, sizeof(buf), "Raw stock value: %s / pitcher",
                  money(A.g.recipe[0] * 0.20 + A.g.recipe[1] * 0.35 + A.g.recipe[2] * 0.015 + cpp * 0.02).c_str());
    drawText(buf, lx + 14, infoY + 70, 12, C_GREY);
    std::snprintf(buf, sizeof(buf), "At this recipe your stock makes %d cups", A.g.producibleCups());
    drawText(buf, lx + 14, infoY + 88, 12, C_DARK);

    // Right card: quality & price
    int rx = x + 308, rw = 300;
    drawPanel(rx, ly, rw, lh);
    drawText("Quality today", rx + 14, ly + 10, 16, C_GREEN_D, 0, true);
    int stars = A.g.tasteStars();
    for (int i = 0; i < 5; i++) {
        int sx = rx + 16 + i * 28, sy = ly + 40;
        fillRect(sx, sy, 22, 22, i < stars ? C_YELLOW : SDL_Color{225, 225, 215, 255});
        drawFrameThick(sx, sy, 22, 22, SDL_Color{150, 120, 20, 255}, 1);
    }
    std::snprintf(buf, sizeof(buf), "%d/5  taste %d%%", stars, (int)(A.g.taste(A.g.temp) * 100));
    drawText(buf, rx + 162, ly + 44, 12, C_DARK);
    const char* tip = "Balanced recipe.";
    if (A.g.recipe[0] <= 0) tip = "You need lemons!";
    else if (A.g.recipe[1] < (int)std::lround(0.5 * A.g.recipe[0]) - 1) tip = "Too sour - add sugar.";
    else if (A.g.recipe[1] > (int)std::lround(0.5 * A.g.recipe[0]) + 1) tip = "Too sweet - fewer sugar.";
    else if (A.g.temp >= 28 && A.g.recipe[2] < 2) tip = "Hot day - add more ice!";
    else if (A.g.temp <= 18 && A.g.recipe[2] > 1) tip = "Cool day - ice is wasted.";
    else if (A.g.taste(A.g.temp) > 0.85) tip = "Refreshing! Great for today's weather.";
    drawText(tip, rx + 16, ly + 70, 13, C_GREEN_D, 0, true);

    drawText("Price per cup", rx + 14, ly + 96, 16, C_GREEN_D, 0, true);
    if (uiButton(rx + 16, ly + 122, 34, 34, "-", A.g.price > 0.25, 0)) A.g.price = std::max(0.25, A.g.price - 0.25);
    fillRect(rx + 58, ly + 122, 92, 34, C_WHITE);
    drawFrame(rx + 58, ly + 122, 92, 34, C_GREEN);
    drawText(money(A.g.price), rx + 104, ly + 126, 20, C_DARK, 1, true);
    if (uiButton(rx + 158, ly + 122, 34, 34, "+", A.g.price < 5.0, 0)) A.g.price = std::min(5.0, A.g.price + 0.25);
    drawText("$0.25 steps", rx + 200, ly + 131, 12, C_GREY);

    int exp = (int)std::lround(A.g.expectedCustomers());
    std::snprintf(buf, sizeof(buf), "Forecast: about %d customers today", exp);
    drawText(buf, rx + 14, ly + 168, 14, C_DARK, 0, true);
    std::snprintf(buf, sizeof(buf), "Revenue if you sell out: %s", money(exp * A.g.price).c_str());
    drawText(buf, rx + 14, ly + 190, 12, C_GREY);
    std::snprintf(buf, sizeof(buf), "Profit per cup: %s  (cost %s)", money(A.g.price - A.g.costPerCup()).c_str(), money(A.g.costPerCup()).c_str());
    drawText(buf, rx + 14, ly + 210, 12, A.g.price - A.g.costPerCup() > 0 ? C_GREEN_D : C_RED);

    fillRect(rx + 12, ly + 234, rw - 24, 1, SDL_Color{200, 210, 190, 255});
    drawText("Weather", rx + 14, ly + 242, 15, C_GREEN_D, 0, true);
    std::snprintf(buf, sizeof(buf), "Today: %s %dC   Tomorrow: %s %dC", weatherName(A.g.weather), A.g.temp,
                  weatherName(A.g.nextWeather), A.g.nextTemp);
    drawText(buf, rx + 14, ly + 264, 12, C_DARK);
    drawText("Warm + sunny = more thirsty customers.", rx + 14, ly + 286, 12, C_GREY);
}

// ---------------------------------------------------------------- MAIN tab: Upgrades
static void drawUpgrades(int x, int y, int w, int h) {
    drawText("Upgrades", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    drawText("One-time purchases. Bought upgrades work every day.", x + 116, y + 16, 12, C_GREY);
    for (size_t i = 0; i < upgrades().size(); i++) {
        const UpgradeDef& u = upgrades()[i];
        int col = (int)i % 2, row = (int)i / 2;
        int cx = x + 8 + col * 304, cy = y + 44 + row * 44, cw = 300, ch = 40;
        bool owned = A.g.owned[i];
        bool afford = A.g.cash + 1e-9 >= u.price;
        bool hov = !owned && hovering(cx, cy, cw, ch);
        fillRect(cx, cy, cw, ch, owned ? SDL_Color{222, 235, 215, 255} : (hov ? SDL_Color{255, 250, 220, 255} : C_PANEL));
        drawFrameThick(cx, cy, cw, ch, owned ? C_LIME : (afford ? C_GREEN : SDL_Color{190, 190, 185, 255}), 1);
        drawText(u.name, cx + 8, cy + 3, 12, owned ? C_GREEN_D : C_DARK, 0, true);
        drawText(u.effect, cx + 8, cy + 20, 11, C_GREY);
        if (owned) drawText("OWNED", cx + cw - 8, cy + 11, 13, C_GREEN, 2, true);
        else drawText(money(u.price), cx + cw - 8, cy + 11, 13, afford ? C_DARK : C_GREY, 2, true);
        if (hit(cx, cy, cw, ch) && !owned) {
            if (afford && A.g.buyUpgrade((int)i)) msg("Bought " + std::string(u.name));
            else if (!afford) msg("Not enough cash for " + std::string(u.name));
        }
    }
}

// ---------------------------------------------------------------- MAIN tab: Staff
static void drawWrapped(const std::string& s, int x, int y, int maxW, int size, SDL_Color c, bool bold = false, int lineH = -1) {
    if (lineH < 0) lineH = (int)(size * 1.25);
    std::string cur, word;
    int yy = y;
    std::stringstream ss(s);
    while (ss >> word) {
        std::string cand = cur.empty() ? word : cur + " " + word;
        if (textW(cand, size, bold) > maxW && !cur.empty()) {
            drawText(cur, x, yy, size, c, 0, bold);
            yy += lineH;
            cur = word;
        } else cur = cand;
    }
    if (!cur.empty()) drawText(cur, x, yy, size, c, 0, bold);
}

static void drawStaff(int x, int y, int w, int h) {
    drawText("Staff", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    drawText("Hired staff are paid at the end of every day.", x + 90, y + 16, 12, C_GREY);
    for (size_t i = 0; i < staffDefs().size(); i++) {
        const StaffDef& s = staffDefs()[i];
        int cx = x + 12 + (int)i * 300, cy = y + 48, cw = 288, ch = 262;
        drawPanel(cx, cy, cw, ch);
        fillRect(cx + 16, cy + 14, 100, 100, C_LIGHTG);
        drawFrame(cx + 16, cy + 14, 100, 100, C_GREEN);
        drawStaffAvatar((int)i, cx + 16, cy + 14, 100);
        drawText(s.name, cx + 126, cy + 16, 14, C_DARK, 0, true);
        drawText(money(s.wage) + " / day", cx + 126, cy + 38, 15, C_GREEN_D, 0, true);
        drawWrapped(s.effect, cx + 126, cy + 62, cw - 134, 11, C_GREY);
        bool hired = A.g.staff[i];
        fillRect(cx + 16, cy + 126, cw - 32, 1, SDL_Color{205, 212, 195, 255});
        drawText(hired ? "On payroll today." : "Not on payroll yet.", cx + 16, cy + 138, 13, hired ? C_GREEN_D : C_GREY, 0, true);
        drawText(hired ? "Works every day until you fire them." : "Hire to boost every day's sales.", cx + 16, cy + 160, 12, C_GREY);
        if (hired) {
            if (uiButton(cx + 20, cy + ch - 60, cw - 40, 40, "Let go", true, 3)) {
                A.g.toggleStaff((int)i);
                msg("Fired " + std::string(s.name));
            }
        } else {
            if (uiButton(cx + 20, cy + ch - 60, cw - 40, 40, "Hire - " + money(s.wage) + "/day", true, 1)) {
                A.g.toggleStaff((int)i);
                msg("Hired " + std::string(s.name));
            }
        }
    }
}

// ---------------------------------------------------------------- MAIN tab: Location
static void drawLocation(int x, int y, int w, int h) {
    drawText("Location", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    drawText("Move your stand for tomorrow. Rent is charged each day.", x + 104, y + 16, 12, C_GREY);
    for (size_t i = 0; i < locations().size(); i++) {
        const LocationDef& l = locations()[i];
        int col = (int)i % 2, row = (int)i / 2;
        int cx = x + 8 + col * 304, cy = y + 42 + row * 54, cw = 300, ch = 48;
        bool here = (int)i == A.g.location;
        bool can = A.g.cash + 1e-9 >= l.rent;
        bool hov = hovering(cx, cy, cw, ch);
        fillRect(cx, cy, cw, ch, here ? SDL_Color{255, 240, 170, 255} : (hov && can ? SDL_Color{240, 250, 228, 255} : C_PANEL));
        drawFrameThick(cx, cy, cw, ch, here ? SDL_Color{170, 130, 20, 255} : (can ? C_GREEN : SDL_Color{190, 190, 185, 255}), here ? 2 : 1);
        drawText(l.name, cx + 10, cy + 4, 15, can || here ? C_DARK : C_GREY, 0, true);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Rent %s/day  -  %.2fx traffic", money(l.rent).c_str(), l.traffic);
        drawText(buf, cx + 10, cy + 25, 11, C_GREY);
        if (here) drawText("YOU ARE HERE", cx + cw - 10, cy + 15, 12, SDL_Color{150, 110, 10, 255}, 2, true);
        else if (!can) drawText("need " + money(l.rent), cx + cw - 10, cy + 15, 11, C_RED, 2);
        else drawText("Move here", cx + cw - 10, cy + 15, 11, C_GREEN, 2);
        if (hit(cx, cy, cw, ch) && !here) {
            if (A.g.setLocation((int)i)) msg("Moving to " + std::string(l.name) + " (" + money(l.rent) + "/day rent)");
            else msg("Need at least " + money(l.rent) + " cash to rent at " + l.name);
        }
    }
    int my = y + 42 + 5 * 54 + 2;
    drawText("Marketing today:", x + 12, my + 8, 13, C_GREEN_D, 0, true);
    for (size_t i = 0; i < marketingTiers().size(); i++) {
        int bx = x + 140 + (int)i * 118;
        if (uiButton(bx, my, 112, 32, marketingTiers()[i].label, true, A.g.marketing == (int)i ? 2 : 0)) {
            A.g.marketing = (int)i;
            msg(std::string("Marketing: ") + marketingTiers()[i].label + " (+" + std::to_string((int)(marketingTiers()[i].boost * 100)) + "% customers)");
        }
    }
}

// ---------------------------------------------------------------- MAIN tab: Stats
static void drawStats(int x, int y, int w, int h) {
    drawText("Company stats", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    const LocationDef& l = locations()[A.g.location];
    fillRect(x + 12, y + 42, 280, 226, C_LIGHTG);
    drawFrameThick(x + 12, y + 42, 280, 226, C_GREEN, 2);
    drawSpriteFit(l.spriteKey, x + 14, y + 44, 276, 222);
    drawWeatherIcon(x + 16, y + 46, 50, A.g.weather, A.g.temp);

    int tx = x + 308, ty = y + 40;
    char buf[160];
    auto line = [&](const std::string& k, const std::string& v, SDL_Color vc = C_DARK, bool boldV = true) {
        drawText(k, tx, ty, 13, C_GREY);
        drawText(v, x + 604, ty, 13, vc, 2, boldV);
        ty += 20;
    };
    line("Cash", money(A.g.cash), A.g.cash < 0 ? C_RED : C_GREEN_D);
    line("Day", std::to_string(A.g.day));
    line("Location", l.name);
    line("Rent today", money(l.rent) + "/day");
    std::snprintf(buf, sizeof(buf), "%s %dC", weatherName(A.g.weather), A.g.temp);
    line("Weather today", buf);
    std::snprintf(buf, sizeof(buf), "%s %dC", weatherName(A.g.nextWeather), A.g.nextTemp);
    line("Forecast tomorrow", buf);
    line("Satisfaction", std::to_string((int)std::lround(A.g.satisfaction)) + "%");
    line("Popularity", std::to_string((int)std::lround(A.g.popularity)) + "%");
    line("Best day profit", money(A.g.bestProfit));
    line("Days in business", std::to_string(A.g.daysInBusiness));
    line("Total revenue", money(A.g.totalRevenue));
    line("Total spent", money(A.g.totalSpend));

    // Profit chart of recent days
    int cx = x + 12, cy = y + 286, cw = 592, ch = 72;
    drawPanel(cx, cy, cw, ch);
    drawText("Daily profit (last " + std::to_string(A.g.history.size()) + " days)", cx + 8, cy + 4, 11, C_GREEN_D, 0, true);
    double mx = 10.0;
    for (auto& r : A.g.history) mx = std::max(mx, std::fabs(r.earnings));
    int mid = cy + 10 + (ch - 14) / 2;
    fillRect(cx + 6, mid, cw - 12, 1, C_GREY);
    int n = (int)A.g.history.size();
    if (n > 0) {
        int bw = std::max(4, (cw - 16) / std::max(n, 24));
        for (int i = 0; i < n; i++) {
            double e = A.g.history[i].earnings;
            int bhh = (int)(std::fabs(e) / mx * (ch / 2 - 10));
            int bx = cx + 8 + i * bw;
            if (e >= 0) fillRect(bx, mid - bhh, bw - 2, bhh, C_GREEN);
            else fillRect(bx, mid, bw - 2, bhh, C_RED);
        }
    }
}

// ---------------------------------------------------------------- MAIN tab: Menu
static void drawMenu(int x, int y, int w, int h) {
    drawText("Menu", x + 16, y + 10, 20, C_GREEN_D, 0, true);
    int bx = x + 24, by = y + 54, bw = 240;
    if (uiButton(bx, by, bw, 40, "Save game (slot " + std::to_string(A.slotSel + 1) + ")", true, 1)) doSave(A.slotSel);
    if (uiButton(bx, by + 52, bw, 40, "Load game...", true, 0)) {
        refreshSlots();
        A.loadMode = true;
        A.slotsFromMain = true;
        A.screen = SCR_SLOTS;
    }
    if (uiButton(bx, by + 104, bw, 40, "Save to another slot...", true, 0)) {
        // rotate to next slot as a simple multi-slot save: save to (slotSel+1)%3
        int ns = (A.slotSel + 1) % 3;
        A.slotSel = ns;
        doSave(ns);
    }
    if (uiButton(bx, by + 156, bw, 40, "New career (from title)", true, 0)) {
        A.screen = SCR_TITLE;
    }
    if (uiButton(bx, by + 220, bw, 40, "Quit to desktop", true, 3)) gQuit = true;

    int hx = x + 290, hy = y + 54;
    drawText("How to play", hx, hy, 16, C_GREEN_D, 0, true);
    const char* lines[] = {
        "1. Supplies: buy lemons, sugar, ice and cups.",
        "2. Recipe: choose ingredients per pitcher and",
        "   your price per cup. Fit the day's weather.",
        "3. Location: pick where to sell (rent is daily).",
        "4. Staff & Upgrades make you sell more.",
        "5. START DAY runs the day; next morning rent,",
        "   wages and melted ice are settled.",
        "Lose if your cash drops below zero.",
        "",
        "Keys: F1-F7 tabs   Space/Enter = start day",
        "      S = save    Esc = this menu",
    };
    for (auto& s : lines) { drawText(s, hx, hy + 28, 13, C_DARK); hy += 20; }
}

// ---------------------------------------------------------------- MAIN
static void drawMain() {
    fillRect(0, 0, W, H, C_CREAM);
    drawTopBar();
    drawTabs();
    int x = 12, y = 66, w = 616, h = 366;
    drawPanel(x, y, w, h);
    switch (A.tab) {
        case 0: drawSupplies(x, y, w, h); break;
        case 1: drawRecipe(x, y, w, h); break;
        case 2: drawUpgrades(x, y, w, h); break;
        case 3: drawStaff(x, y, w, h); break;
        case 4: drawLocation(x, y, w, h); break;
        case 5: drawStats(x, y, w, h); break;
        default: drawMenu(x, y, w, h); break;
    }
    // bottom bar
    fillRect(0, 436, W, 44, C_GREEN_D);
    std::string hint;
    if (gNow < A.toastUntil) hint = A.toast;
    else {
        static const char* hints[7] = {
            "Tip: ice melts overnight - buy only what you need.",
            "Tip: price too high? Customers walk away.",
            "Tip: upgrades are one-time buys and work every day.",
            "Tip: staff are paid every day whether busy or not.",
            "Tip: check the rent before you move downtown.",
            "Tip: aim for a new daily profit record.",
            "Tip: F1-F7 switches tabs, Space starts the day.",
        };
        hint = hints[A.tab];
    }
    drawText(hint, 12, 450, 13, SDL_Color{225, 240, 215, 255});
    if (uiButton(492, 440, 138, 36, "START DAY  >", true, 1)) startDay();
}

// ---------------------------------------------------------------- DAY RUNNING
static const double DAY_ANIM_SECS = 2.6;

static void drawDayRun() {
    fillRect(0, 0, W, H, C_CREAM);
    drawTopBar();
    double t = std::clamp(A.animT / DAY_ANIM_SECS, 0.0, 1.0);
    const LocationDef& l = locations()[A.g.location];

    // scene
    fillRect(38, 46, 380, 300, C_DARK);
    drawSpriteFit(l.spriteKey, 40, 48, 376, 296);
    // little stand + customers dots
    int standX = 228, standY = 210;
    fillRect(standX - 20, standY + 22, 40, 26, C_RED);
    fillRect(standX - 26, standY + 16, 52, 8, SDL_Color{250, 240, 220, 255});
    drawText("LEMONADE", standX, standY + 28, 9, C_WHITE, 1, true);
    int shown = (int)std::lround(A.result.sold * t);
    for (int i = 0; i < std::min(shown, 24); i++) {
        double ph = i * 0.9 + gNow / 400.0;
        int px = standX + (int)(std::cos(ph) * (60 + (i % 5) * 22));
        int py = standY + 34 + (int)(std::sin(ph * 1.7) * 26);
        fillCircle(px, py, 4, i % 2 ? SDL_Color{60, 110, 200, 255} : SDL_Color{200, 80, 60, 255});
    }

    // right side counters
    int rx = 434;
    char buf[128];
    drawText("DAY " + std::to_string(A.result.day), rx, 52, 24, C_GREEN_D, 0, true);
    std::snprintf(buf, sizeof(buf), "%s %dC", weatherName(A.result.weather), A.result.temp);
    drawText(buf, rx, 84, 15, C_DARK);
    drawText(l.name, rx, 106, 15, C_GREY);
    fillRect(rx, 132, 190, 1, SDL_Color{200, 210, 190, 255});
    std::snprintf(buf, sizeof(buf), "Cups sold: %d", shown);
    drawText(buf, rx, 144, 20, C_GREEN_D, 0, true);
    std::snprintf(buf, sizeof(buf), "Customers in line: %d", (int)std::lround((A.result.customers) * std::min(1.0, t * 1.35)));
    drawText(buf, rx, 176, 13, C_DARK);
    std::snprintf(buf, sizeof(buf), "Price: %s", money(A.result.price).c_str());
    drawText(buf, rx, 198, 13, C_DARK);
    std::snprintf(buf, sizeof(buf), "Revenue so far: %s", money(A.result.sold * t * A.result.price).c_str());
    drawText(buf, rx, 220, 13, C_DARK);

    // clock bar
    int bx = 40, by = 360, bw = 560, bh = 22;
    fillRect(bx, by, bw, bh, SDL_Color{228, 226, 210, 255});
    fillRect(bx, by, (int)(bw * t), bh, C_YELLOW);
    drawFrameThick(bx, by, bw, bh, C_GREEN_D, 2);
    double mins = 9 * 60 + t * 8 * 60;
    char tb[32];
    std::snprintf(tb, sizeof(tb), "%02d:%02d", (int)(mins / 60), ((int)(mins / 60 * 6)) % 6 * 10);
    drawText(tb, bx + bw / 2, by + 1, 15, C_DARK, 1, true);
    drawText("9:00", bx, by + 26, 11, C_GREY);
    drawText("5:00 pm", bx + bw, by + 26, 11, C_GREY, 2);
    drawText("Click or press Space to skip", W / 2, by + 44, 12, C_GREY, 1);
    if (t >= 1.0) { A.screen = SCR_RESULTS; }
}

// ---------------------------------------------------------------- RESULTS
static void drawResults() {
    fillRect(0, 0, W, H, C_GREEN_D);
    const DayResult& r = A.result;
    const LocationDef& l = locations()[A.g.location];
    drawPanel(48, 22, 544, 438);
    fillRect(50, 24, 540, 44, C_GREEN);
    drawText("Day " + std::to_string(r.day) + " results", 68, 30, 24, C_WHITE, 0, true);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s  -  %s %dC", l.name, weatherName(r.weather), r.temp);
    drawText(buf, 572, 40, 14, SDL_Color{225, 245, 220, 255}, 2);

    int y = 82, lx = 70, rx = 572;
    auto row = [&](const std::string& k, const std::string& v, SDL_Color vc = C_DARK, int sz = 15, bool b = false) {
        drawText(k, lx, y, sz, C_DARK);
        drawText(v, rx, y, sz, vc, 2, b);
        y += sz + 10;
    };
    std::snprintf(buf, sizeof(buf), "%d cups  x  %s", r.sold, money(r.price).c_str());
    row("Cups sold", buf, C_DARK, 15, true);
    row("Customers served / missed", std::to_string(r.sold) + " / " + std::to_string(r.missed), r.missed > 0 ? C_RED : C_DARK);
    row("Revenue", money(r.revenue), C_GREEN_D, 15, true);
    fillRect(lx, y - 2, rx - lx, 1, SDL_Color{205, 212, 195, 255});
    y += 6;
    row("Stock used", "-" + money(r.stockUsed));
    std::snprintf(buf, sizeof(buf), "-%s  (%d ice cubes melted)", money(r.stockLost).c_str(), r.meltedIce);
    row("Stock lost to melting", buf, r.stockLost > 0.001 ? C_DARK : C_GREY);
    row("Rent", "-" + money(r.rent));
    row("Wages", "-" + money(r.wages));
    row("Marketing", "-" + money(r.marketing));
    fillRect(lx, y, rx - lx, 2, C_GREEN);
    y += 10;
    drawText("Earnings for the day", lx, y, 22, C_DARK, 0, true);
    drawText(money(r.earnings, true), rx, y, 26, r.earnings >= 0 ? C_GREEN_D : C_RED, 2, true);
    y += 44;

    std::snprintf(buf, sizeof(buf), "Satisfaction: %d%%", (int)std::lround(r.satisfaction));
    drawText(buf, lx, y, 14, C_DARK, 0, true);
    drawText("Cash after day: " + money(A.g.cash), rx, y, 14, A.g.cash < 0 ? C_RED : C_DARK, 2, true);

    if (r.record) {
        int bx = 190, by = 366, bw = 260, bh = 30;
        fillRect(bx, by, bw, bh, C_YELLOW);
        drawFrameThick(bx, by, bw, bh, SDL_Color{170, 130, 20, 255}, 2);
        drawText("NEW PROFIT RECORD!", bx + bw / 2, by + 5, 16, C_DARK, 1, true);
    }
    if (uiButton(420, 404, 154, 40, A.g.bankrupt() ? "Continue  >" : "Next Day  >", true, 1)) nextDay();
    drawText("Space / Enter = next day", 68, 416, 12, C_GREY);
}

// ---------------------------------------------------------------- BANKRUPT
static void drawBankrupt() {
    fillRect(0, 0, W, H, SDL_Color{20, 30, 22, 255});
    fillRect(0, 150, W, 4, C_RED);
    fillRect(0, 262, W, 4, C_RED);
    drawText("BANKRUPTCY!", W / 2, 168, 58, C_RED, 1, true);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s ran out of cash on day %d.", A.g.company.c_str(), A.g.day);
    drawText(buf, W / 2, 282, 18, C_WHITE, 1);
    drawText("Final balance: " + money(A.g.cash), W / 2, 314, 16, SDL_Color{255, 170, 160, 255}, 1);
    drawText("Days in business: " + std::to_string(A.g.daysInBusiness), W / 2, 340, 14, SDL_Color{200, 210, 200, 255}, 1);
    if (uiButton(230, 390, 180, 40, "Back to Title", true, 1)) {
        A.g.valid = false;
        A.screen = SCR_TITLE;
    }
}

// ---------------------------------------------------------------- frame (original 2002 layouts)
#include "original_ui.inc"
static void drawFrame() {
    if (!gOverrideSprite.empty()) { drawSpriteFill(gOverrideSprite, 0, 0, W, H); return; }
    drawOriginalFrame();
}

static void saveShot(const std::string& path) {
    int ow = 0, oh = 0;
    SDL_GetRendererOutputSize(R, &ow, &oh);
    if (ow <= 0 || oh <= 0) { ow = W * gRenderScale; oh = H * gRenderScale; }
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return;
    SDL_RenderReadPixels(R, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    SDL_SaveBMP(s, path.c_str());
    SDL_FreeSurface(s);
}

// ---------------------------------------------------------------- global key handling
static void handleKeys() {
    if (gKey == SDLK_UNKNOWN) return;
    SDL_Keycode k = gKey;
    gKey = SDLK_UNKNOWN;
    switch (A.screen) {
        case SCR_TITLE:
            if (k == SDLK_RETURN || k == SDLK_SPACE) { refreshSlots(); A.screen = SCR_SLOTS; A.slotsFromMain = false; A.loadMode = false; }
            break;
        case SCR_SLOTS:
            if (k == SDLK_ESCAPE) { A.screen = A.slotsFromMain ? SCR_MAIN : SCR_TITLE; A.slotsFromMain = false; A.loadMode = false; }
            break;
        case SCR_NAME:
            if (k == SDLK_BACKSPACE && !A.nameInput.empty()) A.nameInput.pop_back();
            else if (k == SDLK_RETURN && !A.nameInput.empty()) { startNewCareer(A.nameInput, (uint64_t)gNow * 2654435761ULL + 12345); doSave(A.slotSel); }
            else if (k == SDLK_ESCAPE) A.screen = SCR_SLOTS;
            break;
        case SCR_MAIN:
            if (k >= SDLK_F1 && k <= SDLK_F7) A.tab = k - SDLK_F1;
            else if (k == SDLK_SPACE || k == SDLK_RETURN) startDay();
            else if (k == SDLK_ESCAPE) A.tab = 6;
            else if (k == SDLK_s) doSave(A.slotSel);
            break;
        case SCR_DAY:
            if (k == SDLK_SPACE || k == SDLK_RETURN || k == SDLK_ESCAPE) A.animT = DAY_ANIM_SECS;
            break;
        case SCR_RESULTS:
            if (k == SDLK_SPACE || k == SDLK_RETURN) nextDay();
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- playtest driver
// Drives the same action handlers the UI uses and saves BMP screenshots.
static int runPlaytest(const std::string& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    A.manualTime = true;
    int shotN = 0;
    auto shot = [&](const std::string& name) {
        char nm[64];
        std::snprintf(nm, sizeof(nm), "%02d_%s.bmp", ++shotN, name.c_str());
        drawFrame();
        saveShot(dir + "/" + nm);
        SDL_RenderPresent(R);
    };

    // 1. title
    A.screen = SCR_TITLE;
    shot("title");

    // 2. new career
    A.slotsFromMain = false;
    A.loadMode = false;
    startNewCareer("Lemon Co", 20261218ULL);
    A.slotSel = 0;
    doSave(0);
    shot("main_supplies");

    // 3. buy supplies: 48 + 24 lemons, 50 sugar, 200 ice, 75 cups  (total $35.80, leaves $14.20)
    printf("[playtest] buy lemons(48)=%d lemons(24)=%d sugar(50)=%d ice(200)=%d cups(75)=%d\n",
           A.g.buyPack(LEMONS, 2), A.g.buyPack(LEMONS, 1), A.g.buyPack(SUGAR, 2), A.g.buyPack(ICE, 1), A.g.buyPack(CUPS, 0));
    printf("[playtest] after shopping: cash=%.2f inv=%d/%d/%d/%d loc=%s day=%d\n", A.g.cash, A.g.inv[0], A.g.inv[1],
           A.g.inv[2], A.g.inv[3], locations()[A.g.location].name, A.g.day);
    shot("supplies_bought");

    // 4..7 tab screenshots
    A.tab = 1; shot("recipe");
    A.tab = 2; shot("upgrades");
    A.tab = 3; shot("staff");
    A.tab = 4; shot("location");
    A.tab = 5; shot("stats");
    A.tab = 6; shot("menu");
    A.tab = 0;

    // 8. day 1 with animation mid-frame + results
    startDay();
    A.animT = 12.0;
    shot("day_running");
    A.animT = 40.0;
    shot("day_mid");
    A.animT = 79.8;
    shot("day_end");
    A.screen = SCR_RESULTS;
    shot("day1_results");
    nextDay();
    shot("day2_main");

    // 9. play through day 14 with a simple strategy
    auto restock = [&]() {
        // A sensible shopkeeper: estimate tomorrow's need, buy ice first (it melts), then cups,
        // lemons and sugar; never spend the rent + wages reserve.
        double expC = std::max(10.0, A.g.expectedCustomers() * 1.15);
        double cpp = A.g.cupsPerPitcher();
        double use[NKINDS];
        use[LEMONS] = expC * A.g.recipe[0] / cpp;
        use[SUGAR] = expC * A.g.recipe[1] / cpp;
        use[ICE] = expC * A.g.icePerPitcher() / cpp;
        use[CUPS] = expC;
        const int order[NKINDS] = {ICE, CUPS, LEMONS, SUGAR};
        double reserve = locations()[A.g.location].rent + A.g.dailyWages() + 2.0;
        for (int oi = 0; oi < NKINDS; oi++) {
            int k = order[oi];
            double target = use[k] * 2.5 + 2.0;
            if (k == ICE) target = std::max(target, 20.0);
            const auto& sd = supplies()[k];
            for (int guard = 0; guard < 6 && A.g.inv[k] < target; guard++) {
                int pick = -1;
                for (size_t j = 0; j < sd.packs.size(); j++) {
                    const Pack& p = sd.packs[j];
                    if (A.g.inv[k] + p.qty > sd.cap) continue;
                    if (A.g.cash - p.price < reserve) continue;
                    if (A.g.inv[k] + p.qty >= target) { pick = (int)j; break; }  // smallest pack that reaches target
                    pick = (int)j;                                               // otherwise the largest that fits
                }
                if (pick < 0 || !A.g.buyPack(k, pick)) break;
            }
        }
        // Staff: hire once there is a comfortable cushion.
        if (!A.g.staff[0] && A.g.cash > 150) A.g.toggleStaff(0);
        if (!A.g.staff[1] && A.g.cash > 320) A.g.toggleStaff(1);
        // Upgrades: buy the first affordable item on the wishlist, keeping a buffer.
        const int wish[] = {0, 2, 3, 5, 1, 4, 6, 7, 9, 10, 11, 8, 12};
        for (int idx : wish) {
            if (A.g.owned[idx]) continue;
            double p = upgrades()[idx].price;
            double buf = locations()[A.g.location].rent + A.g.dailyWages() + 15.0;
            if (A.g.cash - p > buf) A.g.buyUpgrade(idx);
            break;
        }
    };

    printf("[playtest] === ledger ===\n");
    printf("day  w  temp cust miss sold price revenue stockUsed lost  rent wages mktg earnings    cash   sat\n");
    double cashAfter = 0.0;
    auto printLedger = [&]() {
        for (const auto& r : A.g.history) {
            printf("%3d %2d %4d %4d %4d %4d %5.2f %7.2f %9.2f %5.2f %5.0f %5.0f %4.0f %8.2f %7.2f %4.0f%s\n", r.day,
                   r.weather, r.temp, r.customers, r.missed, r.sold, r.price, r.revenue, r.stockUsed, r.stockLost,
                   r.rent, r.wages, r.marketing, r.earnings, r.cashAfter, r.satisfaction, r.record ? " REC" : "");
        }
    };
    for (int d = 0; d < 29; d++) {
        // pick today's stand by expected profit (weather-driven)
        {
            int best = A.g.location;
            double bestScore = -1e9;
            for (size_t i = 0; i < locations().size(); i++) {
                double rent = locations()[i].rent;
                if ((int)i != A.g.location && A.g.cash < rent + 5.0) continue;
                double c = 12.0 * locations()[i].traffic * A.g.weatherMul(A.g.weather) * A.g.tempMul(A.g.temp) *
                           std::exp(-2.2 * (A.g.price - 1.0)) * (0.45 + A.g.satisfaction / 127.0) *
                           (0.65 + 0.5 * A.g.taste(A.g.temp)) * A.g.sumDemandMul() * (1.0 - A.g.missRateBase());
                double score = c * (A.g.price - A.g.costPerCup()) - rent - A.g.dailyWages();
                if (score > bestScore) { bestScore = score; best = (int)i; }
            }
            if (best != A.g.location && A.g.cash >= locations()[best].rent) A.g.setLocation(best);
        }
        restock();
        A.tab = 0;
        startDay();
        A.animT = DAY_ANIM_SECS;
        A.screen = SCR_RESULTS;
        if (A.g.day == 5) shot("day5_results");
        if (A.g.day == 10) shot("day10_results");
        if (A.g.day == 14) shot("day14_results");
        if (A.g.day == 20) shot("day20_results");
        if (A.g.day == 25) shot("day25_results");
        if (A.g.day == 30) shot("day30_results");
        nextDay();
        if (A.screen != SCR_MAIN) { printf("[playtest] bankrupt during campaign on day %d!\n", A.g.day); break; }
        if (A.g.day == 8) { A.tab = 5; shot("day8_stats"); A.tab = 0; }
        if (A.g.day == 22) { A.tab = 5; shot("day22_stats"); A.tab = 0; }
        if (A.g.day == 31) shot("day31_main");
    }
    printLedger();
    printf("[playtest] final: company=%s day=%d cash=%.2f loc=%s owns=%d staff=%d history=%zu\n", A.g.company.c_str(),
           A.g.day, A.g.cash, locations()[A.g.location].name, [&] { int c = 0; for (bool b : A.g.owned) c += b; return c; }(),
           [&] { int c = 0; for (int i = 0; i < 2; i++) c += A.g.staff[i] ? 1 : 0; return c; }(), A.g.history.size());

    // 10. save / load roundtrip
    doSave(1);
    GameState loaded;
    bool okLoad = loaded.load(A.saveDir + "/slot2.sav");
    printf("[playtest] save/load roundtrip: ok=%d company=%s day=%d cash=%.2f loc=%d inv=%d,%d,%d,%d\n", okLoad,
           loaded.company.c_str(), loaded.day, loaded.cash, loaded.location, loaded.inv[0], loaded.inv[1], loaded.inv[2],
           loaded.inv[3]);
    A.g = loaded;
    A.slotSel = 1;
    A.screen = SCR_MAIN;
    A.tab = 5;
    shot("loaded_slot2_stats");

    // 11. bankruptcy scenario (state forced for the test)
    startNewCareer("Broke Co", 7ULL);
    A.g.inv[LEMONS] = 0; A.g.inv[SUGAR] = 0; A.g.inv[ICE] = 0; A.g.inv[CUPS] = 0;
    A.g.setLocation(1);              // Park, rent $10
    A.g.buyUpgrade(0);               // $49.99 -> cash ~ $0.01
    A.result = A.g.runDay();         // no stock -> 0 revenue, -$10 rent
    A.screen = SCR_RESULTS;
    shot("bankrupt_results");
    nextDay();
    printf("[playtest] bankruptcy test: screen=%d cash=%.2f (expect screen=6 bankrupt, cash<0)\n", A.screen, A.g.cash);
    shot("bankrupt");

    // 12. back to title
    A.screen = SCR_TITLE;
    shot("title_again");
    printf("[playtest] done, %d screenshots in %s\n", shotN, dir.c_str());
    return 0;
}

// ---------------------------------------------------------------- movie recorder
// Renders a scripted, sped-up gameplay clip frame by frame (30 fps) into BMPs.
static int runMovie(const std::string& dir, double seconds) {
    // Renders the 10-second fast-forwarded playthrough clip:
    // original main menu -> supplies before Day 2 -> full Day 2 animation (13x) -> original results.
    (void)seconds;
    std::error_code ec;
    fs::create_directories(dir, ec);
    A.manualTime = true;
    const double FPS = 30.0;
    int frameN = 0;
    Uint32 clock = gNow ? gNow : 1000;
    auto tick = [&]() { clock += (Uint32)(1000.0 / FPS); gNow = clock; };
    auto saveFrame = [&]() {
        char p[512];
        std::snprintf(p, sizeof(p), "%s/f_%05d.bmp", dir.c_str(), frameN);
        drawFrame();
        saveShot(p);
        frameN++;
    };
    auto hold = [&](double secs) {
        int n = std::max(1, (int)std::lround(secs * FPS));
        for (int i = 0; i < n; i++) { tick(); saveFrame(); }
    };

    // 1.0 s: exact original main menu (slot list).
    gOverrideSprite = "920";
    A.screen = SCR_TITLE;
    hold(1.0);

    // 1.2 s: exact original Supplies tab just before starting Day 2.
    gOverrideSprite = "923";
    hold(1.2);

    // 6.0 s: exact original Day 2 animation (walking, queueing, selling), ~13x speed.
    gOverrideSprite.clear();
    gDayReplay.open();
    double dur = gDayReplay.ok ? gDayReplay.duration() : 79.754;
    A.screen = SCR_DAY;
    const int nDay = (int)std::lround(6.0 * FPS);
    for (int i = 0; i < nDay; i++) {
        double p = (double)(i + 1) / nDay;
        A.animT = dur * p;
        tick();
        saveFrame();
    }

    // 1.8 s: exact original Yesterday's Results screen.
    gOverrideSprite = "922";
    A.screen = SCR_RESULTS;
    hold(1.8);

    printf("[movie] frames=%d fps=%.0f duration=%.2fs dir=%s\n", frameN, FPS, frameN / FPS, dir.c_str());
    return 0;
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv) {
    std::string playtestDir, movieDir;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--playtest" && i + 1 < argc) playtestDir = argv[++i];
        else if (a == "--movie" && i + 1 < argc) movieDir = argv[++i];
        else if (a == "--version") { printf("lemonade-tycoon-native 1.0\n"); return 0; }
        else if (a == "--help") {
            printf("lemonade-tycoon-native [--playtest DIR] [--movie DIR]\n  Native rewrite of Lemonade Tycoon (2002).\n");
            return 0;
        }
    }
    bool headlessPlaytest = !playtestDir.empty() || !movieDir.empty();

    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
    if (TTF_Init() != 0) { fprintf(stderr, "TTF_Init: %s\n", SDL_GetError()); return 1; }

    Uint32 wflags = SDL_WINDOW_RESIZABLE | (headlessPlaytest ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    A.assetsDir = findAssetsDir();
    gAssetScale = readAssetScale(A.assetsDir);
    gRenderScale = gAssetScale;
    int outW = W * gRenderScale, outH = H * gRenderScale;
    int winW = gRenderScale > 1 ? outW : (headlessPlaytest ? W : 960);
    int winH = gRenderScale > 1 ? outH : (headlessPlaytest ? H : 720);
    bool fullscreenLogical = false;
    if (gRenderScale > 1) wflags = headlessPlaytest ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN;
    if (!headlessPlaytest && gRenderScale > 1) {
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0 && (outW > dm.w || outH > dm.h)) {
            // 4K-width 4:3 canvas (3840x2880) is taller than a 16:9 display:
            // fullscreen it and let SDL letterbox the 640x480 logical canvas.
            fullscreenLogical = true;
            wflags = SDL_WINDOW_FULLSCREEN_DESKTOP;
            winW = dm.w; winH = dm.h;
        }
    }
    if (fullscreenLogical) SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    WIN = SDL_CreateWindow("Lemonade Tycoon — native", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           winW, winH, wflags);
    if (!WIN) { fprintf(stderr, "CreateWindow: %s\n", SDL_GetError()); return 1; }
    R = SDL_CreateRenderer(WIN, -1, headlessPlaytest ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!R) R = SDL_CreateRenderer(WIN, -1, SDL_RENDERER_SOFTWARE);
    if (fullscreenLogical) {
        SDL_RenderSetLogicalSize(R, W, H);
        gEventDiv = 1;
    } else if (gRenderScale > 1) {
        SDL_RenderSetScale(R, (float)gRenderScale, (float)gRenderScale);
        gEventDiv = gRenderScale;
    } else {
        SDL_RenderSetLogicalSize(R, W, H);
        gEventDiv = 1;
    }

    scanSprites();
    {
        const char* dd = SDL_getenv("LT_DATA_DIR");
        if (dd && *dd) A.saveDir = dd;
        else {
            const char* xdg = SDL_getenv("XDG_DATA_HOME");
            std::string base = (xdg && *xdg) ? std::string(xdg) : std::string(SDL_getenv("HOME") ? SDL_getenv("HOME") : ".") + "/.local/share";
            A.saveDir = base + "/lemonade-tycoon-native";
        }
    }
    refreshSlots();
    gNow = SDL_GetTicks();

    if (headlessPlaytest) {
        int rc = !movieDir.empty() ? runMovie(movieDir, 10.0) : runPlaytest(playtestDir);
        SDL_DestroyRenderer(R);
        SDL_DestroyWindow(WIN);
        TTF_Quit();
        SDL_Quit();
        return rc;
    }

    Uint32 last = SDL_GetTicks();
    while (!gQuit) {
        gNow = SDL_GetTicks();
        double dt = (gNow - last) / 1000.0;
        last = gNow;

        gClick = false;
        gKey = SDLK_UNKNOWN;
        gTextInput.clear();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT: gQuit = true; break;
                case SDL_MOUSEMOTION: gMX = e.motion.x / gEventDiv; gMY = e.motion.y / gEventDiv; break;
                case SDL_MOUSEBUTTONDOWN:
                    if (e.button.button == 1) { gClick = true; gMX = e.button.x / gEventDiv; gMY = e.button.y / gEventDiv; }
                    break;
                case SDL_KEYDOWN:
                    if (e.key.repeat) break;
                    gKey = e.key.keysym.sym;
                    if (A.screen == SCR_DAY && (gKey == SDLK_SPACE || gKey == SDLK_RETURN)) A.animT = DAY_ANIM_SECS;
                    else if (A.screen == SCR_TITLE && (gKey == SDLK_RETURN || gKey == SDLK_SPACE)) {
                        refreshSlots(); A.screen = SCR_SLOTS; A.slotsFromMain = false; A.loadMode = false;
                    }
                    break;
                case SDL_TEXTINPUT:
                    if (A.screen == SCR_NAME) {
                        std::string t = e.text.text;
                        for (char c : t) {
                            if ((unsigned char)c >= 32 && (unsigned char)c < 127 && A.nameInput.size() < 20) A.nameInput += c;
                        }
                    }
                    break;
            }
        }
        // screen-specific key handling that needs the click state too
        if (A.screen == SCR_NAME) {
            if (gKey == SDLK_BACKSPACE && !A.nameInput.empty()) A.nameInput.pop_back();
            else if (gKey == SDLK_ESCAPE) A.screen = SCR_SLOTS;
            else if (gKey == SDLK_RETURN && !A.nameInput.empty()) { startNewCareer(A.nameInput, (uint64_t)gNow * 2654435761ULL + 12345); doSave(A.slotSel); }
            gKey = SDLK_UNKNOWN;
        }
        // clicking the title advances too
        if (A.screen == SCR_TITLE && gClick) {
            gClick = false;
            refreshSlots(); A.screen = SCR_SLOTS; A.slotsFromMain = false; A.loadMode = false;
        }
        if (A.screen == SCR_DAY) {
            A.animT += dt;
            bool skipClick = gClick && gMX >= 530 && gMX <= 612 && gMY >= 333 && gMY <= 363;
            bool skipKey = (gKey == SDLK_SPACE || gKey == SDLK_RETURN || gKey == SDLK_ESCAPE);
            if (skipClick || skipKey) { gClick = false; gKey = SDLK_UNKNOWN; A.screen = SCR_RESULTS; }
        } else if (A.screen == SCR_RESULTS) {
            if (gKey == SDLK_SPACE || gKey == SDLK_RETURN) { gKey = SDLK_UNKNOWN; nextDay(); }
        } else {
            handleKeys();
        }

        drawFrame();
        SDL_RenderPresent(R);
        if (A.screen == SCR_TITLE || A.screen == SCR_SLOTS || A.screen == SCR_NAME || A.screen == SCR_BANKRUPT) SDL_Delay(15);
    }

    SDL_DestroyRenderer(R);
    SDL_DestroyWindow(WIN);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
