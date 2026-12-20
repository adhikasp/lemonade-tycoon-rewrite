// main.cpp — Lemonade Tycoon (native SDL2 rewrite, 2026).
// Game rules and look re-implemented from the 2002 Hexacto PC release used as reference.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <png.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <vector>

#include "data.h"
#include "game.h"
#include "festival.h"
#include "festival_policy.h"
#include "save.h"
#include "replay.h"
#include "mcp_game.h"
#include "mcp_transport.h"

namespace fs = std::filesystem;
using namespace lt;

// ---------------------------------------------------------------- globals
static SDL_Window* WIN = nullptr;
static SDL_Renderer* R = nullptr;
static int gMX = 0, gMY = 0;
static bool gClick = false;
static SDL_Keycode gKey = SDLK_UNKNOWN;
static bool gQuit = false;
static Uint64 gNow = 0;
static std::string gTextInput;
static std::string gOverrideSprite;
static int gAssetScale = 1;
static int gRenderScale = 1;
static SDL_ScaleMode gTextureScale = SDL_SCALEMODE_NEAREST;
using SurfacePtr = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

enum Screen { SCR_TITLE, SCR_SLOTS, SCR_NAME, SCR_MAIN, SCR_DAY, SCR_RESULTS, SCR_BANKRUPT,
              SCR_MODE, SCR_FSLOTS, SCR_FEST };

struct SlotInfo { bool exists = false; std::string name; int day = 0; double cash = 0; };

struct App {
    GameState g;
    int screen = SCR_TITLE;
    int tab = 0;
    int slotSel = 0;
    std::string nameInput;
    std::string saveDir, assetsDir;
    std::string toast;
    Uint64 toastUntil = 0;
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

static std::string exeDir() {
    const char* p = SDL_GetBasePath();
    return p ? p : ".";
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
    SDL_Surface* out = SDL_CreateSurface(static_cast<int>(image.width), static_cast<int>(image.height), SDL_PIXELFORMAT_ABGR8888);
    if (out) {
        for (png_uint_32 y = 0; y < image.height; y++)
            std::memcpy((char*)out->pixels + y * out->pitch, buf.data() + (size_t)y * image.width * 4, (size_t)image.width * 4);
        // Magenta (255,0,255) is the original game's transparent colour.
        for (png_uint_32 y = 0; y < image.height; y++) {
            unsigned char* row = (unsigned char*)out->pixels + y * out->pitch;
            for (png_uint_32 x = 0; x < image.width; x++) {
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
        const SurfacePtr surface{loadPngSurface(fit->second), SDL_DestroySurface};
        if (surface) {
            t = SDL_CreateTextureFromSurface(R, surface.get());
            if (t) SDL_SetTextureScaleMode(t, gTextureScale);
        }
    }
    gTexCache[key] = t;
    return t;
}

// Draw sprite fitted (aspect preserved) inside the box, centred.
// Draw sprite filling the box exactly (used for 640x480 backdrops).
static void drawSpriteFill(const std::string& key, int x, int y, int w, int h) {
    SDL_Texture* t = tex(key);
    if (!t) return;
    SDL_FRect dst{float(x), float(y), float(w), float(h)};
    SDL_RenderTexture(R, t, nullptr, &dst);
}

// The SDL layer only uploads frames; all parsing and seeking live in Replay.
class DayReplayView {
public:
    bool open() {
        if (tried_) return replay_.has_value() && texture_;
        tried_ = true;
        auto path = fs::path(A.assetsDir) / "day_replay.bin";
        if (!fs::exists(path)) path = path.parent_path().parent_path() / "day_replay.bin";
        std::ifstream in(path, std::ios::binary);
        if (!in) { std::println(stderr, "[day] missing {}", path.string()); return false; }
        std::error_code error;
        const auto size = fs::file_size(path, error);
        if (error || size > 128 * 1024 * 1024) { std::println(stderr, "[day] replay exceeds size limit"); return false; }
        std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>{in}, {});
        auto decoded = Replay::decode(std::move(bytes));
        if (!decoded) { std::println(stderr, "[day] invalid replay data"); return false; }
        replay_.emplace(std::move(*decoded));
        texture_.reset(SDL_CreateTexture(R, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING,
                                        replay_->width(), replay_->height()));
        if (texture_) SDL_SetTextureScaleMode(texture_.get(), gTextureScale);
        return static_cast<bool>(texture_);
    }

    double duration() { return open() ? replay_->duration() : 79.754; }

    bool draw(double seconds) {
        if (!open()) return false;
        const auto frame = replay_->frameAt(seconds);
        if (!frame) { std::println(stderr, "[day] invalid replay frame"); releaseTexture(); return false; }
        SDL_UpdateTexture(texture_.get(), nullptr, frame->data(), replay_->width() * 3);
        SDL_FRect dst{0, 0, float(replay_->width()), float(replay_->height())};
        SDL_RenderTexture(R, texture_.get(), nullptr, &dst);
        return true;
    }

    void releaseTexture() { texture_.reset(); }

private:
    bool tried_ = false;
    std::optional<Replay> replay_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
};
static DayReplayView gDayReplay;

// ---------------------------------------------------------------- drawing primitives
static void setCol(SDL_Color c, int a = 255) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, (Uint8)a); }
static void fillRect(int x, int y, int w, int h, SDL_Color c) { setCol(c); SDL_FRect r{float(x), float(y), float(w), float(h)}; SDL_RenderFillRect(R, &r); }
// ---------------------------------------------------------------- immediate-mode widgets
static bool hovering(int x, int y, int w, int h) { return gMX >= x && gMX < x + w && gMY >= y && gMY < y + h; }

static bool hit(int x, int y, int w, int h) {
    if (hovering(x, y, w, h) && gClick) { gClick = false; return true; }
    return false;
}

static void msg(const std::string& s) {
    A.toast = s;
    A.toastUntil = gNow + 3000;
}

// ---------------------------------------------------------------- save slots
static bool loadCareer(const fs::path& path) {
    auto loaded = loadGame(path);
    if (!loaded) return false;
    A.g = std::move(*loaded);
    return true;
}

static void refreshSlots() {
    for (int i = 0; i < 3; i++) {
        std::string p = A.saveDir + "/slot" + std::to_string(i + 1) + ".sav";
        SlotInfo si;
        if (auto meta = loadSaveHeader(p)) si = {true, std::move(meta->name), meta->day, meta->cash};
        A.slots[i] = si;
    }
}

static void ensureDataDir() {
    std::error_code ec;
    fs::create_directories(A.saveDir, ec);
}

static fs::path slotPath(int slot) {
    return fs::path(A.saveDir) / ("slot" + std::to_string(slot + 1) + ".sav");
}

static bool doSave(int slot) {
    ensureDataDir();
    if (!saveGame(slotPath(slot), A.g)) {
        msg("Could not write save file!");
        return false;
    }
    A.slotSel = slot;
    refreshSlots();
    msg("Saved to slot " + std::to_string(slot + 1));
    return true;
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

// Festival Week state. It lives beside, and never inside, the Classic GameState.
static fest::Config gFC = fest::defaultConfig();
static fest::State gFS;
static fest::Plan gDraft;
static bool gFActive = false;
static int gFSlot = 1;
static void festEnter(const fest::State& s, int slot);
static void festSave();
static bool festNewWeek(std::uint64_t seed);

// Opt-in evidence capture for MCP-driven Festival play: LT_FESTIVAL_SHOT_DIR=/dir writes one BMP per
// state change (rendered from the live window state, never from a separate simulation).
static int gMcpShotsPending = 0;
static int gMcpShotSeq = 0;

static mcp::FestivalPort& festivalPort() {
    static mcp::FestivalPort port{
        .cfg = gFC,
        .state = gFS,
        .active = [] { return gFActive && A.screen == SCR_FEST; },
        .start = [](std::uint64_t seed) { return festNewWeek(seed ? seed : (std::uint64_t)SDL_GetTicks() * 2654435761ULL + 12345); },
        .save = [] { festSave(); return true; },
        .touched = [] { ++gMcpShotsPending; gDraft = gFS.phase == fest::Phase::Ready ? gFS.plan : fest::defaultPlan(gFC, gFS); }};
    return port;
}

static mcp::GamePort liveGamePort() {
    return {
        .state = A.g,
        .phase = [] {
            using mcp::Phase;
            switch (A.screen) {
                case SCR_TITLE: case SCR_MODE: return Phase::title;
                case SCR_SLOTS: return A.slotsFromMain ? Phase::setup : Phase::title;
                case SCR_NAME: return Phase::setup;
                case SCR_MAIN: return Phase::planning;
                case SCR_DAY: return Phase::animation;
                case SCR_RESULTS: return Phase::results;
                case SCR_BANKRUPT: return Phase::bankrupt;
                default: return Phase::setup;
            }
        },
        .newCareer = [](std::string_view name, std::uint64_t seed) {
            ensureDataDir();
            for (int i = 0; i < 3; ++i) {
                std::error_code error;
                const auto entry = fs::symlink_status(slotPath(i), error);
                if (entry.type() != fs::file_type::not_found ||
                    (error && error != std::errc::no_such_file_or_directory)) continue;
                auto game = A.g;
                game.reset(std::string(name), seed ? seed : SDL_GetTicks() * 2654435761ULL + 12345);
                if (!saveGame(slotPath(i), game)) return false;
                A.g = std::move(game);
                A.slotSel = i;
                A.screen = SCR_MAIN;
                A.tab = 0;
                A.animT = 0;
                A.slotsFromMain = A.loadMode = false;
                refreshSlots();
                return true;
            }
            return false;
        },
        .loadSlot = [](int slot) {
            if (!loadCareer(slotPath(slot - 1))) return false;
            A.slotSel = slot - 1;
            A.screen = SCR_MAIN;
            A.tab = 0;
            A.animT = 0;
            A.slotsFromMain = A.loadMode = false;
            return true;
        },
        .save = [] { return doSave(A.slotSel); },
        .sell = [] {
            startDay();
            A.screen = SCR_RESULTS; // Same result as skipping the watch-only animation.
        },
        .nextMorning = [] { nextDay(); },
        .festival = &festivalPort()
    };
}

constexpr double DAY_ANIM_SECS = 2.6;

// ---------------------------------------------------------------- frame (original 2002 layouts)
#include "original_ui.inc"
#include "festival_ui.inc"
static void drawFrame() {
    if (!gOverrideSprite.empty()) { drawSpriteFill(gOverrideSprite, 0, 0, W, H); return; }
    if (A.screen == SCR_MODE || A.screen == SCR_FSLOTS || A.screen == SCR_FEST) { festDrawScreen(); return; }
    drawOriginalFrame();
}

[[nodiscard]] static bool saveShot(const fs::path& path) {
    const SurfacePtr captured{SDL_RenderReadPixels(R, nullptr), SDL_DestroySurface};
    const SurfacePtr argb{captured ? SDL_ConvertSurface(captured.get(), SDL_PIXELFORMAT_ARGB8888) : nullptr,
                          SDL_DestroySurface};
    if (!argb || !SDL_SaveBMP(argb.get(), path.string().c_str())) {
        std::println(stderr, "Could not capture {}: {}", path.string(), SDL_GetError());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- global key handling
static void handleKeys() {
    if (gKey == SDLK_UNKNOWN) return;
    SDL_Keycode k = gKey;
    gKey = SDLK_UNKNOWN;
    if (A.screen == SCR_MODE || A.screen == SCR_FSLOTS || A.screen == SCR_FEST) { festKey(k); return; }
    switch (A.screen) {
        case SCR_TITLE:
            if (k == SDLK_RETURN || k == SDLK_SPACE) { FU.menuSel = 0; A.screen = SCR_MODE; }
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
            else if (k == SDLK_S) doSave(A.slotSel);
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
    bool screenshotsOk = true;
    auto shot = [&](const std::string& name) {
        char nm[64];
        std::snprintf(nm, sizeof(nm), "%02d_%s.bmp", ++shotN, name.c_str());
        drawFrame();
        if (!saveShot(fs::path(dir) / nm)) screenshotsOk = false;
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
    auto roundTrip = loadGame(A.saveDir + "/slot2.sav");
    const bool okLoad = roundTrip.has_value();
    if (roundTrip) loaded = std::move(*roundTrip);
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

    const bool bankruptcyOk = A.screen == SCR_BANKRUPT && A.g.bankrupt();

    // 12. back to title
    A.screen = SCR_TITLE;
    shot("title_again");
    printf("[playtest] done, %d screenshots in %s\n", shotN, dir.c_str());
    return screenshotsOk && okLoad && bankruptcyOk && shotN == 27 ? 0 : 1;
}

// ---------------------------------------------------------------- festival playtest driver
// Deterministic Festival Week capture: same handlers and keys the UI uses, disposable saves,
// no MCP listener. Writes BMPs for the PR evidence; exits non-zero on any failed expectation.
static int runFestPlaytest(const std::string& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    A.manualTime = true;
    int n = 0;
    bool ok = true;
    auto shot = [&](const char* name) {
        char nm[64];
        std::snprintf(nm, sizeof nm, "f%02d_%s.bmp", ++n, name);
        drawFrame();
        if (!saveShot(fs::path(dir) / nm)) ok = false;
        SDL_RenderPresent(R);
    };
    auto expect = [&](bool c, const char* what) { if (!c) { std::println(stderr, "[festival-playtest] FAILED: {}", what); ok = false; } };
    auto play = [&](fest::Policy pol) {   // one full day with a scripted policy
        gDraft = fest::decide(gFC, gFS, pol);
        festCommit(); festKey(SDLK_RETURN); festKey(SDLK_S);   // commit, open, skip to close
    };
    festRefreshSlots();
    A.screen = SCR_MODE; FU.menuSel = 0; shot("mode_chooser");
    festKey(SDLK_RIGHT); expect(FU.menuSel == 1, "arrow keys move the mode choice"); shot("mode_festival_selected");
    festKey(SDLK_RETURN); expect(A.screen == SCR_FSLOTS, "Enter opens the remake slots"); shot("remake_slots");

    // Day 1 morning and a draft with a visible cost preview.
    expect(festNewWeek(2026), "new week starts in an empty slot");
    shot("morning_brief");
    festAdjust(FF_LEMON_BUY, +1); festAdjust(FF_LEMON_BUY, +1); festAdjust(FF_SUGAR_BUY, +1);
    festAdjust(FF_ICE_BUY, +1); festAdjust(FF_CUP_BUY, +1); festAdjust(FF_CUP_BUY, +1);
    festAdjust(FF_LOC, +1);
    shot("draft_cost_station");
    festAdjust(FF_LOC, -1);
    festCommit(); expect(gFS.phase == fest::Phase::Ready, "commit moves to Ready");
    const int cashCommitted = gFS.cash;
    shot("committed");
    festKey(SDLK_RETURN); expect(gFS.phase == fest::Phase::Open, "Enter opens the stand");
    festKey(SDLK_SPACE); festKey(SDLK_SPACE);
    expect(gFS.blocksDone == 2, "two blocks watched");
    shot("rush_watching");
    festKey(SDLK_S); expect(gFS.phase == fest::Phase::Report, "skip finishes the day");
    shot("day_report");
    const int day = gFS.day;
    festKey(SDLK_RETURN); festNextMorning(); festNextMorning();   // repeated advance must not skip a morning
    expect(gFS.day == day + 1 && gFS.phase == fest::Phase::Planning, "no duplicate Next Morning");
    (void)cashCommitted;

    // Rough day: price far above what customers expect.
    gDraft = fest::defaultPlan(gFC, gFS); gDraft.priceCents = 300;
    festCommit(); festKey(SDLK_RETURN); festKey(SDLK_S);
    shot("rough_day_report");

    // Finale-locked location: find a seed where the festival gets booked, then show Day 7.
    uint64_t finaleSeed = 0;
    for (uint64_t sd = 1; sd < 400 && !finaleSeed; ++sd) {
        auto t = fest::newGame(gFC, sd);
        while (t.day < gFC.festivalDay && t.phase == fest::Phase::Planning) {
            auto p = fest::decide(gFC, t, fest::Policy::FestivalBet);
            if (!fest::commit(gFC, t, p) || !fest::open(gFC, t) || !fest::skip(gFC, t) || !fest::next(gFC, t)) break;
        }
        if (t.phase == fest::Phase::Planning && t.day == gFC.festivalDay && t.festival == fest::FestivalStatus::Booked) finaleSeed = sd;
    }
    expect(finaleSeed != 0, "found a seed that books the finale");
    gFS = fest::newGame(gFC, finaleSeed);
    while (gFS.day < gFC.festivalDay) { festRedraft(); play(fest::Policy::FestivalBet); festKey(SDLK_RETURN); }
    festRedraft(); gDraft.location = fest::Station;
    shot("locked_location_finale_day");
    gDraft = fest::defaultPlan(gFC, gFS);
    shot("finale_morning");
    play(fest::Policy::FestivalBet);
    shot("finale_report");
    festKey(SDLK_RETURN);
    expect(gFS.phase == fest::Phase::Finished, "week finishes after day 7");
    shot("week_complete");

    // A week that misses: stay home with an empty stand.
    gFS = fest::newGame(gFC, 77);
    while (gFS.phase != fest::Phase::Finished) { festRedraft(); play(fest::Policy::Idle); festKey(SDLK_RETURN); }
    shot("week_missed_idle");
    festKey(SDLK_R); expect(gFS.phase == fest::Phase::Planning && gFS.seed == 77 && gFS.day == 1, "retry same seed restarts day 1");

    // Mouse path: one day played with clicks only. The click is delivered the way the event loop
    // delivers it (pointer position + gClick), so hit-testing and button actions are the real ones;
    // SDL's own event decoding is not exercised here.
    expect(festNewWeek(5), "mouse week starts");
    auto clickLabel = [&](const char* label, int nth = 0) {
        drawFrame();   // registers this frame's buttons
        int seen = 0;
        for (const auto& b : gFestBtns) {
            if (b.label.rfind(label, 0) != 0 || !b.enabled) continue;
            if (seen++ != nth) continue;
            gMX = b.x + b.w / 2; gMY = b.y + b.h / 2; gClick = true;
            drawFrame();
            gClick = false;
            return true;
        }
        return false;
    };
    const auto before = gDraft;
    expect(clickLabel("+", 1), "a + button is on screen");
    expect(gDraft.buy != before.buy || gDraft.recipe != before.recipe || gDraft.location != before.location || gDraft.priceCents != before.priceCents,
           "clicking + changes the draft");
    expect(clickLabel("COMMIT") && gFS.phase == fest::Phase::Ready, "mouse: commit");
    expect(clickLabel("UNDO") && gFS.phase == fest::Phase::Planning, "mouse: undo");
    expect(clickLabel("COMMIT") && gFS.phase == fest::Phase::Ready, "mouse: commit again");
    expect(clickLabel("OPEN STAND") && gFS.phase == fest::Phase::Open, "mouse: open");
    expect(clickLabel("WATCH NEXT") && gFS.blocksDone == 1, "mouse: watch one block");
    expect(clickLabel("SKIP TO CLOSE") && gFS.phase == fest::Phase::Report, "mouse: skip");
    const int mday = gFS.day;
    expect(clickLabel("NEXT MORNING") && gFS.day == mday + 1, "mouse: next morning");
    gMX = 5; gMY = 5;   // a click on empty space must do nothing
    gClick = true; drawFrame(); gClick = false;
    expect(gFS.day == mday + 1 && gFS.phase == fest::Phase::Planning, "stray click is harmless");
    A.screen = SCR_TITLE;
    std::println("[festival-playtest] {} screenshots in {}", n, dir);
    return ok ? 0 : 1;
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
    bool framesOk = true;
    Uint64 clock = gNow ? gNow : 1000;
    auto tick = [&]() { clock += (Uint32)(1000.0 / FPS); gNow = clock; };
    auto saveFrame = [&]() {
        char p[512];
        std::snprintf(p, sizeof(p), "%s/f_%05d.bmp", dir.c_str(), frameN);
        drawFrame();
        if (framesOk && !saveShot(p)) framesOk = false;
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
    const double dur = gDayReplay.duration();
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
    return framesOk && frameN == 300 ? 0 : 1;
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv) {
    std::string playtestDir, movieDir, festDir;
    fs::path mcpSocket = mcp::defaultSocket();
    bool mcpEnabled = true, mcpBridge = false, explicitSocket = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--playtest" && i + 1 < argc) playtestDir = argv[++i];
        else if (a == "--movie" && i + 1 < argc) movieDir = argv[++i];
        else if (a == "--festival-playtest" && i + 1 < argc) festDir = argv[++i];
        else if (a == "--mcp-stdio") mcpBridge = true;
        else if (a == "--no-mcp") mcpEnabled = false;
        else if (a == "--mcp-socket" && i + 1 < argc) { mcpSocket = argv[++i]; explicitSocket = true; }
        else if (a == "--version") { printf("lemonade-tycoon-native 1.0\n"); return 0; }
        else if (a == "--help") {
            std::println("lemonade-tycoon-native [--playtest DIR] [--movie DIR]\n"
                         "  --mcp-stdio       Connect an MCP client to the running game.\n"
                         "  --mcp-socket PATH Use an alternate private Unix socket.\n"
                         "  --no-mcp          Play without the local MCP server.\n"
                         "  --festival-playtest DIR  Capture the Festival Week screens (no MCP).");
            return 0;
        } else { std::println(stderr, "Unknown or incomplete option: {}", a); return 2; }
    }
    if (mcpBridge) return mcp::stdioBridge(mcpSocket);
    bool headlessPlaytest = !playtestDir.empty() || !movieDir.empty() || !festDir.empty();

    if (!SDL_Init(SDL_INIT_VIDEO)) { std::println(stderr, "SDL_Init: {}", SDL_GetError()); return 1; }
    struct SdlLifetime { ~SdlLifetime() { SDL_Quit(); } } sdl;

    SDL_WindowFlags flags = headlessPlaytest ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE;
    A.assetsDir = findAssetsDir();
    gAssetScale = readAssetScale(A.assetsDir);
    gRenderScale = gAssetScale;
    const int outW = W * gRenderScale, outH = H * gRenderScale;
    int winW = gRenderScale > 1 ? outW : (headlessPlaytest ? W : 960);
    int winH = gRenderScale > 1 ? outH : (headlessPlaytest ? H : 720);
    bool fullscreenLogical = false;
    if (gRenderScale > 1 && !headlessPlaytest) {
        flags = 0;
        if (const auto* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
            mode && (outW > mode->w || outH > mode->h)) {
            fullscreenLogical = true;
            flags = SDL_WINDOW_FULLSCREEN;
            winW = mode->w;
            winH = mode->h;
            gTextureScale = SDL_SCALEMODE_LINEAR;
        }
    }

    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
        SDL_CreateWindow("Lemonade Tycoon — native", winW, winH, flags), SDL_DestroyWindow};
    WIN = window.get();
    if (!WIN) { std::println(stderr, "CreateWindow: {}", SDL_GetError()); return 1; }

    auto* created = SDL_CreateRenderer(WIN, headlessPlaytest ? "software" : nullptr);
    if (!created && !headlessPlaytest) created = SDL_CreateRenderer(WIN, "software");
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{created, SDL_DestroyRenderer};
    R = renderer.get();
    if (!R) { std::println(stderr, "CreateRenderer: {}", SDL_GetError()); return 1; }
    if (!headlessPlaytest) SDL_SetRenderVSync(R, 1);
    if (fullscreenLogical || gRenderScale == 1) {
        if (!SDL_SetRenderLogicalPresentation(R, W, H, SDL_LOGICAL_PRESENTATION_LETTERBOX)) return 1;
    } else if (!SDL_SetRenderScale(R, float(gRenderScale), float(gRenderScale))) return 1;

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
        int rc = !festDir.empty() ? runFestPlaytest(festDir) : !movieDir.empty() ? runMovie(movieDir, 10.0) : runPlaytest(playtestDir);
        gDayReplay.releaseTexture();
        return rc;
    }

    mcp::GameProtocol protocol(liveGamePort());
    mcp::LocalServer mcpServer;
    if (mcpEnabled) {
        std::string error;
        if (mcpServer.start(mcpSocket, [&](std::string_view line) { return protocol.reply(line); }, error)) {
            std::println(stderr, "Lemonade MCP listening locally at {}", mcpSocket.string());
        } else {
            std::println(stderr, "Lemonade MCP unavailable: {}", error);
            if (explicitSocket) return 1;
        }
    }
    Uint64 last = SDL_GetTicks();
    bool textEditActive = false;
    while (!gQuit) {
        mcpServer.poll();
        const bool wantsText = A.screen == SCR_NAME;
        if (wantsText != textEditActive) {
            if (wantsText) SDL_StartTextInput(WIN);
            else SDL_StopTextInput(WIN);
            textEditActive = wantsText;
        }
        gNow = SDL_GetTicks();
        double dt = (gNow - last) / 1000.0;
        last = gNow;

        gClick = false;
        gKey = SDLK_UNKNOWN;
        gTextInput.clear();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            SDL_ConvertEventToRenderCoordinates(R, &e);
            switch (e.type) {
                case SDL_EVENT_QUIT: gQuit = true; break;
                case SDL_EVENT_MOUSE_MOTION: gMX = static_cast<int>(std::floor(e.motion.x)); gMY = static_cast<int>(std::floor(e.motion.y)); break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (e.button.button == 1) { gClick = true; gMX = static_cast<int>(std::floor(e.button.x)); gMY = static_cast<int>(std::floor(e.button.y)); }
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.repeat) break;
                    gKey = e.key.key;
                    if (A.screen == SCR_DAY && (gKey == SDLK_SPACE || gKey == SDLK_RETURN)) A.animT = DAY_ANIM_SECS;
                    else if (A.screen == SCR_TITLE && (gKey == SDLK_RETURN || gKey == SDLK_SPACE)) {
                        FU.menuSel = 0; A.screen = SCR_MODE; gKey = SDLK_UNKNOWN;
                    }
                    break;
                case SDL_EVENT_TEXT_INPUT:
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
            FU.menuSel = 0; A.screen = SCR_MODE;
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
        if (gMcpShotsPending > 0) {
            gMcpShotsPending = 0;
            if (const char* dir = SDL_getenv("LT_FESTIVAL_SHOT_DIR"); dir && *dir)
                (void)saveShot(fs::path(dir) / std::format("m_{:04}.bmp", ++gMcpShotSeq));
        }
        SDL_RenderPresent(R);
        if (A.screen == SCR_TITLE || A.screen == SCR_SLOTS || A.screen == SCR_NAME || A.screen == SCR_BANKRUPT) SDL_Delay(15);
    }

    gDayReplay.releaseTexture();
    return 0;
}
