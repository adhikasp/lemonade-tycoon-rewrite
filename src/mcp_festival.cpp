#include "mcp_festival.h"
#include <algorithm>

namespace lt::mcp {
namespace {
using J = Json::Value;
using Pair = std::pair<std::string, J>;
using namespace lt::fest;

J object(std::initializer_list<Pair> fields) {
    J v(Json::objectValue);
    for (const auto& [k, x] : fields) v[k] = x;
    return v;
}
J strings(std::initializer_list<const char*> values) {
    J l(Json::arrayValue);
    for (const auto* s : values) l.append(s);
    return l;
}
J integer(int lo, int hi, const char* why) {
    return object({{"type", "integer"}, {"minimum", lo}, {"maximum", hi}, {"description", why}});
}
J boolean(const char* why) { return object({{"type", "boolean"}, {"description", why}}); }
J input(std::initializer_list<Pair> props, std::initializer_list<const char*> required = {}) {
    return object({{"type", "object"}, {"properties", object(props)}, {"required", strings(required)},
                   {"additionalProperties", false}});
}
J tool(const char* name, const char* desc, const J& schema, bool readOnly = false) {
    return object({{"name", name}, {"description", desc}, {"inputSchema", schema},
                   {"annotations", object({{"readOnlyHint", readOnly}, {"openWorldHint", false},
                                           {"destructiveHint", false}, {"idempotentHint", readOnly}})}});
}

J guard(std::initializer_list<Pair> more, std::initializer_list<const char*> req) {
    J props(Json::objectValue);
    for (const auto& [k, v] : more) props[k] = v;
    props["expected_day"] = integer(1, 7, "Current day from festival_get_state");
    props["revision"] = integer(0, 1000000, "State revision from festival_get_state; rejects stale calls");
    J r(Json::arrayValue);
    for (const char* s : req) r.append(s);
    r.append("expected_day");
    r.append("revision");
    return object({{"type", "object"}, {"properties", props}, {"required", r}, {"additionalProperties", false}});
}

J blockJson(const BlockResult& b, int i) {
    static const char* names[] = {"morning", "rush", "late"};
    return object({{"block", names[i]}, {"arrivals", b.arrivals}, {"served", b.served}, {"lost_price", b.lostPrice},
                   {"lost_capacity", b.lostCapacity}, {"lost_stock", b.lostStock}, {"revenue_cents", b.revenueCents},
                   {"capacity", b.capacity}});
}
J ledgerJson(const Config& c, const DayLedger& d, int blocks) {
    J out = object({{"day", d.day}, {"location", std::string(c.loc[d.location].name)}, {"price_cents", d.priceCents},
                    {"weather", std::string(weatherName(d.weather))}, {"celsius", d.tempC}, {"festival_day", d.festival},
                    {"arrivals", d.arrivals}, {"served", d.served}, {"lost_price", d.lostPrice},
                    {"lost_capacity", d.lostCapacity}, {"lost_stock", d.lostStock},
                    {"cash_start_cents", d.cashStart}, {"revenue_cents", d.revenue}, {"purchases_cents", d.purchases},
                    {"rent_cents", d.rent}, {"permit_cents", d.permit}, {"event_fee_cents", d.eventFee},
                    {"upgrades_cents", d.upgrades}, {"waste_cents", d.wasteCents}, {"cash_end_cents", d.cashEnd},
                    {"trust_start", d.trustStart}, {"trust_end", d.trustEnd}, {"quality_pct", d.qualityPct},
                    {"headline", d.headline}});
    J bl(Json::arrayValue);
    for (int i = 0; i < blocks && i < nBlocks; ++i) bl.append(blockJson(d.block[i], i));
    out["blocks"] = bl;
    return out;
}

J stateJson(FestivalPort& p) {
    const Config& c = p.cfg;
    const State& s = p.state;
    J out = object({{"schema", festivalSchema}, {"active", p.active()}});
    if (!p.active()) return out;
    out["phase"] = std::string(phaseName(s.phase));
    out["outcome"] = std::string(outcomeName(s.outcome));
    out["day"] = s.day;
    out["days"] = days;
    out["revision"] = s.revision;
    out["seed"] = static_cast<Json::UInt64>(s.seed);
    out["cash_cents"] = s.cash;
    out["target_cents"] = c.targetCents;
    out["trust"] = s.trust;
    out["total_served"] = s.totalServed;
    out["blocks_done"] = s.blocksDone;
    out["stock"] = object({{"lemons", s.stock[0]}, {"sugar", s.stock[1]}, {"ice", s.stock[2]}, {"cups", s.stock[3]}});
    out["stock_caps"] = object({{"lemons", c.stockCap[0]}, {"sugar", c.stockCap[1]}, {"ice", c.stockCap[2]}, {"cups", c.stockCap[3]}});
    out["unit_cost_cents"] = object({{"lemon", c.unitCents[0]}, {"sugar", c.unitCents[1]}, {"ice", c.unitCents[2]}, {"cup", c.unitCents[3]}});
    out["owned"] = object({{"cooler", s.cooler}, {"service", s.service}});
    out["upgrade_price_cents"] = object({{"cooler", c.coolerCents}, {"service", c.serviceCents}});
    out["limits"] = object({{"min_price_cents", c.minPriceCents}, {"max_price_cents", c.maxPriceCents},
        {"price_step_cents", c.priceStepCents}, {"max_lemons", c.maxLemons}, {"max_sugar", c.maxSugar}, {"max_ice", c.maxIce}});
    J locs(Json::arrayValue);
    for (int l = 0; l < nLocs; ++l) {
        std::string why;
        const bool locked = locationLocked(c, s, l, &why);
        locs.append(object({{"id", l}, {"name", std::string(c.loc[l].name)}, {"tagline", std::string(c.loc[l].tagline)},
                            {"rent_cents", c.loc[l].rentCents}, {"locked", locked}, {"reason", why}}));
    }
    out["locations"] = locs;
    out["festival"] = object({{"status", std::string(festivalName(festivalStatusNow(c, s)))}, {"reason", festivalReason(c, s)},
        {"permit_cents", c.festivalPermitCents}, {"fee_cents", c.festivalFeeCents}, {"opens_day", c.festivalOpensDay},
        {"cutoff_day", c.festivalCutoffDay}, {"finale_day", c.festivalDay}, {"trust_needed", c.festivalTrustNeeded},
        {"served_needed", c.festivalServedNeeded}});
    if (s.phase != Phase::Finished) {
        const Forecast f = forecast(c, s);
        out["forecast"] = object({{"day", f.day}, {"temp_lo", f.tempLo}, {"temp_hi", f.tempHi}, {"rain_pct", f.rainPct}, {"text", f.text}});
    }
    if (s.phase == Phase::Ready || s.phase == Phase::Open || s.phase == Phase::Report)
    {
        out["today"] = ledgerJson(c, s.today, s.phase == Phase::Open ? s.blocksDone : nBlocks);
        if (s.phase == Phase::Ready)  // the day has not been rolled yet: no placeholder weather to mistake for a leak
            for (const char* k : {"weather", "celsius", "quality_pct"}) out["today"].removeMember(k);
    }
    J hist(Json::arrayValue);
    for (const auto& d : s.history) hist.append(object({{"day", d.day}, {"cash_end_cents", d.cashEnd}, {"served", d.served}, {"headline", d.headline}}));
    out["history"] = hist;
    out["next_step"] = s.phase == Phase::Planning ? "festival_preview, then festival_commit"
                     : s.phase == Phase::Ready ? "festival_open (or festival_undo)"
                     : s.phase == Phase::Open ? "festival_step or festival_skip"
                     : s.phase == Phase::Report ? "festival_next" : "festival_week_result";
    return out;
}

std::string guardError(const State& s, const J& args) {
    if (args["expected_day"].asInt() != s.day) return "stale: the day changed. Read festival_get_state.";
    if (args["revision"].asInt() != s.revision) return "stale: the state revision changed. Read festival_get_state.";
    return {};
}

Plan planFrom(const Config& c, const State& s, const J& a) {
    Plan p = defaultPlan(c, s);
    p.location = a["location"].asInt();
    p.buy = {a["buy_lemons"].asInt(), a["buy_sugar"].asInt(), a["buy_ice"].asInt(), a["buy_cups"].asInt()};
    p.recipe = {a["lemons"].asInt(), a["sugar"].asInt(), a["ice"].asInt()};
    p.priceCents = a["price_cents"].asInt();
    p.buyCooler = a.get("buy_cooler", false).asBool();
    p.buyService = a.get("buy_service", false).asBool();
    const std::string f = a.get("festival", "none").asString();
    p.bookFestival = f == "book";
    p.declineFestival = f == "decline";
    return p;
}
J costJson(const CostBreakdown& b) {
    return object({{"purchases_cents", b.purchases}, {"rent_cents", b.rent}, {"permit_cents", b.permit}, {"event_fee_cents", b.eventFee},
                   {"upgrades_cents", b.upgrades}, {"total_cents", b.total}, {"cash_after_cents", b.cashAfter},
                   {"cups_possible", b.cupsPossible}, {"limiting_input", b.limiting}, {"quality_pct", b.qualityPct},
                   {"quality_note", "estimate at the forecast midpoint temperature; the realized temperature can differ on hot or cold days"}, {"unit_margin_cents", b.unitMarginCents}});
}
}  // namespace

bool isFestivalTool(const std::string& n) { return n.starts_with("festival_"); }

J festivalTools() {
    J out(Json::arrayValue);
    J planProps(Json::objectValue);
    planProps["location"] = integer(0, 2, "0 Suburbs, 1 Station, 2 Park (see locations in festival_get_state)");
    {
        const Config cfg;
        const char* const keys[] = {"buy_lemons", "buy_sugar", "buy_ice", "buy_cups"};
        for (int i = 0; i < 4; ++i) planProps[keys[i]] = integer(0, cfg.stockCap[i], "Units to buy this morning (optional, default 0); the stock cap is also the maximum held (see festival_get_state)");
    }
    {
        const Config cfg;
        const char* const keys[] = {"lemons", "sugar", "ice"};
        const int hi[] = {cfg.maxLemons, cfg.maxSugar, cfg.maxIce};
        for (int i = 0; i < 3; ++i) planProps[keys[i]] = integer(i == 2 ? 0 : 1, hi[i], "Per pitcher of 10 cups");
    }
    planProps["price_cents"] = integer(25, 300, "Cents per cup, multiple of 5");
    planProps["buy_cooler"] = boolean("Buy the cooler (ice melts less)");
    planProps["buy_service"] = boolean("Buy the service upgrade (more Rush capacity)");
    planProps["festival"] = object({{"type", "string"}, {"description", "none | book | decline (anything else is rejected)"}});
    auto withPlan = [&](bool guarded) {
        J props = planProps;
        props["expected_day"] = integer(1, 7, "Current day from festival_get_state");
        props["revision"] = integer(0, 1000000, "State revision from festival_get_state");
        J req(Json::arrayValue);
        for (const char* k : {"location", "lemons", "sugar", "ice", "price_cents"}) req.append(k);
        if (guarded) { req.append("expected_day"); req.append("revision"); }
        else { props.removeMember("expected_day"); props.removeMember("revision"); }
        return object({{"type", "object"}, {"properties", props}, {"required", req}, {"additionalProperties", false}});
    };
    out.append(tool("festival_get_state", "Festival Week (remake, schema festival-week/1): public brief, calendar, forecast, stock, festival eligibility and locked reasons. Never includes realized weather before the day opens. Money is in cents.", input({}), true));
    out.append(tool("festival_new_week", "Start a 7-day Festival Week in the first unused remake slot (separate from Classic slots). It never overwrites an unfinished week, but when every slot is taken it reuses the active finished week's slot, so read festival_week_result first: that result is replaced. Seed picks a reproducible challenge.", input({{"seed", integer(1, 2147483647, "Challenge seed")}}, {"seed"})));
    out.append(tool("festival_preview", "Price a morning plan without changing anything. Returns the cost breakdown, cups possible and unit margin. Invalid plans are rejected with a reason.", withPlan(true), true));
    out.append(tool("festival_commit", "Commit the morning plan: charges once, moves Planning to Ready. festival_undo reverses it exactly until the day opens.", withPlan(true)));
    out.append(tool("festival_undo", "Undo a committed plan before opening: refunds exactly.", guard({}, {})));
    out.append(tool("festival_open", "Open the stand (Ready to Open). Weather is revealed here. Then festival_step each block or festival_skip.", guard({}, {})));
    out.append(tool("festival_step", "Resolve the next of the three blocks (morning, rush, late). After the last the day settles and the report is ready.", guard({}, {})));
    out.append(tool("festival_skip", "Resolve all remaining blocks at once. Same result as watching.", guard({}, {})));
    out.append(tool("festival_next", "Accept the day report and go to the next morning, or finish the week after day 7.", guard({}, {})));
    out.append(tool("festival_week_result", "Week report: outcome, final cash against target, loss attribution, a counterfactual cue and the daily ledger. Available once the week is finished.", input({}), true));
    out.append(tool("festival_save", "Write the active remake slot (Planning or Report only).", input({})));
    return out;
}

std::expected<J, std::string> callFestival(FestivalPort& p, const std::string& name, const J& a) {
    auto fail = [](std::string why) { return std::unexpected(std::move(why)); };
    auto err = [&](const Err& e) { return std::unexpected(e.code + ": " + e.message); };
    State& s = p.state;
    const Config& c = p.cfg;
    if (name == "festival_get_state") return stateJson(p);
    if (name == "festival_new_week") {
        if (p.active() && s.phase != Phase::Finished) return fail("A Festival Week is already running. Finish it first.");
        if (!p.start(a["seed"].asUInt64())) return fail("Could not start a week: every remake slot holds an unfinished week, or the slot could not be written. Finish a week and call festival_new_week again; a finished week's slot is reused (pass the same seed to retry it).");
        p.touched();
        return stateJson(p);
    }
    if (name == "festival_week_result") {
        if (!p.active() || s.phase != Phase::Finished) return fail("The week is not finished.");
        const WeekReport r = weekReport(c, s);
        J days(Json::arrayValue);
        for (const auto& d : s.history) days.append(ledgerJson(c, d, nBlocks));
        return object({{"schema", festivalSchema}, {"outcome", std::string(outcomeName(s.outcome))}, {"final_cash_cents", r.finalCash},
            {"target_cents", r.target}, {"gap_cents", r.gap}, {"served", r.totalServed}, {"lost_price", r.lostPrice},
            {"lost_capacity", r.lostCapacity}, {"lost_stock", r.lostStock}, {"lost_margin_capacity_cents", r.lostMarginCapacityCents},
            {"lost_margin_stock_cents", r.lostMarginStockCents}, {"rent_cents", r.rentPaid}, {"purchases_cents", r.purchases},
            {"fees_cents", r.fees}, {"upgrades_cents", r.upgrades}, {"waste_cents", r.waste}, {"verdict", r.verdict},
            {"counterfactual_cue", r.cue}, {"days", days}});
    }
    if (!p.active()) return fail("No Festival Week is active. Call festival_new_week.");
    if (name == "festival_save") {
        if (s.phase != Phase::Planning && s.phase != Phase::Report) return fail("Save during planning or at the day report.");
        if (!p.save()) return fail("Could not write the remake slot.");
        return stateJson(p);
    }
    if (auto e = guardError(s, a); !e.empty()) return fail(e);
    if (const std::string f = a.get("festival", "none").asString(); f != "none" && f != "book" && f != "decline")
        return fail("bad_festival: festival must be none, book or decline.");
    if (name == "festival_preview") {
        auto r = preview(c, s, planFrom(c, s, a));
        if (!r) return err(r.error());
        return object({{"schema", festivalSchema}, {"revision", s.revision}, {"cost", costJson(*r)}});
    }
    Result<> r;
    if (name == "festival_commit") r = commit(c, s, planFrom(c, s, a));
    else if (name == "festival_undo") r = undo(c, s);
    else if (name == "festival_open") r = open(c, s);
    else if (name == "festival_step") { auto b = step(c, s); r = b ? Result<>{} : std::unexpected(b.error()); }
    else if (name == "festival_skip") r = skip(c, s);
    else if (name == "festival_next") r = next(c, s);
    else return fail("Unknown tool.");
    if (!r) return err(r.error());
    p.touched();
    return stateJson(p);
}
}
