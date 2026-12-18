// Original Lemonade Tycoon (2002 v1.1.4) screen layouts.
// Sprite IDs, slice states and positions come from the reference captures.
#include "glyphs.h"

static const SDL_Color PIX_WHITE = {247, 251, 247, 255};
static const SDL_Color PIX_YELLOW = {255, 253, 160, 255};
static const SDL_Color PIX_DARK = {0, 40, 12, 255};

static const PixelGlyph* pixFind(char f, char c) {
    for (const auto& g : kGlyphs)
        if (g.font[0] == f && g.font[1] == '\0' && g.ch == c) return &g;
    return nullptr;
}

static int pixWidth(char f, const std::string& s) {
    int w = 0;
    for (char c : s) {
        if (c == ' ') { w += 5; continue; }
        const PixelGlyph* g = pixFind(f, c);
        if (g) w += g->w + 1;
    }
    return w ? w - 1 : 0;
}

// x is left edge (align 0), centre (1) or right edge (2); yTop is top of the line box.
static int pixText(char f, const std::string& s, int x, int yTop, SDL_Color col, int align = 0) {
    int total = pixWidth(f, s);
    int cx = x;
    if (align == 1) cx = x - total / 2;
    else if (align == 2) cx = x - total;
    int boxH = (f == '0' && false) ? 7 : (f == 'A' ? 14 : (f == 'B' ? 5 : 7));
    int base = yTop + boxH;
    if (f == 'H') base = yTop + 14;   // heading font 048
    if (f == 'J') base = yTop + 5;    // font 049
    setCol(col, 255);
    for (char c : s) {
        if (c == ' ') { cx += 5; continue; }
        const PixelGlyph* g = nullptr;
        const char* fonts = nullptr;
        if (f == 'A') fonts = "045";
        else if (f == 'B') fonts = "046";
        else if (f == 'J') fonts = "049";
        else fonts = "048";
        for (const auto& q : kGlyphs) if (q.font[0] == fonts[0]) {
            if (!g) g = nullptr;
        }
        // find against the selected font family
        for (const auto& q : kGlyphs) {
            if (q.ch == c && q.font[0] == fonts[0] && q.font[1] == fonts[1] && q.font[2] == fonts[2]) { g = &q; break; }
        }
        if (!g) {
            // fallback: any font
            g = pixFind('0' + 0, c);
            if (!g) { cx += 4; continue; }
        }
        int gy = base + g->dy;
        for (int r = 0; r < g->h; r++) {
            uint32_t bits = g->rows[r];
            if (!bits) continue;
            for (int x2 = 0; x2 < g->w; ) {
                if (((bits >> x2) & 1u) == 0) { x2++; continue; }
                int x3 = x2;
                while (x3 < g->w && ((bits >> x3) & 1u)) x3++;
                SDL_Rect rc{cx + x2, gy + r, x3 - x2, 1};
                SDL_RenderFillRect(R, &rc);
                x2 = x3;
            }
        }
        cx += g->w + 1;
    }
    return total;
}

// Font helpers with names that read at call sites.
#define T45(s,x,y,c) pixText('A', s, x, y, c, 0)
#define T45R(s,x,y,c) pixText('A', s, x, y, c, 2)
#define T45C(s,x,y,c) pixText('A', s, x, y, c, 1)
#define T46(s,x,y,c) pixText('B', s, x, y, c, 0)
#define T49(s,x,y,c) pixText('J', s, x, y, c, 0)
#define T49C(s,x,y,c) pixText('J', s, x, y, c, 1)
#define T48(s,x,y,c) pixText('H', s, x, y, c, 0)

static void drawSlice(const std::string& key, int state, int nstates, int x, int y) {
    SDL_Texture* t = tex(key);
    if (!t) return;
    int w = 0, h = 0;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    if (nstates < 1) nstates = 1;
    int sh = h / nstates;
    if (state < 0) state = 0;
    if (state >= nstates) state = nstates - 1;
    SDL_Rect src{0, state * sh, w, sh};
    SDL_Rect dst{x, y, w, sh};
    SDL_RenderCopy(R, t, &src, &dst);
}

static bool spriteHit(int x, int y, int w, int h) { return hit(x, y, w, h); }

// ------------------------------------------------------------------ title chrome
static void drawTitleChrome() {
    drawSpriteFill("032", 0, 0, W, H);
    drawSlice("178", 0, 1, 320, 25);
    // Top mode icon buttons (6 x 40x50 slices at y62)
    static const char* topKeys[6] = {"170", "169", "177", "167", "165", "174"};
    static const int topX[6] = {8, 72, 114, 152, 190, 230};
    static const char* topLbl[6] = {"play!", "options", "LSX", "help", "credit", "quit"};
    for (int i = 0; i < 6; i++) {
        bool hov = hovering(topX[i], 62, 40, 50);
        drawSlice(topKeys[i], hov ? 1 : 0, 4, topX[i], 62);
        T46(topLbl[i], topX[i] + 20, 98, PIX_WHITE);
    }
    // Main buttons
    bool hov1 = hovering(15, 174, 75, 50), hov3 = hovering(171, 174, 61, 50);
    drawSlice("172", hov1 ? 1 : 0, 3, 15, 174);
    drawSlice("173", 0, 3, 93, 174);
    drawSlice("171", hov3 ? 1 : 0, 3, 171, 174);
    T46("new career", 20, 209, PIX_WHITE);
    T46("new challenge", 95, 209, PIX_WHITE);
    T46("load game", 175, 209, PIX_WHITE);
    // Right hall-of-fame panel and frame pieces
    drawSlice("163", 0, 1, 325, 120);
    drawSlice("214", 0, 1, 316, 112);
    drawSlice("212", 0, 1, 316, 125);
    drawSlice("213", 0, 1, 632, 125);
    drawSlice("211", 0, 1, 316, 281);
    // Score rows / left slot boxes
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 2; c++) {
            int bx = c ? 165 : 17, by = 269 + (r & 1) * 26 + (r / 2) * 52;
            drawSlice("175", 0, 3, bx, by);
        }
    }
    drawSlice("149", 0, 3, 17, 269);
    drawSlice("176", 0, 3, 17, 295);
    drawSlice("108", 0, 1, 150, 276);
    drawSlice("108", 0, 1, 150, 303);
    // Hall of fame labels
    T49("Highest Revenues in a", 330, 239, PIX_WHITE);
    T49("Month", 330, 251, PIX_WHITE);
    T49("Highest Earnings in a", 485, 239, PIX_WHITE);
    T49("Month", 485, 251, PIX_WHITE);
    T49("Overall: Longest Lifespan", 330, 314, PIX_WHITE);
    T49("Overall: Best Day", 485, 314, PIX_WHITE);
    T49("Challenge: Highest", 330, 365, PIX_WHITE);
    T49("Earnings", 330, 381, PIX_WHITE);
    T49("Highest GPM in a Month", 485, 391, PIX_WHITE);
    T49("Total Cups Sold", 330, 432, PIX_WHITE);
    T49("No high score yet in this", 330, 264, PIX_WHITE);
    T49("category.", 330, 277, PIX_WHITE);
    T49("No high score yet in this", 485, 264, PIX_WHITE);
    T49("category.", 485, 277, PIX_WHITE);
    T49("Company name: LEMCO", 330, 329, PIX_WHITE);
    T49("1 days", 330, 340, PIX_WHITE);
    T49("Cups sold: 12", 485, 340, PIX_WHITE);
    T49("Earnings: 6.04 $", 485, 352, PIX_WHITE);
    T49("Temperature: 69F", 485, 365, PIX_WHITE);
    T49("No high score yet in this", 330, 395, PIX_WHITE);
    T49("category.", 330, 408, PIX_WHITE);
    T49("No high score yet in this", 485, 405, PIX_WHITE);
    T49("category.", 485, 418, PIX_WHITE);
    T49("Cups sold: 12", 330, 447, PIX_WHITE);
    T46("Version 1.1.4", 570, 95, PIX_WHITE);
    drawSlice("015", 0, 2, 184, 436);
    drawSlice("078", 0, 3, 254, 436);
    T48("CANCEL", 193, 442, PIX_WHITE);
    T48("OK", 274, 442, PIX_WHITE);
}

static void drawOriginalTitle() { drawTitleChrome(); }

static void drawOriginalSlots() {
    drawTitleChrome();
    T45("Select a game mode or load a game in progress.", 20, 132, PIX_WHITE);
    T45("Select a game slot to save your progress.", 20, 246, PIX_WHITE);
    for (int i = 0; i < 3; i++) {
        int rx = (i < 2) ? 17 : 165, ry = 269 + i * 26;
        bool hov = hovering(rx, ry, 146, 24);
        drawSlice("175", (i == A.slotSel) ? 2 : (hov ? 1 : 0), 3, rx, ry);
        // Clear the baked label with the slot background is not possible; write text over it.
        const SlotInfo& si = A.slots[i];
        if (si.exists) T46(si.name, rx + 12, ry + 8, PIX_WHITE);
        else T46("empty slot", rx + 12, ry + 8, PIX_WHITE);
        if (hovering(rx, ry, 146, 24)) A.slotSel = i;
        if (spriteHit(rx, ry, 146, 24)) {
            if (si.exists) {
                if (A.g.load(A.saveDir + "/slot" + std::to_string(i + 1) + ".sav")) {
                    A.slotSel = i; A.tab = 0; A.screen = SCR_MAIN; A.loadMode = false;
                }
            } else if (!A.loadMode) {
                A.slotSel = i; A.nameInput.clear(); A.screen = SCR_NAME;
            }
        }
    }
    if (spriteHit(184, 436, 62, 25)) { A.screen = A.slotsFromMain ? SCR_MAIN : SCR_TITLE; A.slotsFromMain = false; A.loadMode = false; }
    if (spriteHit(254, 436, 80, 25)) {
        const SlotInfo& si = A.slots[A.slotSel];
        if (si.exists) {
            if (A.g.load(A.saveDir + "/slot" + std::to_string(A.slotSel + 1) + ".sav")) {
                A.tab = 0; A.screen = SCR_MAIN; A.loadMode = false;
            }
        } else if (!A.loadMode) { A.nameInput.clear(); A.screen = SCR_NAME; }
    }
    if (A.loadMode) T45("Load game: pick a saved slot and press OK.", 20, 160, PIX_WHITE);
    else T45("New career: pick a slot and press OK.", 20, 160, PIX_WHITE);
}

static void drawOriginalName() {
    drawTitleChrome();
    drawSlice("065", 0, 1, 176, 196);
    drawSlice("064", 0, 1, 176, 197);
    drawSlice("000", 0, 1, 172, 197);
    T45("Enter your company name", 176, 178, PIX_WHITE);
    std::string shown = A.nameInput;
    if (((gNow / 450) % 2) == 0) shown += "_";
    T48(shown, 184, 201, PIX_DARK);
    T46("Starter kit: 24 lemons, 24 sugar, 50 ice, 75 cups, $50", 176, 250, PIX_WHITE);
    if (spriteHit(254, 436, 80, 25) && !A.nameInput.empty()) {
        startNewCareer(A.nameInput, (uint64_t)gNow * 2654435761ULL + 12345);
        doSave(A.slotSel);
    }
    if (spriteHit(184, 436, 62, 25)) A.screen = SCR_SLOTS;
}

// ------------------------------------------------------------------ main game chrome
static void drawMainTabs() {
    struct TabDef { const char* key; int x, ns, id; };
    static const TabDef tabs[7] = {
        {"231", 8, 3, 5}, {"237", 52, 4, 4}, {"234", 94, 4, 2}, {"229", 145, 4, 3},
        {"226", 182, 4, 6}, {"227", 238, 4, 1}, {"224", 276, 4, 0},
    };
    for (const auto& td : tabs) {
        int w = 0, h = 0;
        if (SDL_Texture* t = tex(td.key)) SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
        bool act = A.tab == td.id;
        bool hov = hovering(td.x, 63, w, 50);
        drawSlice(td.key, act ? td.ns - 1 : (hov ? 1 : 0), td.ns, td.x, 63);
        if (spriteHit(td.x, 63, w, 50)) A.tab = td.id;
    }
}

static void drawSceneFrame() {
    const LocationDef& l = locations()[std::clamp(A.g.location, 0, 9)];
    drawSpriteFill(A.g.location == 0 ? "901" : l.spriteKey, 330, 125, 300, 240);
    drawSlice("214", 0, 1, 316, 112);
    drawSlice("212", 0, 1, 316, 125);
    drawSlice("213", 0, 1, 632, 125);
    drawSlice("211", 0, 1, 316, 366);
    drawSlice("211", 0, 1, 316, 383);
}

static void drawMainChromeRight() {
    drawSlice("235", 0, 1, 325, 34);
    drawSlice("132", 0, 1, 348, 77);
    drawSlice("132", 0, 1, 397, 77);
    drawSlice("132", 0, 1, 447, 77);
    drawSlice("077", 0, 3, 614, 420);
    drawSlice("089", 2, 3, 614, 395);
    drawSceneFrame();
    drawSlice("093", 0, 1, 6, 442);
    drawSlice("090", 0, 3, 147, 455);
    drawSlice("230", 0, 3, 231, 455);
    drawSlice("072", 0, 1, 335, 458);
    drawSlice("072", 0, 1, 442, 458);
    // Top bar dynamic counters and cash
    char b[64];
    std::snprintf(b, sizeof(b), "%d", A.g.inv[LEMONS]); T45(b, 47, 10, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%d", A.g.inv[SUGAR]); T45(b, 116, 10, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%d", A.g.inv[ICE]); T45(b, 183, 10, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%d", A.g.inv[CUPS]); T45(b, 252, 10, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%.2f", A.g.cash); T45R(b, 604, 10, PIX_WHITE);
    // Date / weather line in the top of the right panel
    std::snprintf(b, sizeof(b), "Year 1 - Month 1 - Day %d", A.g.day); T45(b, 330, 42, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%dF - %dF", A.g.temp, A.g.nextTemp); T46(b, 330, 62, PIX_WHITE);
    std::snprintf(b, sizeof(b), "%s", weatherName(A.g.weather)); T46(b, 470, 62, PIX_WHITE);
    if (spriteHit(231, 455, 75, 25) || spriteHit(147, 455, 75, 25)) startDay();
}

static void drawOrigSupplies() {
    drawSlice("232", 0, 1, 8, 120);
    T48("Supplies", 18, 134, PIX_WHITE);
    T46("Running out of stock in the middle of a promising day is a", 16, 158, PIX_WHITE);
    T46("painful experience. Make sure you always have enough of", 16, 171, PIX_WHITE);
    T46("everything or your adventure might end sooner than you", 16, 184, PIX_WHITE);
    T46("think...", 16, 197, PIX_WHITE);
    for (int k = 0; k < NKINDS; k++) {
        int ry = 250 + k * 39;
        drawSlice(supplies()[k].spriteKey, 2, 4, 26, ry);
        drawSlice("087", hovering(232, ry, 30, 25) ? 1 : 0, 3, 232, ry);
        char b[64];
        std::snprintf(b, sizeof(b), "%s: %d / %d", supplies()[k].name, A.g.inv[k], supplies()[k].cap);
        T46(b, 68, ry + 4, PIX_WHITE);
        // three pack buttons laid out across the lower row of each item
        for (int j = 0; j < 3; j++) {
            int px = 102 + j * 58;
            bool can = A.g.inv[k] + supplies()[k].packs[j].qty <= supplies()[k].cap &&
                       A.g.cash + 1e-9 >= supplies()[k].packs[j].price;
            std::snprintf(b, sizeof(b), "%d/$%.0f", supplies()[k].packs[j].qty, supplies()[k].packs[j].price);
            if (hovering(px, ry + 16, 54, 16)) T46(b, px, ry + 20, can ? PIX_YELLOW : PIX_DARK);
            else T46(b, px, ry + 20, PIX_WHITE);
            if (spriteHit(px, ry + 14, 54, 20) && can) {
                if (A.g.buyPack(k, j)) msg("Bought " + std::to_string(supplies()[k].packs[j].qty) + " " + supplies()[k].name);
            }
        }
        std::snprintf(b, sizeof(b), "%d", A.g.inv[k]);
        T48(b, 167, ry + 8, PIX_WHITE);
    }
}

static void drawOrigRecipe() {
    drawSlice("228", 0, 1, 8, 120);
    T48("Recipe", 18, 134, PIX_WHITE);
    T46("ice when needed.", 16, 174, PIX_WHITE);
    T46("Always keep a good balance between all ingredients.", 16, 187, PIX_WHITE);
    const char* names[3] = {"Lemons", "Sugar", "Ice"};
    for (int i = 0; i < 3; i++) {
        int y = 220 + i * 44;
        drawSlice("073", 0, 3, 36, y - 8);
        T45(names[i], 76, y, PIX_WHITE);
        T48(std::to_string(A.g.recipe[i]), 140, y - 4, PIX_WHITE);
        // [-] value [+]
        if (spriteHit(110, y - 6, 22, 28) && A.g.recipe[i] > (i == 0 ? 1 : 0)) A.g.recipe[i]--;
        if (spriteHit(170, y - 6, 22, 28) && A.g.recipe[i] < 10) A.g.recipe[i]++;
        T45("-", 112, y + 4, PIX_WHITE);
        T45("+", 172, y + 4, PIX_WHITE);
    }
    T45("Cups per pitcher:", 205, 221, PIX_WHITE);
    T45(std::to_string((int)std::lround(A.g.cupsPerPitcher())), 230, 233, PIX_WHITE);
    T45("Price per cup", 205, 276, PIX_WHITE);
    char b[32]; std::snprintf(b, sizeof(b), "%.2f $", A.g.price);
    T45(b, 230, 292, PIX_WHITE);
    if (spriteHit(205, 303, 20, 20) && A.g.price > 0.25) A.g.price -= 0.25;
    if (spriteHit(265, 303, 20, 20) && A.g.price < 5.0) A.g.price += 0.25;
    T45("-", 210, 307, PIX_WHITE);
    T45("+", 270, 307, PIX_WHITE);
}

static void drawOrigUpgrades() {
    drawSlice("233", 0, 1, 8, 120);
    T48("Upgrades", 18, 134, PIX_WHITE);
    T46("Improve your stand to send your sales through the roof!", 16, 170, PIX_WHITE);
    for (size_t i = 0; i < upgrades().size(); i++) {
        int col = (int)i % 2, row = (int)i / 2;
        int x = 22 + col * 145, y = 192 + row * 31;
        if (y > 378) break;
        const UpgradeDef& u = upgrades()[i];
        bool owned = A.g.owned[i];
        bool hov = hovering(x, y, 140, 28);
        if (hov) T46(owned ? "[owned]" : "BUY", x + 95, y + 16, PIX_YELLOW);
        T45(u.name, x, y + 2, owned ? PIX_YELLOW : PIX_WHITE);
        char b[32];
        if (owned) std::snprintf(b, sizeof(b), "OWNED");
        else std::snprintf(b, sizeof(b), "%.2f $", u.price);
        T48(b, x + 4, y + 12, owned ? PIX_YELLOW : PIX_WHITE);
        if (spriteHit(x, y, 140, 28) && !owned && A.g.cash >= u.price) {
            if (A.g.buyUpgrade((int)i)) msg("Bought " + std::string(u.name));
        }
    }
    drawSlice("076", 0, 3, 195, 222);
    drawSlice("088", 2, 3, 6, 222);
    drawSlice("013", 2, 3, 250, 365);
}

static void drawOrigStaff() {
    drawSlice("233", 0, 1, 8, 120);
    T48("Staff", 18, 134, PIX_WHITE);
    T46("Hire the right person at the right time to send your sales", 16, 170, PIX_WHITE);
    T46("through the roof!", 16, 183, PIX_WHITE);
    for (size_t i = 0; i < staffDefs().size(); i++) {
        int y = 222 + (int)i * 54;
        const StaffDef& sd = staffDefs()[i];
        drawSlice("120", 0, 1, 54, y);
        T45(sd.name, 92, y + 2, PIX_WHITE);
        T46(sd.effect, 92, y + 18, PIX_WHITE);
        char b[32]; std::snprintf(b, sizeof(b), "%.2f $", sd.wage);
        T48(b, 98, y + 30, A.g.staff[i] ? PIX_YELLOW : PIX_WHITE);
        if (spriteHit(88, y, 210, 46)) {
            if (!A.g.staff[i] && A.g.cash >= sd.wage) { A.g.toggleStaff((int)i); msg("Hired " + std::string(sd.name)); }
            else if (A.g.staff[i]) { A.g.toggleStaff((int)i); msg("Let go " + std::string(sd.name)); }
        }
    }
    drawSlice("076", 0, 3, 195, 222);
    drawSlice("088", 2, 3, 6, 222);
}

static void drawOrigMarketing() {
    drawSlice("222", 0, 1, 8, 120);
    T48("Price", 18, 134, PIX_WHITE);
    T46("Skills, instinct, judgment, luck... Do you have what it takes to", 16, 161, PIX_WHITE);
    T46("set the perfect price?", 16, 174, PIX_WHITE);
    char b[32]; std::snprintf(b, sizeof(b), "%.2f $", A.g.price);
    T48(b, 105, 205, PIX_WHITE);
    if (spriteHit(68, 200, 28, 34) && A.g.price > 0.25) A.g.price -= 0.25;
    if (spriteHit(150, 200, 28, 34) && A.g.price < 5.0) A.g.price += 0.25;
    T48("-", 72, 205, PIX_WHITE); T48("+", 154, 205, PIX_WHITE);
    T46("When your reputation needs a little boost, spending a few", 16, 283, PIX_WHITE);
    T46("dollars here can really make the difference by attracting more", 16, 296, PIX_WHITE);
    T46("customers to your stand.", 16, 309, PIX_WHITE);
    const auto& mt = marketingTiers();
    std::snprintf(b, sizeof(b), "%s", mt[std::clamp(A.g.marketing, 0, (int)mt.size() - 1)].label);
    T48(b, 105, 348, PIX_WHITE);
    if (spriteHit(70, 345, 28, 32) && A.g.marketing > 0) A.g.marketing--;
    if (spriteHit(180, 345, 28, 32) && A.g.marketing < (int)mt.size() - 1 && A.g.cash >= mt[A.g.marketing + 1].cost) {
        A.g.marketing++;
    }
    T48("-", 74, 348, PIX_WHITE); T48("+", 184, 348, PIX_WHITE);
}

static void drawOrigLocations() {
    drawSlice("238", 0, 1, 8, 120);
    T48("Locations", 18, 134, PIX_WHITE);
    T46("Choose a location.", 14, 167, PIX_WHITE);
    for (int i = 0; i < (int)locations().size(); i++) {
        int y = 195 + i * 24;
        if (y > 365) break;
        const LocationDef& l = locations()[i];
        bool sel = A.g.location == i;
        char b[64];
        std::snprintf(b, sizeof(b), "%s  %.0f$", l.name, l.rent);
        if (hovering(14, y, 250, 22)) T45(b, 20, y + 2, PIX_YELLOW);
        else T45(b, 20, y + 2, sel ? PIX_YELLOW : PIX_WHITE);
        if (spriteHit(14, y, 250, 22) && A.g.setLocation(i)) msg("Moved to " + std::string(l.name));
    }
    T46("popularity", 44, 290, PIX_WHITE);
    T46("satisfaction", 44, 309, PIX_WHITE);
    char b[32]; std::snprintf(b, sizeof(b), "%.2f $", locations()[A.g.location].rent);
    T48(b, 188, 305, PIX_WHITE);
    T45("Free rent in the Suburbs; rent is charged every day.", 14, 375, PIX_WHITE);
}

static void drawOrigResults() {
    drawSlice("233", 0, 1, 8, 120);
    T48("Profit & Loss", 18, 134, PIX_WHITE);
    T49("Month", 22, 262, PIX_WHITE);
    T49("Current", 130, 262, PIX_WHITE);
    T49("Last", 195, 262, PIX_WHITE);
    T49("Best", 260, 262, PIX_WHITE);
    const char* rowNames[] = {"Revenue", "Stock used", "", "Gross Margin", "Rents", "Marketing", "", "Earnings"};
    const char* names[8] = {"Revenue", "Stock used", "Wages", "Gross Margin", "Rents", "Marketing", "Ice melted", "Earnings"};
    (void)rowNames;
    double cur[8] = {0}, last[8] = {0}, best[8] = {0};
    if (!A.g.history.empty()) {
        const DayResult& r = A.g.history.back();
        cur[0] = r.revenue; cur[1] = r.stockUsed; cur[2] = r.wages; cur[3] = r.revenue - r.stockUsed;
        cur[4] = r.rent; cur[5] = r.marketing; cur[6] = 0; cur[7] = r.earnings;
        if (A.g.history.size() > 1) {
            const DayResult& q = A.g.history[A.g.history.size() - 2];
            last[0] = q.revenue; last[1] = q.stockUsed; last[2] = q.wages; last[3] = q.revenue - q.stockUsed;
            last[4] = q.rent; last[5] = q.marketing; last[7] = q.earnings;
        }
        for (const auto& h : A.g.history) {
            best[0] = std::max(best[0], h.revenue); best[7] = std::max(best[7], h.earnings);
        }
    }
    for (int i = 0; i < 8; i++) {
        int y = 275 + i * 11;
        T49(names[i], 22, y, PIX_WHITE);
        char b[32];
        for (int c = 0; c < 3; c++) {
            double v = c == 0 ? cur[i] : (c == 1 ? last[i] : best[i]);
            std::snprintf(b, sizeof(b), "%.2f $", v);
            T49(b, 130 + c * 65, y, PIX_WHITE);
        }
    }
    T48("Day " + std::to_string(A.g.day - 1) + " results", 330, 150, PIX_WHITE);
    char b[128];
    if (!A.g.history.empty()) {
        const DayResult& r = A.g.history.back();
        std::snprintf(b, sizeof(b), "Customers: %d", r.customers); T45(b, 330, 185, PIX_WHITE);
        std::snprintf(b, sizeof(b), "Cups sold: %d", r.sold); T45(b, 330, 205, PIX_WHITE);
        std::snprintf(b, sizeof(b), "Missed sales: %d", r.missed); T45(b, 330, 225, PIX_WHITE);
        std::snprintf(b, sizeof(b), "Revenue: %.2f $", r.revenue); T45(b, 330, 245, PIX_WHITE);
        std::snprintf(b, sizeof(b), "Earnings: %.2f $", r.earnings); T45(b, 330, 265, PIX_WHITE);
        std::snprintf(b, sizeof(b), "Cash: %.2f $", r.cashAfter); T45(b, 330, 285, PIX_WHITE);
    }
    T46("Click or press SPACE for the next day", 330, 430, PIX_WHITE);
}

static void drawOrigMain() {
    drawSpriteFill("032", 0, 0, W, H);
    fillRect(326, 0, W - 326, H, SDL_Color{0, 130, 41, 255});
    drawSlice("900", 0, 1, 0, 0);
    drawMainTabs();
    drawMainChromeRight();
    switch (A.tab) {
        case 0: drawOrigSupplies(); break;
        case 1: drawOrigRecipe(); break;
        case 2: drawOrigUpgrades(); break;
        case 3: drawOrigStaff(); break;
        case 4: drawOrigLocations(); break;
        case 5: drawOrigResults(); break;
        default: drawOrigMarketing(); break;
    }
}

static void drawOrigDay() {
    drawSpriteFill("032", 0, 0, W, H);
    fillRect(326, 0, W - 326, H, SDL_Color{0, 130, 41, 255});
    drawSlice("900", 0, 1, 0, 0);
    drawMainChromeRight();
    double t = std::clamp(A.animT / DAY_ANIM_SECS, 0.0, 1.0);
    char b[96];
    std::snprintf(b, sizeof(b), "DAY %d", A.result.day); T48(b, 330, 150, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Cups sold: %d", (int)std::lround(A.result.sold * t)); T45(b, 330, 185, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Customers: %d", A.result.customers); T45(b, 330, 205, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Missed: %d", A.result.missed); T45(b, 330, 225, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Revenue: %.2f $", A.result.revenue * t); T45(b, 330, 245, PIX_WHITE);
    int bw = 560, bx = 40, by = 400;
    fillRect(bx, by, bw, 20, SDL_Color{0, 81, 16, 255});
    fillRect(bx, by, (int)(bw * t), 20, SDL_Color{115, 203, 33, 255});
    T46("Click or press SPACE to skip", 320, 426, PIX_WHITE);
}

static void drawOrigBankrupt() {
    fillRect(0, 0, W, H, SDL_Color{0, 130, 41, 255});
    T48("Bankrupt!", 60, 80, PIX_WHITE);
    char b[160];
    std::snprintf(b, sizeof(b), "%s ran out of cash on day %d.", A.g.company.c_str(), A.g.day);
    T45(b, 60, 130, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Final balance: %.2f $", A.g.cash); T45(b, 60, 160, PIX_WHITE);
    std::snprintf(b, sizeof(b), "Days in business: %d", A.g.daysInBusiness); T45(b, 60, 180, PIX_WHITE);
    drawSlice("078", hovering(254, 436, 80, 25) ? 1 : 0, 3, 254, 436);
    T48("BACK TO TITLE", 276, 442, PIX_WHITE);
    if (spriteHit(254, 436, 80, 25)) { A.g.valid = false; A.screen = SCR_TITLE; }
}

static void drawOriginalFrame() {
    switch (A.screen) {
        case SCR_TITLE: drawOriginalTitle(); break;
        case SCR_SLOTS: drawOriginalSlots(); break;
        case SCR_NAME: drawOriginalName(); break;
        case SCR_MAIN: drawOrigMain(); break;
        case SCR_DAY: drawOrigDay(); break;
        case SCR_RESULTS: drawOrigResults(); break;
        case SCR_BANKRUPT: drawOrigBankrupt(); break;
    }
}
