#include "mcp_game.h"
#include <json/json.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <memory>
#include <ranges>

namespace lt::mcp {
namespace {
using J = Json::Value;
using Pair = std::pair<std::string, J>;
J object(std::initializer_list<Pair> fields) {
    J value(Json::objectValue);
    for (const auto& [key, item] : fields) value[key] = item;
    return value;
}
J strings(std::initializer_list<const char*> values) {
    J list(Json::arrayValue);
    for (const auto* value : values) list.append(value);
    return list;
}
J integer(int min, int max, const char* description) {
    return object({{"type","integer"},{"minimum",min},{"maximum",max},{"description",description}});
}
J input(std::initializer_list<Pair> properties, std::initializer_list<const char*> required = {}) {
    return object({{"type","object"},{"properties",object(properties)},{"required",strings(required)},
                   {"additionalProperties",false}});
}
J tool(const char* name, const char* description, const J& schema, bool readOnly = false) {
    return object({{"name",name},{"description",description},{"inputSchema",schema},
                   {"annotations",object({{"readOnlyHint",readOnly},{"openWorldHint",false},
                     {"destructiveHint",!readOnly},{"idempotentHint",readOnly}})}});
}
const J& tools() {
    static const J list = [] {
        J out(Json::arrayValue);
        out.append(tool("get_state","Inspect the live stand, forecast, stock, results and current phase. Cash is in dollars; *_cents fields are cents.",input({}),true));
        out.append(tool("get_shop","Get supply-pack sizes and costs, locations, marketing, upgrades and staff. IDs are stable.",input({}),true));
        out.append(tool("new_career","Start in the first unused save slot from the title. Never overwrites an occupied slot.",input({
            {"name",object({{"type","string"},{"minLength",1},{"maxLength",20},{"description","Printable ASCII company name"}})},
            {"seed",integer(1,2147483647,"Optional fixed seed for reproducible challenges")}
        },{"name"})));
        out.append(tool("load_career","Load an existing slot from the title screen. Does not write a save.",input({{"slot",integer(1,3,"Save slot number")}},{"slot"})));
        out.append(tool("buy_supplies","Buy a single supply pack during planning. Stock caps and available cash apply.",input({
            {"kind",integer(0,3,"0 lemons, 1 sugar, 2 ice, 3 cups")},{"pack",integer(1,3,"Pack number from get_shop")}},{"kind","pack"})));
        out.append(tool("set_recipe","Set the pitcher recipe and retail price together. Price must be in 25-cent increments.",input({
            {"lemons",integer(0,10,"Lemons per pitcher")},{"sugar",integer(0,10,"Sugar per pitcher")},
            {"ice",integer(0,10,"Ice per pitcher")},{"price_cents",integer(25,500,"Cents per cup")}},
            {"lemons","sugar","ice","price_cents"})));
        out.append(tool("manage_stand","Optionally choose a location, marketing tier, buy one upgrade, or set either staff member's employment. All changes apply together or none do.",input({
            {"location",integer(0,9,"Location ID from get_shop")},{"marketing",integer(0,3,"Marketing ID from get_shop")},
            {"upgrade",integer(0,12,"Upgrade ID from get_shop")},{"cashier",object({{"type","boolean"}})},
            {"mascot",object({{"type","boolean"}})}
        })));
        out.append(tool("sell_day","Open for the expected day, simulate sales with the game's real rules, and show the results screen. Does not advance the calendar.",input({
            {"expected_day",integer(1,2147483647,"Current day from get_state; prevents accidentally selling twice")}},{"expected_day"})));
        out.append(tool("next_morning","Accept results and advance the expected day once. Reports bankruptcy if cash is negative.",input({
            {"expected_day",integer(1,2147483647,"Day shown on the results screen")}},{"expected_day"})));
        out.append(tool("save_stand","Save to the current career slot during planning (results must be accepted first).",input({})));
        for (const auto& extra : festivalTools()) out.append(extra);
        return out;
    }();
    return list;
}
const char* phaseName(Phase phase) {
    switch (phase) {
        case Phase::title: return "title";
        case Phase::setup: return "setup";
        case Phase::planning: return "planning";
        case Phase::animation: return "animation";
        case Phase::results: return "results";
        case Phase::bankrupt: return "bankrupt";
    }
    return "unavailable";
}
double dollars(double value) { return std::round(value * 100) / 100; }
J result(const DayResult& r) {
    return object({{"day",r.day},{"customers",r.customers},{"missed",r.missed},{"sold",r.sold},
        {"revenue",dollars(r.revenue)},{"stock_used",dollars(r.stockUsed)},{"stock_lost",dollars(r.stockLost)},
        {"rent",dollars(r.rent)},{"wages",dollars(r.wages)},{"marketing_spend",dollars(r.marketing)},
        {"earnings",dollars(r.earnings)},{"ice_melted",r.meltedIce},{"cash_after",dollars(r.cashAfter)}});
}
J state(const GamePort& port) {
    const auto& s = port.state;
    const auto phase = port.phase();
    auto out = object({{"phase",phaseName(phase)},{"active",s.valid && phase != Phase::title}});
    if (!s.valid || phase == Phase::title) return out;
    out["company"] = s.company;
    out["day"] = s.day;
    out["cash"] = dollars(s.cash);
    out["bankrupt"] = s.bankrupt();
    out["location"] = object({{"id",s.location},{"name",locations()[s.location].name},{"daily_rent",locations()[s.location].rent}});
    out["marketing"] = s.marketing;
    out["staff"] = object({{"cashier",s.staff[0]},{"mascot",s.staff[1]},{"daily_wages",s.dailyWages()}});
    out["inventory"] = object({{"lemons",s.inv[LEMONS]},{"sugar",s.inv[SUGAR]},{"ice",s.inv[ICE]},{"cups",s.inv[CUPS]}});
    out["recipe"] = object({{"lemons",s.recipe[0]},{"sugar",s.recipe[1]},{"ice",s.recipe[2]},
        {"price_cents",static_cast<int>(std::lround(s.price * 100))},{"taste_stars",s.tasteStars()},
        {"cost_per_cup",dollars(s.costPerCup())},{"producible_cups",s.producibleCups()}});
    out["weather"] = object({{"condition",weatherName(s.weather)},{"celsius",s.temp},
        {"tomorrow",weatherName(s.nextWeather)},{"tomorrow_celsius",s.nextTemp},
        {"expected_customers",static_cast<int>(std::lround(s.expectedCustomers()))}});
    J history(Json::arrayValue);
    for (const auto& r : s.history | std::views::drop(s.history.size() > 5 ? s.history.size() - 5 : 0)) {
        history.append(result(r));
    }
    out["recent_days"] = history;
    return out;
}
J shop(const GameState& s) {
    J packs(Json::arrayValue), places(Json::arrayValue), staff(Json::arrayValue), ads(Json::arrayValue), upgradesList(Json::arrayValue);
    for (auto [id, def] : supplies() | std::views::enumerate) {
        J choices(Json::arrayValue);
        for (auto [i, pack] : def.packs | std::views::enumerate)
            choices.append(object({{"pack",static_cast<int>(i)+1},{"quantity",pack.qty},{"price",pack.price},
                {"fits_in_stock",s.inv[id]+pack.qty<=def.cap}}));
        packs.append(object({{"kind",static_cast<int>(id)},{"name",def.name},{"stock_cap",def.cap},{"packs",choices}}));
    }
    for (auto [id, place] : locations() | std::views::enumerate)
        places.append(object({{"id",static_cast<int>(id)},{"name",place.name},{"daily_rent",place.rent},{"traffic",place.traffic}}));
    for (auto [id, ad] : marketingTiers() | std::views::enumerate)
        ads.append(object({{"id",static_cast<int>(id)},{"label",ad.label},{"daily_cost",ad.cost}}));
    for (auto [id, member] : staffDefs() | std::views::enumerate)
        staff.append(object({{"key",id==0?"cashier":"mascot"},{"name",member.name},{"daily_wage",member.wage},{"effect",member.effect}}));
    for (auto [id, up] : upgrades() | std::views::enumerate)
        upgradesList.append(object({{"id",static_cast<int>(id)},{"name",up.name},{"price",up.price},{"effect",up.effect},{"owned",s.owned[id]}}));
    return object({{"supplies",packs},{"locations",places},{"marketing",ads},{"staff",staff},{"upgrades",upgradesList}});
}
std::string validate(const J& schema, const J& args) {
    if (!args.isObject()) return "Arguments must be an object.";
    for (const auto& key : schema["required"]) if (!args.isMember(key.asString())) return "Missing: " + key.asString();
    for (const auto& key : args.getMemberNames()) {
        const J& spec = schema["properties"][key];
        const J& v = args[key];
        if (spec.isNull()) return "Unknown argument: " + key;
        const auto type = spec["type"].asString();
        if (type == "integer" && ((v.type()!=Json::intValue && v.type()!=Json::uintValue) ||
            !v.isInt() || v.asInt()<spec["minimum"].asInt() || v.asInt()>spec["maximum"].asInt())) return "Integer out of range: "+key;
        if (type == "boolean" && !v.isBool()) return "Expected boolean: "+key;
        if (type == "string" && (!v.isString() || v.asString().empty() || v.asString().size()>20 ||
            !std::ranges::all_of(v.asString(),[](unsigned char c){return c>=32 && c<127;}))) return "Use a 1–20 byte printable ASCII name.";
    }
    return {};
}
std::expected<J, std::string> call(GamePort& p, const std::string& name, const J& args) {
    auto& s = p.state;
    auto fail = [](std::string why) { return std::unexpected(std::move(why)); };
    if (isFestivalTool(name)) {
        if (!p.festival) return fail("Festival Week is not available in this session.");
        return callFestival(*p.festival, name, args);
    }
    if (name == "get_state") return state(p);
    if (name == "get_shop") return shop(s);
    if (name == "new_career" || name == "load_career") {
        if (p.phase() != Phase::title) return fail("Return to the title before opening a career.");
        const bool ok = name=="new_career" ? p.newCareer(args["name"].asString(),args.get("seed",0).asUInt64())
                                          : p.loadSlot(args["slot"].asInt());
        if (!ok) return fail(name=="new_career" ? "Could not create the career in an empty slot." : "The slot has no valid save.");
        return state(p);
    }
    if (name=="next_morning") {
        if (p.phase()!=Phase::results || args["expected_day"].asInt()!=s.day) return fail("Day or phase changed. Read get_state before advancing.");
        p.nextMorning();
        return state(p);
    }
    if (p.phase()!=Phase::planning) return fail("This action requires the planning screen. Read get_state.");
    if (name=="buy_supplies") {
        if (!s.buyPack(args["kind"].asInt(),args["pack"].asInt()-1)) return fail("Not enough cash or storage for this pack.");
    } else if (name=="set_recipe") {
        const int cents = args["price_cents"].asInt();
        if (cents%25) return fail("Price must be a multiple of 25 cents.");
        s.recipe = {args["lemons"].asInt(),args["sugar"].asInt(),args["ice"].asInt()};
        s.price = cents/100.0;
    } else if (name=="manage_stand") {
        auto next = s;
        if (args.isMember("upgrade") && !next.buyUpgrade(args["upgrade"].asInt())) return fail("Upgrade already owned or unaffordable.");
        if (args.isMember("location") && !next.setLocation(args["location"].asInt())) return fail("Cannot cover the first day's rent.");
        if (args.isMember("marketing")) next.marketing = args["marketing"].asInt();
        if (args.isMember("cashier")) next.staff[0] = args["cashier"].asBool();
        if (args.isMember("mascot")) next.staff[1] = args["mascot"].asBool();
        s = std::move(next);
    } else if (name=="sell_day") {
        if (args["expected_day"].asInt()!=s.day) return fail("Day changed. Read get_state before selling.");
        p.sell();
    } else if (name=="save_stand") {
        if (!p.save()) return fail("Could not write the current save slot.");
    } else return fail("Unknown tool.");
    return state(p);
}
std::string serialize(const J& value) {
    Json::StreamWriterBuilder opts;
    opts["indentation"] = "";
    return Json::writeString(opts, value);
}
J rpcError(const J& id, int code, const char* why) {
    return object({{"jsonrpc","2.0"},{"id",id},{"error",object({{"code",code},{"message",why}})}});
}
J toolResult(const std::expected<J,std::string>& result) {
    J content(Json::arrayValue);
    content.append(object({{"type","text"},{"text",result?serialize(*result):result.error()}}));
    auto out=object({{"content",content},{"isError",!result.has_value()}});
    if (result) out["structuredContent"]=*result;
    return out;
}
} // namespace

std::string GameProtocol::reply(std::string_view message) {
    Json::CharReaderBuilder parser;
    parser["rejectDupKeys"]=true;
    parser["failIfExtra"]=true;
    parser["allowComments"]=false;
    parser["allowTrailingCommas"]=false;
    parser["stackLimit"]=32;
    J request;
    std::string err;
    const std::unique_ptr<Json::CharReader> reader(parser.newCharReader());
    try {
        if (!reader->parse(message.data(),message.data()+message.size(),&request,&err))
            return serialize(rpcError(J{},-32700,"Parse error"));
        if (!request.isObject() || request["jsonrpc"]!="2.0" || !request["method"].isString())
            return serialize(rpcError(J{},-32600,"Invalid Request"));
        if (!request.isMember("id")) return {}; // MCP notifications have no response.
        const auto id=request["id"];
        if (!id.isString() && !id.isIntegral()) return serialize(rpcError(J{},-32600,"Invalid request ID"));
        const auto method=request["method"].asString();
        const auto params=request.get("params",J(Json::objectValue));
        if (!params.isObject()) return serialize(rpcError(id,-32602,"Invalid params"));
        J result(Json::objectValue);
        if (method=="initialize") {
            // Explicitly support the version implemented by Kelir's stdio client.
            result=object({{"protocolVersion","2025-06-18"},{"capabilities",object({{"tools",J(Json::objectValue)}})},
                {"serverInfo",object({{"name","lemonade-tycoon"},{"version","1.0.0"}})},
                {"instructions","Play the running game. Read get_state and get_shop before acting. Sell a day, then accept results with next_morning."}});
        } else if (method=="tools/list") result["tools"]=tools();
        else if (method=="tools/call") {
            if (!params["name"].isString()) return serialize(rpcError(id,-32602,"Invalid tool name"));
            const auto name=params["name"].asString();
            const auto it=std::ranges::find_if(tools(),[&](const J& t){return t["name"]==name;});
            if (it==tools().end()) return serialize(rpcError(id,-32602,"Unknown tool"));
            const auto args=params.get("arguments",J(Json::objectValue));
            if (auto error=validate((*it)["inputSchema"],args); !error.empty()) result=toolResult(std::unexpected(error));
            else result=toolResult(call(port_,name,args));
        } else if (method!="ping") return serialize(rpcError(id,-32601,"Method not found"));
        return serialize(object({{"jsonrpc","2.0"},{"id",id},{"result",result}}));
    } catch (const std::exception&) {
        const auto id=request.isObject()?request.get("id",J{}):J{};
        return serialize(rpcError(id,-32603,"Request could not be processed"));
    }
}
}
