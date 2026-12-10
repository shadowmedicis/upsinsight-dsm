// Battery estimates. A UPS over USB reports charge, runtime, voltage and a few dates; it does
// not report state of health, capacity or internal resistance. These are computed here from
// the live NUT values, the battery profile entered by the administrator and test history.
//
//   State of Health   runtime reported by the UPS at full charge / runtime of a new pack at the
//                     same load (Peukert's law at the C20 rating), capped at 100 %.
//   Usable capacity   SoH × nominal pack energy.
//   Internal resist.  measured during each safe deep test: voltage step when the load moves to
//                     the battery / battery current (see daemon.cpp). Trend against the first
//                     measurement of the pack; absolute values are indicative only.
//   Service life      chemistry's design life, halved for every 8 °C above 25 °C.
#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace upsi {

namespace {
const Chemistry kChem[] = {
    // usable: calibrated on published UPS runtime charts (APC Back-UPS Pro 900, new 2 × 12 V 9 Ah
    // pack: about 50 min at 100 W); covers inverter losses at low load and the UPS's cut-off.
    {"agm", 3, 5, 1.10, 0.55, 10.5},
    {"agm_long", 6, 8, 1.10, 0.55, 10.5},
    {"gel", 4, 7, 1.12, 0.55, 10.5},
    {"lifepo4", 8, 12, 1.03, 0.75, 10.0},
};
constexpr double kInverterEfficiency = 0.85;
}  // namespace

const Chemistry& chemistry(const std::string& key) {
    for (auto& c : kChem) if (key == c.key) return c;
    return kChem[0];
}

double packVolts(const Json& p) { return p.get("blocks").num(2) * p.get("blockVolts").num(12); }
double packWh(const Json& p) { return packVolts(p) * p.get("blockAh").num(9); }

double modelRuntimeMin(const Json& p, double loadW) {
    if (loadW < 1) loadW = 1;
    const Chemistry& c = chemistry(p.get("chemistry").str());
    double ah = p.get("blockAh").num(9), v = packVolts(p);
    if (v <= 0 || ah <= 0) return 0;
    double amps = loadW / (kInverterEfficiency * v);
    double hours = 20.0 * std::pow(ah / (amps * 20.0), c.peukert);   // Peukert, rated at 20 h
    return hours * 60.0 * c.usable;
}

double runtimeAt100W(const Json& p, double runtimeMin, double loadW) {
    if (runtimeMin <= 0 || loadW <= 0) return -1;
    double k = chemistry(p.get("chemistry").str()).peukert;
    return runtimeMin * std::pow(loadW / 100.0, k);
}

double lifeAtTemp(const Json& p) {
    const Chemistry& c = chemistry(p.get("chemistry").str());
    double t = p.get("roomTemp").num(25), mid = (c.lifeMin + c.lifeMax) / 2;
    double f = t > 25 ? std::pow(2.0, -(t - 25) / 8.0) : 1.0;
    if (std::strcmp(c.key, "lifepo4") == 0 && t > 25) f = std::pow(2.0, -(t - 25) / 15.0);   // much less sensitive
    return mid * f;
}

time_t parseDate(const std::string& s) {
    int y = 0, m = 0, d = 1;
    char sep;
    if (s.size() >= 7 && sscanf(s.c_str(), "%4d%c%2d", &y, &sep, &m) == 3 && y > 1990 && (sep == '-' || sep == '/')) {
        if (s.size() >= 10) sscanf(s.c_str() + 8, "%2d", &d);
    } else if (s.size() == 8 && sscanf(s.c_str(), "%2d/%2d/%2d", &m, &d, &y) == 3) {   // APC: MM/DD/YY
        y += 2000;
    } else {
        return 0;
    }
    if (m < 1 || m > 12 || d < 1 || d > 31 || y > 2100) return 0;
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_hour = 12;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

// APC units that were never told about a battery replacement report a factory default
// (2001/09/25 on Back-UPS): a battery.date older than the UPS or the battery is ignored.
static bool batteryDateValid(const Json& dv) {
    time_t b = parseDate(dv.get("batteryDate").str());
    if (b <= 0) return false;
    for (const char* k : {"upsMfrDate", "batteryMfrDate"}) {
        time_t m = parseDate(dv.get(k).str());
        if (m > 0 && b < m - 31 * 86400) return false;
    }
    return true;
}

long monthsSince(const std::string& date, time_t now) {
    time_t t = parseDate(date);
    if (t <= 0 || t > now) return t > now ? 0 : -1;
    return (long)((now - t) / (86400.0 * 30.44));
}

bool fitLine(const std::vector<std::pair<double, double>>& pts, double& slope, double& intercept) {
    if (pts.size() < 2) return false;
    double n = (double)pts.size(), sx = 0, sy = 0, sxx = 0, sxy = 0;
    double x0 = pts[0].first;   // numerical range: work relative to the first point
    for (auto& p : pts) { double x = p.first - x0; sx += x; sy += p.second; sxx += x * x; sxy += x * p.second; }
    double den = n * sxx - sx * sx;
    if (std::fabs(den) < 1e-9) return false;
    slope = (n * sxy - sx * sy) / den;
    intercept = (sy - slope * sx) / n - slope * x0;
    return true;
}

Json computeHealth(const Json& profile, const Json& dv, const Json& battery, const Json& tests,
                   const std::vector<std::pair<double, double>>& daily, const Json& synology, time_t now) {
    (void)synology;
    Json h = Json::object();
    const double wh = packWh(profile);
    h["packWh"] = std::round(wh);
    h["packVolts"] = packVolts(profile);
    h["lifeMin"] = chemistry(profile.get("chemistry").str()).lifeMin;
    h["lifeMax"] = chemistry(profile.get("chemistry").str()).lifeMax;
    h["lifeAtTemp"] = std::round(lifeAtTemp(profile) * 10) / 10;

    // ---- state of health
    double load = dv.get("loadW").num(-1), charge = dv.get("charge").num(-1), rt = dv.get("runtimeS").num(-1);
    Json soh;
    double modelNow = load > 0 ? modelRuntimeMin(profile, load) : -1;
    // The UPS's runtime only says something about the battery when it is computed for a load the
    // UPS measured: with the NAS power draw entered by hand (UPS reading 0 W, e.g. Ellipse ECO whose
    // 36 min is a fixed table value) it would give a meaningless SoH.
    const bool measured = dv.get("loadSource").str() != "profile";
    if (measured && load >= 10 && charge >= 90 && rt > 0 && modelNow > 0 && !dv.get("onBattery").b()) {
        soh = std::round(std::min(100.0, (rt / 60.0) / (charge / 100.0) / modelNow * 100.0));
    } else if (battery.get("lastSoh").isNumber()) {
        soh = battery.get("lastSoh");
    }
    h["soh"] = soh;
    h["sohLevel"] = !soh.isNumber() ? "unknown" : soh.num() >= 80 ? "good" : soh.num() >= 70 ? "fair" : "poor";
    h["usableWh"] = soh.isNumber() ? Json(std::round(wh * soh.num() / 100)) : Json();
    h["modelRuntimeMin"] = modelNow > 0 ? Json(std::round(modelNow)) : Json();
    h["runtime100"] = measured && load > 0 && rt > 0 ? Json(std::round(runtimeAt100W(profile, rt / 60.0, load))) : Json();

    // ---- internal resistance: measured at each safe deep test since the pack was installed
    double since = battery.get("since").num(0);
    std::vector<std::pair<double, double>> ir;
    Json irTrend = Json::array();
    for (const Json& t : tests.elems()) {
        if (!t.get("ir").isNumber() || t.get("t").num() < since) continue;
        ir.emplace_back(t.get("t").num(), t.get("ir").num());
    }
    for (const Json& o : battery.get("irOutages").elems())   // also measured at real outages (voltage step at the transfer)
        if (o.get("ir").isNumber() && o.get("t").num() >= since) ir.emplace_back(o.get("t").num(), o.get("ir").num());
    std::sort(ir.begin(), ir.end());
    for (auto& p : ir) { Json a = Json::array(); a.push((long long)p.first); a.push(p.second); irTrend.push(a); }
    h["irTrend"] = irTrend;
    double base = battery.get("irBaseline").num(ir.empty() ? -1 : ir.front().second);
    h["irBaseline"] = base > 0 ? Json(base) : Json();
    h["ir"] = ir.empty() ? Json() : Json(ir.back().second);
    h["irDeltaPct"] = !ir.empty() && base > 0 ? Json(std::round((ir.back().second / base - 1) * 100)) : Json();

    // ---- age: what the administrator entered, else what the UPS stores
    std::string start, source;
    if (!profile.get("installed").str().empty()) { start = profile.get("installed").str(); source = "installed"; }
    else if (batteryDateValid(dv)) { start = dv.get("batteryDate").str(); source = "battery.date"; }
    else if (parseDate(dv.get("batteryMfrDate").str()) > 0) { start = dv.get("batteryMfrDate").str(); source = "battery.mfr.date"; }
    long months = start.empty() ? -1 : monthsSince(start, now);
    h["ageMonths"] = months >= 0 ? Json((long long)months) : Json();
    h["ageSource"] = source;
    h["ageStart"] = start;

    // ---- replacement projection: earliest of resistance +50 %, SoH 70 %, service life
    struct Cand { double t; const char* why; };
    std::vector<Cand> c;
    double slope, icpt;
    if (ir.size() >= 2 && base > 0 && fitLine(ir, slope, icpt) && slope > 0) c.push_back({(base * 1.5 - icpt) / slope, "ir"});
    if (daily.size() >= 14) {
        double m100 = modelRuntimeMin(profile, 100);
        std::vector<std::pair<double, double>> s;
        for (auto& p : daily) if (p.second > 0 && m100 > 0) s.emplace_back(p.first, std::min(100.0, p.second / m100 * 100));
        if (fitLine(s, slope, icpt) && slope < 0) c.push_back({(70 - icpt) / slope, "soh"});
    }
    if (months >= 0) c.push_back({(double)parseDate(start) + lifeAtTemp(profile) * 365.25 * 86400, "age"});
    if (soh.isNumber() && soh.num() < 70) c.push_back({(double)now, "soh"});
    if (dv.get("replaceBattery").b()) c.push_back({(double)now, "ups"});
    Json rb, why;
    if (!c.empty()) {
        auto best = *std::min_element(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.t < b.t; });
        rb = (long long)std::max(best.t, (double)now);
        why = best.why;
    }
    h["replaceBy"] = rb;
    h["replaceWhy"] = why;
    h["cycles"] = battery.get("cycles").i(0);
    return h;
}

// Advice: codes and arguments; the application turns them into sentences (English, French).
Json computeAdvice(const Json& profile, const Json& dv, const Json& h, const Json& synology) {
    Json out = Json::array();
    auto add = [&](const char* kind, const char* code, Json args) {
        Json a = Json::object();
        a["kind"] = kind;
        a["code"] = code;
        a["args"] = args;
        out.push(a);
    };
    auto args = [](std::initializer_list<Json> l) { Json a = Json::array(); for (auto& x : l) a.push(x); return a; };

    bool replaceNow = dv.get("replaceBattery").b() || (h.get("soh").isNumber() && h.get("soh").num() < 70) ||
                      (h.get("irDeltaPct").isNumber() && h.get("irDeltaPct").num() >= 50);
    if (replaceNow) add("replace", dv.get("replaceBattery").b() ? "replaceUps" : "replaceNow", args({h.get("soh"), h.get("irDeltaPct")}));
    else if (h.get("irDeltaPct").isNumber() && h.get("ageMonths").isNumber())
        add("plan", "planIr", args({h.get("irDeltaPct"), h.get("ageMonths"), h.get("irBaseline").isNumber() ? Json(std::round(h.get("irBaseline").num() * 1.5)) : Json(), h.get("replaceBy")}));
    else if (h.get("replaceBy").isNumber())
        add("plan", "planDate", args({h.get("replaceBy"), h.get("replaceWhy")}));
    else
        add("plan", "planUnknown", args({}));

    double temp = profile.get("roomTemp").num(25);
    if (temp > 25) {
        Json cool = profile;
        cool["roomTemp"] = 25;
        double gain = lifeAtTemp(cool) - lifeAtTemp(profile);
        add("heat", "heat", args({(long long)temp, std::round(gain * 2) / 2}));
    }

    double rtMin = dv.get("runtimeS").num(-1) / 60.0;
    double safe = synology.get("safeModeMinutes").num(-1);   // -1: DSM waits for low battery
    if (rtMin > 0) {
        double need = (safe > 0 ? safe : 0) + 3;   // a Safe Mode shutdown takes about 3 minutes
        bool ok = rtMin >= need * 1.5;
        add(ok ? "ok" : "warn", ok ? "runtimeOk" : "runtimeShort",
            args({std::round(rtMin), dv.get("loadW").num(0) > 0 ? Json(std::round(dv.get("loadW").num())) : Json(),   // some UPS report no load
                  safe > 0 ? Json(std::round(safe)) : Json()}));
    }
    if (std::strcmp(chemistry(profile.get("chemistry").str()).key, "lifepo4") != 0) add("tip", "tipDeep", args({}));
    if (profile.get("installed").str().empty()) add("tip", "tipProfile", args({}));
    return out;
}

}  // namespace upsi
