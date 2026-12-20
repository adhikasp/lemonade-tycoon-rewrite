// Festival Week SDL screens. Included after original_ui.inc.
// Drawn only with rectangles and the pixel glyph fonts: no extracted sprites are used,
// so this scenario renders identically with or without a local asset archive.
// Every mouse action calls the same festXxx() function as its keyboard shortcut.

static const SDL_Color FC_BG{22, 62, 38, 255}, FC_PANEL{10, 36, 22, 255}, FC_LINE{70, 130, 90, 255},
    FC_BTN{44, 120, 66, 255}, FC_BTNH{74, 168, 96, 255}, FC_OFF{58, 70, 62, 255}, FC_FOCUS{34, 92, 56, 255},
    FC_BAD{255, 160, 140, 255}, FC_GOOD{176, 255, 176, 255}, FC_DIM{150, 190, 160, 255};

struct FestSlotView { bool exists = false, ok = false; fest::State st; std::string note; };
struct FestUI {
    int focus = 0, menuSel = 0, slotSel = 0;
    std::string note;
    FestSlotView slot[3];
};
static FestUI FU;

enum FestField { FF_LOC, FF_LEMON_BUY, FF_SUGAR_BUY, FF_ICE_BUY, FF_CUP_BUY, FF_LEMON, FF_SUGAR, FF_ICE,
                 FF_PRICE, FF_COOLER, FF_SERVICE, FF_FESTIVAL, FF_COUNT };

// ---- text helpers ----------------------------------------------------------------
// Body text ('A') uses SDL's built-in 8x8 debug font: the decoded Classic glyph set lacks
// $ % ( ) + and several other characters. Headings ('H'/'J') keep the Classic pixel fonts
// and only ever contain letters and digits.
static const char* festFontId(char f) { return f == 'B' ? "046" : f == 'J' ? "049" : "048"; }
static int festWidth(char f, const std::string& s) {
    if (f == 'A') return 8 * (int)s.size();
    const char* id = festFontId(f);
    int w = 0;
    for (char c : s) {
        if (c == ' ') { w += 5; continue; }
        bool found = false;
        for (const auto& q : kGlyphs)
            if (q.ch == c && q.font[0] == id[0] && q.font[1] == id[1] && q.font[2] == id[2]) { w += q.w + 1; found = true; break; }
        if (!found) w += 4;
    }
    return w;
}
static void ft(const std::string& s, int x, int y, SDL_Color c, int align = 0, char f = 'A') {
    const int w = festWidth(f, s);
    const int left = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
    if (f == 'A') { setCol(c); SDL_RenderDebugText(R, float(left), float(y + 4), s.c_str()); }
    else pixText(f, s, left, y, c, 0);
}
static std::vector<std::string> festWrap(const std::string& s, int maxW, char f = 'A') {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && festWidth(f, t) > maxW) { lines.push_back(line); line = word; }
        else line = t;
        word.clear();
    };
    for (char c : s) { if (c == ' ') flush(); else word += c; }
    flush();
    if (!line.empty()) lines.push_back(line);
    return lines;
}
static int festPara(const std::string& s, int x, int y, int maxW, SDL_Color c, int lineH = 14, char f = 'A') {
    for (const auto& l : festWrap(s, maxW, f)) { ft(l, x, y, c, 0, f); y += lineH; }
    return y;
}
static std::string usd(int cents) {
    char b[32];
    std::snprintf(b, sizeof b, "%s$%d.%02d", cents < 0 ? "-" : "", std::abs(cents) / 100, std::abs(cents) % 100);
    return b;
}
struct FestBtn { int x, y, w, h; std::string label; bool enabled; };
static std::vector<FestBtn> gFestBtns;   // buttons drawn this frame (lets the playtest click by label)
static bool fbutton(int x, int y, int w, int h, const std::string& label, bool enabled = true) {
    gFestBtns.push_back({x, y, w, h, label, enabled});
    const bool hot = enabled && hovering(x, y, w, h);
    fillRect(x, y, w, h, !enabled ? FC_OFF : hot ? FC_BTNH : FC_BTN);
    ft(label, x + w / 2, y + (h - 8) / 2 - 3, enabled ? PIX_WHITE : FC_DIM, 1);
    return enabled && hit(x, y, w, h);
}
static void fpanel(int x, int y, int w, int h) {
    fillRect(x, y, w, h, FC_LINE);
    fillRect(x + 1, y + 1, w - 2, h - 2, FC_PANEL);
}

// ---- actions (shared by mouse and keyboard) -------------------------------------
static void festSave() {
    ensureDataDir();
    if (auto r = fest::saveSlot(gFC, A.saveDir, gFSlot, gFS); !r) FU.note = "Could not save: " + r.error().message;
}
static void festRedraft() { gDraft = gFS.phase == fest::Phase::Ready ? gFS.plan : fest::defaultPlan(gFC, gFS); }
static void festRefreshSlots() {
    for (int i = 0; i < 3; ++i) {
        FestSlotView v;
        std::error_code ec;
        v.exists = fs::exists(fest::slotPath(A.saveDir, i + 1), ec);
        if (v.exists) {
            if (auto r = fest::loadSlot(gFC, A.saveDir, i + 1)) { v.ok = true; v.st = *r; }
            else v.note = r.error().message;
        }
        FU.slot[i] = std::move(v);
    }
}
static void festEnter(const fest::State& s, int slot) {
    gFS = s; gFSlot = slot; gFActive = true;
    festRedraft();
    FU.focus = 0; FU.note.clear();
    A.screen = SCR_FEST;
}
static bool festNewWeek(std::uint64_t seed) {
    festRefreshSlots();
    for (int i = 0; i < 3; ++i) if (!FU.slot[i].exists) {
        auto s = fest::newGame(gFC, seed);
        if (auto r = fest::saveSlot(gFC, A.saveDir, i + 1, s); !r) { FU.note = r.error().message; return false; }
        festEnter(s, i + 1);
        return true;
    }
    // All slots hold weeks. A week the player has just finished may be replaced by a new one
    // (this is what retry does); a week that is still in progress is never overwritten.
    if (gFActive && gFS.phase == fest::Phase::Finished && gFSlot >= 1 && gFSlot <= 3) {
        auto s = fest::newGame(gFC, seed);
        if (auto r = fest::saveSlot(gFC, A.saveDir, gFSlot, s); !r) { FU.note = r.error().message; return false; }
        festEnter(s, gFSlot);
        return true;
    }
    FU.note = "All three remake slots are used.";
    return false;
}
static std::uint64_t festFreshSeed() { return (std::uint64_t)gNow * 2654435761ULL + 12345; }

static void festCommit() {
    if (gFS.phase != fest::Phase::Planning) return;
    if (auto r = fest::commit(gFC, gFS, gDraft); !r) { FU.note = r.error().message; return; }
    FU.note = "Committed. The spend is final unless you undo it."; festSave();
}
static void festUndo() {
    if (gFS.phase != fest::Phase::Ready) return;
    if (auto r = fest::undo(gFC, gFS); !r) { FU.note = r.error().message; return; }
    festRedraft(); FU.note = "Undone. Everything was refunded."; festSave();
}
static void festOpenDay() {
    if (gFS.phase != fest::Phase::Ready) return;
    if (auto r = fest::open(gFC, gFS); !r) { FU.note = r.error().message; return; }
    FU.note.clear(); festSave();
}
static void festStepBlock() {
    if (gFS.phase != fest::Phase::Open) return;
    if (auto r = fest::step(gFC, gFS); !r) FU.note = r.error().message;
    festSave();
}
static void festSkipBlocks() {
    if (gFS.phase != fest::Phase::Open) return;
    if (auto r = fest::skip(gFC, gFS); !r) FU.note = r.error().message;
    festSave();
}
static void festNextMorning() {
    if (gFS.phase != fest::Phase::Report) return;   // a repeated press after the day moved on does nothing
    if (auto r = fest::next(gFC, gFS); !r) { FU.note = r.error().message; return; }
    festRedraft(); FU.note.clear(); festSave();
}
static void festReset() {
    if (gFS.phase == fest::Phase::Planning) { festRedraft(); FU.note = "Plan reset to the suggested defaults."; }
}
static void festRetrySame() { gFS = fest::newGame(gFC, gFS.seed); festRedraft(); FU.note = "Same seed, fresh week."; festSave(); }
static void festRetryNew() { gFS = fest::newGame(gFC, festFreshSeed()); festRedraft(); FU.note = "New seed, fresh week."; festSave(); }
static void festLeave() { gFActive = false; festRefreshSlots(); A.screen = SCR_FSLOTS; }

static void festAdjust(int field, int dir) {
    using namespace fest;
    if (gFS.phase != Phase::Planning) return;
    auto& p = gDraft;
    static const int step[4] = {5, 5, 10, 10};
    switch (field) {
        case FF_LOC: p.location = (p.location + dir + nLocs) % nLocs; break;
        case FF_LEMON_BUY: case FF_SUGAR_BUY: case FF_ICE_BUY: case FF_CUP_BUY: {
            int k = field - FF_LEMON_BUY;
            p.buy[k] = std::clamp(p.buy[k] + dir * step[k], 0, std::max(0, gFC.stockCap[k] - gFS.stock[k]));
            break;
        }
        case FF_LEMON: p.recipe[0] = std::clamp(p.recipe[0] + dir, 1, gFC.maxLemons); break;
        case FF_SUGAR: p.recipe[1] = std::clamp(p.recipe[1] + dir, 1, gFC.maxSugar); break;
        case FF_ICE: p.recipe[2] = std::clamp(p.recipe[2] + dir, 0, gFC.maxIce); break;
        case FF_PRICE: p.priceCents = std::clamp(p.priceCents + dir * gFC.priceStepCents, gFC.minPriceCents, gFC.maxPriceCents); break;
        case FF_COOLER: if (!gFS.cooler) p.buyCooler = !p.buyCooler; break;
        case FF_SERVICE: if (!gFS.service) p.buyService = !p.buyService; break;
        case FF_FESTIVAL: {
            if (festivalStatusNow(gFC, gFS) != FestivalStatus::Available) { FU.note = festivalReason(gFC, gFS); break; }
            int cur = p.bookFestival ? 1 : p.declineFestival ? 2 : 0;
            cur = (cur + dir + 3) % 3;
            p.bookFestival = cur == 1; p.declineFestival = cur == 2;
            break;
        }
    }
}

// ---- key handling ---------------------------------------------------------------
static void festKey(SDL_Keycode k) {
    using fest::Phase;
    switch (A.screen) {
        case SCR_MODE:
            if (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_TAB || k == SDLK_UP || k == SDLK_DOWN) FU.menuSel ^= 1;
            else if (k == SDLK_RETURN || k == SDLK_SPACE) {
                if (FU.menuSel == 0) { refreshSlots(); A.screen = SCR_SLOTS; A.slotsFromMain = false; A.loadMode = false; }
                else { festRefreshSlots(); A.screen = SCR_FSLOTS; }
            } else if (k == SDLK_ESCAPE) A.screen = SCR_TITLE;
            break;
        case SCR_FSLOTS:
            if (k == SDLK_UP) FU.slotSel = (FU.slotSel + 2) % 3;
            else if (k == SDLK_DOWN) FU.slotSel = (FU.slotSel + 1) % 3;
            else if (k == SDLK_RETURN || k == SDLK_SPACE) {
                const auto& v = FU.slot[FU.slotSel];
                if (v.ok) festEnter(v.st, FU.slotSel + 1);
                else if (!v.exists) festNewWeek(festFreshSeed());
            } else if (k == SDLK_N) festNewWeek(festFreshSeed());
            else if (k == SDLK_ESCAPE) A.screen = SCR_MODE;
            break;
        case SCR_FEST:
            switch (gFS.phase) {
                case Phase::Planning:
                    if (k == SDLK_UP) FU.focus = (FU.focus + FF_COUNT - 1) % FF_COUNT;
                    else if (k == SDLK_DOWN || k == SDLK_TAB) FU.focus = (FU.focus + 1) % FF_COUNT;
                    else if (k == SDLK_LEFT) festAdjust(FU.focus, -1);
                    else if (k == SDLK_RIGHT) festAdjust(FU.focus, +1);
                    else if (k == SDLK_RETURN) festCommit();
                    else if (k == SDLK_R) festReset();
                    else if (k == SDLK_ESCAPE) festLeave();
                    break;
                case Phase::Ready:
                    if (k == SDLK_RETURN || k == SDLK_SPACE) festOpenDay();
                    else if (k == SDLK_U || k == SDLK_BACKSPACE) festUndo();
                    else if (k == SDLK_ESCAPE) festLeave();
                    break;
                case Phase::Open:
                    if (k == SDLK_SPACE) festStepBlock();
                    else if (k == SDLK_S || k == SDLK_RETURN) festSkipBlocks();
                    break;
                case Phase::Report:
                    if (k == SDLK_RETURN || k == SDLK_SPACE) festNextMorning();
                    break;
                case Phase::Finished:
                    if (k == SDLK_R) festRetrySame();
                    else if (k == SDLK_N) festRetryNew();
                    else if (k == SDLK_ESCAPE || k == SDLK_RETURN) festLeave();
                    break;
            }
            break;
        default: break;
    }
}

// ---- drawing --------------------------------------------------------------------
static void festHeader() {
    using namespace fest;
    fillRect(0, 0, W, H, FC_BG);
    fillRect(0, 0, W, 26, FC_PANEL);
    ft("FESTIVAL WEEK", 10, 5, PIX_YELLOW, 0, 'H');
    ft("Cash " + usd(gFS.cash) + " / goal " + usd(gFC.targetCents), W - 10, 8, PIX_WHITE, 2);
    // calendar
    for (int d = 1; d <= days; ++d) {
        const int x = 10 + (d - 1) * 88;
        const bool today = d == gFS.day && gFS.phase != Phase::Finished;
        fillRect(x, 30, 84, 30, today ? PIX_YELLOW : FC_LINE);
        fillRect(x + 1, 31, 82, 28, d < gFS.day || gFS.phase == Phase::Finished ? FC_FOCUS : FC_PANEL);
        ft("Day " + std::to_string(d), x + 4, 32, today ? PIX_YELLOW : PIX_WHITE);
        std::string tag;
        if (d == gFC.festivalDay) tag = "FINALE";
        else if (d == gFC.festivalCutoffDay) tag = "book by";
        else if (d == gFC.festivalOpensDay) tag = "booking";
        if (d <= (int)gFS.history.size()) tag = usd(gFS.history[d - 1].cashEnd);
        ft(tag, x + 80, 45, d <= (int)gFS.history.size() ? FC_GOOD : FC_DIM, 2);
    }
    ft("Trust " + std::to_string(gFS.trust) + "   Served " + std::to_string(gFS.totalServed), 10, 66, FC_DIM);
    const Forecast fc = forecast(gFC, gFS);
    ft("Forecast: " + fc.text, W - 10, 66, FC_DIM, 2);
}

static void festLocationCards(bool editable) {
    using namespace fest;
    for (int i = 0; i < nLocs; ++i) {
        const int x = 10 + i * 210, y = 84, w = 200, h = 74;
        std::string why;
        const bool locked = locationLocked(gFC, gFS, i, &why) && !gDraft.declineFestival;
        const bool sel = gDraft.location == i;
        fillRect(x, y, w, h, sel ? PIX_YELLOW : FC_LINE);
        fillRect(x + 2, y + 2, w - 4, h - 4, locked ? FC_OFF : sel ? FC_FOCUS : FC_PANEL);
        const auto& L = gFC.loc[i];
        ft(std::string(L.name), x + 8, y + 5, locked ? FC_DIM : PIX_WHITE, 0, 'J');
        ft("Rent " + usd(L.rentCents) + "  ~" + usd(L.refPriceCents) + "/cup", x + 8, y + 22, FC_DIM);
        if (locked) festPara("Locked today: the finale is at the Park.", x + 8, y + 36, w - 16, FC_BAD, 11);
        else festPara(std::string(L.tagline), x + 8, y + 36, w - 16, PIX_WHITE, 11);
        if (editable && hit(x, y, w, h)) {
            if (locked) FU.note = why; else { gDraft.location = i; FU.focus = FF_LOC; }
        }
    }
}

static std::string festFieldLabel(int f) {
    static const char* L[] = {"Location", "Buy lemons", "Buy sugar", "Buy ice", "Buy cups", "Lemons / pitcher",
                              "Sugar / pitcher", "Ice / pitcher", "Price per cup", "Cooler (+$4.00)",
                              "Service stand (+$3.50)", "Festival finale"};
    return L[f];
}
static std::string festFieldValue(int f) {
    using namespace fest;
    const auto& p = gDraft;
    switch (f) {
        case FF_LOC: return std::string(gFC.loc[p.location].name);
        case FF_LEMON_BUY: case FF_SUGAR_BUY: case FF_ICE_BUY: case FF_CUP_BUY:
            return std::to_string(p.buy[f - FF_LEMON_BUY]) + " (have " + std::to_string(gFS.stock[f - FF_LEMON_BUY]) + ")";
        case FF_LEMON: return std::to_string(p.recipe[0]);
        case FF_SUGAR: return std::to_string(p.recipe[1]);
        case FF_ICE: return std::to_string(p.recipe[2]);
        case FF_PRICE: return usd(p.priceCents);
        case FF_COOLER: return gFS.cooler ? "owned" : p.buyCooler ? "buy" : "no";
        case FF_SERVICE: return gFS.service ? "owned" : p.buyService ? "buy" : "no";
        case FF_FESTIVAL: {
            auto st = festivalStatusNow(gFC, gFS);
            if (st != FestivalStatus::Available) return std::string(festivalName(st));
            return p.bookFestival ? "BOOK permit" : p.declineFestival ? "decline" : "undecided";
        }
    }
    return "";
}

static void festDrawPlanning() {
    using namespace fest;
    const bool ready = gFS.phase == Phase::Ready;
    festLocationCards(!ready);
    fpanel(10, 164, 330, FF_COUNT * 15 + 8);
    for (int f = 0; f < FF_COUNT; ++f) {
        const int y = 168 + f * 15;
        if (f == FU.focus && !ready) fillRect(12, y - 1, 326, 15, FC_FOCUS);
        ft(festFieldLabel(f), 18, y, PIX_WHITE);
        ft(festFieldValue(f), 262, y, PIX_YELLOW, 1);
        if (!ready) {
            if (fbutton(200, y, 14, 13, "-")) { FU.focus = f; festAdjust(f, -1); }
            if (fbutton(310, y, 14, 13, "+")) { FU.focus = f; festAdjust(f, +1); }
            if (hit(18, y, 150, 14)) FU.focus = f;
        }
    }
    // cost preview
    fpanel(350, 164, 280, FF_COUNT * 15 + 8);
    ft(ready ? "COMMITTED SPEND" : "COST PREVIEW", 360, 168, PIX_YELLOW);
    auto pv = preview(gFC, gFS, ready ? gFS.plan : gDraft);
    bool canCommit = false;
    if (!pv) {
        festPara(pv.error().message, 360, 186, 262, FC_BAD, 13);
    } else if (!ready) {
        const auto& c = *pv;
        int y = 186;
        auto line = [&](const std::string& a, const std::string& b, SDL_Color col = PIX_WHITE) {
            ft(a, 360, y, col); ft(b, 620, y, col, 2); y += 14;
        };
        line("Ingredients", usd(c.purchases));
        line("Location rent", usd(c.rent));
        if (c.permit) line("Festival permit", usd(c.permit));
        if (c.eventFee) line("Festival fee", usd(c.eventFee));
        if (c.upgrades) line("Upgrades", usd(c.upgrades));
        line("Total today", usd(c.total), PIX_YELLOW);
        line("Cash after", usd(c.cashAfter), c.cashAfter < 0 ? FC_BAD : FC_GOOD);
        line("Cups you can make", std::to_string(c.cupsPossible), c.cupsPossible == 0 ? FC_BAD : PIX_WHITE);
        line("Recipe quality", std::to_string(c.qualityPct) + "%");
        line("Margin per cup", usd(c.unitMarginCents));
        canCommit = true;
    } else {
        festPara("Your plan is paid for. Open the stand to start the day, or undo for a full refund.", 360, 186, 262, PIX_WHITE, 13);
        festPara("Cash now " + usd(gFS.cash) + ".", 360, 234, 262, FC_GOOD, 13);
    }
    // festival objective / reason
    festPara(festivalReason(gFC, gFS), 350, 168 + FF_COUNT * 15 + 12, 280, PIX_YELLOW, 12);
    const int by = 404;
    if (!ready) {
        if (fbutton(10, by, 150, 26, "COMMIT (Enter)", canCommit)) festCommit();
        if (fbutton(170, by, 120, 26, "RESET (R)")) festReset();
        if (fbutton(300, by, 140, 26, "SAVE & EXIT (Esc)")) festLeave();
    } else {
        if (fbutton(10, by, 170, 26, "OPEN STAND (Enter)")) festOpenDay();
        if (fbutton(190, by, 140, 26, "UNDO (U)")) festUndo();
        if (fbutton(340, by, 140, 26, "SAVE & EXIT (Esc)")) festLeave();
    }
}

static void festBlockCard(int i, const fest::BlockResult* b, int x, int y, int w, int h, bool next) {
    static const char* names[] = {"MORNING", "RUSH", "LATE"};
    fpanel(x, y, w, h);
    ft(names[i], x + 8, y + 5, next ? PIX_YELLOW : PIX_WHITE, 0, 'J');
    if (!b) { ft(next ? "next up" : "waiting", x + 8, y + 24, FC_DIM); return; }
    ft("Arrived " + std::to_string(b->arrivals), x + 8, y + 24, PIX_WHITE);
    ft("Served  " + std::to_string(b->served), x + 8, y + 38, FC_GOOD);
    ft("Price   " + std::to_string(b->lostPrice), x + 8, y + 52, b->lostPrice ? FC_BAD : FC_DIM);
    ft("Crowd   " + std::to_string(b->lostCapacity), x + 8, y + 66, b->lostCapacity ? FC_BAD : FC_DIM);
    ft("Stock   " + std::to_string(b->lostStock), x + 8, y + 80, b->lostStock ? FC_BAD : FC_DIM);
    ft("Sales " + usd(b->revenueCents), x + 8, y + 98, PIX_YELLOW);
    // arrivals bar: served share
    fillRect(x + 8, y + 118, w - 16, 6, FC_OFF);
    if (b->arrivals > 0) fillRect(x + 8, y + 118, (w - 16) * b->served / b->arrivals, 6, FC_GOOD);
}

static void festDrawOpen() {
    using namespace fest;
    const auto& d = gFS.today;
    ft(std::string(gFC.loc[gFS.plan.location].name) + " at " + usd(gFS.plan.priceCents) + " a cup: " +
           std::string(fest::weatherName(gFS.weather)) + ", " + std::to_string(gFS.tempC) + " C",
       10, 86, PIX_YELLOW);
    for (int i = 0; i < nBlocks; ++i)
        festBlockCard(i, i < gFS.blocksDone ? &d.block[i] : nullptr, 10 + i * 210, 108, 200, 132, i == gFS.blocksDone);
    ft("Price = left over the price. Crowd = more customers than the stand could serve. Stock = ran out.", 10, 250, FC_DIM);
    if (fbutton(10, 290, 220, 28, "WATCH NEXT BLOCK (Space)")) festStepBlock();
    if (fbutton(240, 290, 220, 28, "SKIP TO CLOSE (S / Enter)")) festSkipBlocks();
}

static std::string festDiagnosis(const fest::DayLedger& d) {
    if (d.arrivals == 0) return "Nobody came by today.";
    const int lost = d.lostPrice + d.lostCapacity + d.lostStock;
    if (lost == 0) return "Everyone who stopped was served. A clean day.";
    const int worst = std::max({d.lostPrice, d.lostCapacity, d.lostStock});
    const char* why = worst == d.lostStock ? "you ran out of stock" : worst == d.lostCapacity ? "the stand could not keep up with the crowd"
                                                                                               : "the price turned people away";
    return std::to_string(lost) + " of " + std::to_string(d.arrivals) + " visitors left without a cup, mostly because " + why + ".";
}

static void festDrawReport() {
    using namespace fest;
    const auto& d = gFS.history.empty() ? gFS.today : gFS.history.back();
    fpanel(10, 84, 620, 270);
    ft("DAY " + std::to_string(d.day) + " REPORT", 20, 90, PIX_YELLOW, 0, 'J');
    ft(std::string(gFC.loc[d.location].name) + ", " + std::string(fest::weatherName(d.weather)) + " " + std::to_string(d.tempC) + " C" +
           (d.festival ? ", festival finale" : ""), 620, 92, FC_DIM, 2);
    int y = festPara(festDiagnosis(d), 20, 112, 600, PIX_WHITE, 14);
    y += 6;
    ft("MONEY IN", 20, y, PIX_YELLOW); ft("MONEY OUT", 330, y, PIX_YELLOW); y += 16;
    int yo = y;
    auto row = [&](int x, int x2, int& yy, const std::string& a, int cents, SDL_Color c = PIX_WHITE) {
        ft(a, x, yy, c); ft(usd(cents), x2, yy, c, 2); yy += 14;
    };
    row(20, 300, y, "Cup sales (" + std::to_string(d.served) + ")", d.revenue, FC_GOOD);
    int y2 = yo;
    row(330, 610, y2, "Ingredients", d.purchases);
    row(330, 610, y2, "Rent", d.rent);
    if (d.permit) row(330, 610, y2, "Festival permit", d.permit);
    if (d.eventFee) row(330, 610, y2, "Festival fee", d.eventFee);
    if (d.upgrades) row(330, 610, y2, "Upgrades", d.upgrades);
    y = std::max(y, y2) + 6;
    row(20, 300, y, "Cash at start", d.cashStart);
    row(20, 300, y, "Cash at close", d.cashEnd, d.cashEnd >= d.cashStart ? FC_GOOD : FC_BAD);
    y += 6;
    ft("SERVED " + std::to_string(d.served) + " OF " + std::to_string(d.arrivals), 20, y, FC_GOOD); y += 14;
    ft("Missed over price: " + std::to_string(d.lostPrice), 20, y, d.lostPrice ? FC_BAD : FC_DIM);
    ft("Missed, stand too busy: " + std::to_string(d.lostCapacity), 220, y, d.lostCapacity ? FC_BAD : FC_DIM);
    ft("Missed, out of stock: " + std::to_string(d.lostStock), 440, y, d.lostStock ? FC_BAD : FC_DIM);
    y += 16;
    ft("Trust " + std::to_string(d.trustStart) + " to " + std::to_string(d.trustEnd) + "   Waste " + usd(d.wasteCents), 20, y, FC_DIM);
    const bool last = gFS.day >= days;
    if (fbutton(10, 370, 200, 28, last ? "SEE WEEK RESULT (Enter)" : "NEXT MORNING (Enter)")) festNextMorning();
}

static void festDrawFinished() {
    using namespace fest;
    const auto r = weekReport(gFC, gFS);
    const bool won = gFS.outcome == Outcome::Cleared;
    fpanel(10, 84, 620, 270);
    ft(won ? "WEEK CLEARED" : gFS.outcome == Outcome::Bankrupt ? "OUT OF BUSINESS" : "GOAL MISSED", 20, 90, won ? FC_GOOD : FC_BAD, 0, 'J');
    ft("Final " + usd(r.finalCash) + " vs goal " + usd(r.target), 620, 92, PIX_YELLOW, 2);
    int y = festPara(r.verdict, 20, 112, 600, PIX_WHITE, 14) + 4;
    y = festPara(r.cue, 20, y, 600, PIX_YELLOW, 14) + 6;
    ft("Cups served " + std::to_string(r.totalServed), 20, y, FC_GOOD);
    y += 14;
    ft("Rent " + usd(r.rentPaid) + "  Ingredients " + usd(r.purchases) + "  Fees " + usd(r.fees) + "  Upgrades " + usd(r.upgrades) + "  Waste " + usd(r.waste), 20, y, FC_DIM);
    y += 18;
    ft("Visitors missed over price: " + std::to_string(r.lostPrice), 20, y, FC_BAD); y += 14;
    ft("Visitors missed, stand too busy: " + std::to_string(r.lostCapacity) + "  (about " + usd(r.lostMarginCapacityCents) + " of profit)", 20, y, FC_BAD); y += 14;
    ft("Visitors missed, out of stock: " + std::to_string(r.lostStock) + "  (about " + usd(r.lostMarginStockCents) + " of profit)", 20, y, FC_BAD); y += 14;
    ft("Seed " + std::to_string(gFS.seed) + ". Retrying the same seed replays the same weather and crowds.", 20, y + 4, FC_DIM);
    if (fbutton(10, 370, 190, 28, "RETRY SAME SEED (R)")) festRetrySame();
    if (fbutton(210, 370, 170, 28, "NEW SEED (N)")) festRetryNew();
    if (fbutton(390, 370, 170, 28, "EXIT (Esc)")) festLeave();
}

static void festDrawFest() {
    festHeader();
    switch (gFS.phase) {
        case fest::Phase::Planning: case fest::Phase::Ready: festDrawPlanning(); break;
        case fest::Phase::Open: festDrawOpen(); break;
        case fest::Phase::Report: festDrawReport(); break;
        case fest::Phase::Finished: festDrawFinished(); break;
    }
    if (!FU.note.empty()) festPara(FU.note, 10, 440, 620, FC_BAD, 13);
}

static void festDrawMode() {
    fillRect(0, 0, W, H, FC_BG);
    ft("LEMONADE TYCOON", W / 2, 40, PIX_YELLOW, 1, 'H');
    ft("Choose a game", W / 2, 70, PIX_WHITE, 1);
    const char* names[2] = {"CLASSIC", "FESTIVAL WEEK"};
    const char* text[2] = {"The original game, unchanged. Your three saved careers continue as before.",
                           "A new 7-day challenge. Turn $50 into $95 by Day 7. Pick a location each morning, set your price, and decide whether to book the Day 7 festival. Separate save slots."};
    for (int i = 0; i < 2; ++i) {
        const int x = 30 + i * 300, y = 110, w = 280, h = 220;
        const bool sel = FU.menuSel == i;
        fillRect(x, y, w, h, sel ? PIX_YELLOW : FC_LINE);
        fillRect(x + 3, y + 3, w - 6, h - 6, sel ? FC_FOCUS : FC_PANEL);
        ft(names[i], x + w / 2, y + 14, PIX_WHITE, 1, 'J');
        festPara(text[i], x + 14, y + 50, w - 28, PIX_WHITE, 14);
        if (hovering(x, y, w, h)) FU.menuSel = i;
        if (hit(x, y, w, h)) { FU.menuSel = i; festKey(SDLK_RETURN); }
    }
    ft("Left / Right to choose, Enter to start, Esc for the title", W / 2, 360, FC_DIM, 1);
}

static void festDrawSlots() {
    fillRect(0, 0, W, H, FC_BG);
    ft("FESTIVAL WEEK SAVES", W / 2, 24, PIX_YELLOW, 1, 'H');
    for (int i = 0; i < 3; ++i) {
        const int x = 60, y = 80 + i * 86, w = 520, h = 74;
        const auto& v = FU.slot[i];
        fillRect(x, y, w, h, FU.slotSel == i ? PIX_YELLOW : FC_LINE);
        fillRect(x + 2, y + 2, w - 4, h - 4, FU.slotSel == i ? FC_FOCUS : FC_PANEL);
        ft("Slot " + std::to_string(i + 1), x + 12, y + 8, PIX_WHITE, 0, 'J');
        if (v.ok) {
            const std::string status = v.st.phase == fest::Phase::Finished ? std::string(fest::outcomeName(v.st.outcome))
                                                                           : "Day " + std::to_string(v.st.day) + " of 7";
            ft(status + "   cash " + usd(v.st.cash) + "   seed " + std::to_string(v.st.seed), x + 12, y + 30, PIX_WHITE);
            ft(v.st.phase == fest::Phase::Finished ? "Click to review the result" : "Click to continue", x + 12, y + 48, FC_DIM);
        } else if (v.exists) {
            festPara("Unreadable save: " + v.note, x + 12, y + 30, w - 24, FC_BAD, 13);
        } else {
            ft("Empty. Click to start a new week.", x + 12, y + 30, FC_DIM);
        }
        if (hovering(x, y, w, h)) FU.slotSel = i;
        if (hit(x, y, w, h)) { FU.slotSel = i; festKey(SDLK_RETURN); }
    }
    if (fbutton(60, 346, 160, 26, "BACK (Esc)")) A.screen = SCR_MODE;
    if (!FU.note.empty()) festPara(FU.note, 60, 384, 520, FC_BAD, 13);
}

static void festDrawScreen() {
    gFestBtns.clear();
    switch (A.screen) {
        case SCR_MODE: festDrawMode(); break;
        case SCR_FSLOTS: festDrawSlots(); break;
        case SCR_FEST: festDrawFest(); break;
        default: break;
    }
}
