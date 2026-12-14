// Settings: <var>/settings.json, written by the web API, read by the daemon.
#include "app.h"

#include <algorithm>
#include <cmath>

namespace upsi {

Json defaultSettings() {
    static const char* text = R"({
      "nut": {"host": "127.0.0.1", "port": 3493, "ups": "", "pollSeconds": 5},
      "profile": {"chemistry": "agm", "blocks": 2, "blockVolts": 12, "blockAh": 9,
                  "installed": "", "reference": "", "roomTemp": 25, "loadW": 0},
      "alerts": {"onBattery": true, "lowBattery": true, "lowRuntimeMin": 10, "replace": true,
                 "soh": true, "sohBelow": 70, "ir": true, "irAbove": 50, "age": true, "ageYears": 4,
                 "testFailed": true, "inputRange": false, "inputLow": 207, "inputHigh": 253, "linkLost": true,
                 "frequency": false},
      "power": {"sagPct": 10, "swellPct": 10, "freqTol": 1.0, "price": 0, "currency": ""},
      "tests": {"floor": 60, "minRuntimeMin": 15, "minVoltage": 0, "maxMinutes": 30,
                "quick": "monthly", "deep": "quarterly", "day": 1, "hour": 3},
      "history": {"days": 30, "debug": true}
    })";
    return Json::parse(text);
}

namespace {

long long clampInt(const Json& v, long long def, long long lo, long long hi) {
    long long x = v.isNumber() ? (long long)std::llround(v.num()) : def;
    return std::max(lo, std::min(hi, x));
}

double clampNum(const Json& v, double def, double lo, double hi) {
    double x = v.isNumber() ? v.num() : def;
    if (std::isnan(x)) x = def;
    return std::max(lo, std::min(hi, x));
}

std::string oneOf(const Json& v, const std::string& def, std::initializer_list<const char*> allowed) {
    for (const char* a : allowed) if (v.str() == a) return a;
    return def;
}

bool boolOr(const Json& v, bool def) { return v.isBool() ? v.b() : def; }

// Free text kept short and printable.
std::string text(const Json& v, size_t max) {
    std::string s;
    for (char c : v.str()) if ((unsigned char)c >= 0x20 && c != 0x7f) s += c;
    if (s.size() > max) {
        s.resize(max);
        size_t n = s.size();   // not inside a UTF-8 character
        while (n > 0 && ((unsigned char)s[n - 1] & 0xC0) == 0x80) n--;
        if (n > 0 && ((unsigned char)s[n - 1] & 0xC0) == 0xC0) {
            unsigned char lead = (unsigned char)s[n - 1];
            size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
            if (s.size() - (n - 1) < need) s.resize(n - 1);
        }
    }
    return s;
}

bool validHost(const std::string& h) {
    return !h.empty() && h.size() <= 253 &&
           std::all_of(h.begin(), h.end(), [](char c) { return isalnum((unsigned char)c) || c == '.' || c == '-' || c == ':' || c == '_'; });
}

}  // namespace

// Rebuilt from scratch: unknown keys are dropped, values are bounded.
Json sanitizeSettings(const Json& c) {
    Json d = defaultSettings();
    Json o = Json::object();

    const Json& n = c.get("nut");
    std::string host = n.get("host").str();
    o["nut"]["host"] = validHost(host) ? host : d.get("nut").get("host").str();
    o["nut"]["port"] = clampInt(n.get("port"), 3493, 1, 65535);
    std::string ups = n.get("ups").str();
    bool upsOk = ups.size() <= 64 && std::all_of(ups.begin(), ups.end(), [](char ch) { return isalnum((unsigned char)ch) || ch == '-' || ch == '_' || ch == '.'; });
    o["nut"]["ups"] = upsOk ? ups : "";
    o["nut"]["pollSeconds"] = clampInt(n.get("pollSeconds"), 5, 2, 60);

    const Json& p = c.get("profile");
    o["profile"]["chemistry"] = oneOf(p.get("chemistry"), "agm", {"agm", "agm_long", "gel", "lifepo4"});
    o["profile"]["blocks"] = clampInt(p.get("blocks"), 2, 1, 40);
    o["profile"]["blockVolts"] = clampNum(p.get("blockVolts"), 12, 2, 52);
    o["profile"]["blockAh"] = clampNum(p.get("blockAh"), 9, 1, 1000);
    std::string inst = text(p.get("installed"), 10);
    o["profile"]["installed"] = parseDate(inst) > 0 ? inst : "";
    o["profile"]["reference"] = text(p.get("reference"), 80);
    o["profile"]["roomTemp"] = clampInt(p.get("roomTemp"), 25, 0, 50);
    // power drawn by what the UPS feeds, for UPSs that report 0 W at a low load (Eaton Ellipse ECO)
    o["profile"]["loadW"] = clampInt(p.get("loadW"), 0, 0, 5000);

    const Json& a = c.get("alerts");
    const Json& da = d.get("alerts");
    for (const char* k : {"onBattery", "lowBattery", "replace", "soh", "ir", "age", "testFailed", "inputRange", "linkLost", "frequency"})
        o["alerts"][k] = boolOr(a.get(k), da.get(k).b());
    o["alerts"]["lowRuntimeMin"] = clampInt(a.get("lowRuntimeMin"), 10, 1, 120);
    o["alerts"]["sohBelow"] = clampInt(a.get("sohBelow"), 70, 10, 95);
    o["alerts"]["irAbove"] = clampInt(a.get("irAbove"), 50, 10, 200);
    o["alerts"]["ageYears"] = clampInt(a.get("ageYears"), 4, 1, 15);
    o["alerts"]["inputLow"] = clampInt(a.get("inputLow"), 207, 80, 260);
    o["alerts"]["inputHigh"] = clampInt(a.get("inputHigh"), 253, 100, 300);

    const Json& t = c.get("tests");
    o["tests"]["floor"] = clampInt(t.get("floor"), 60, 40, 90);   // never below 40 %
    o["tests"]["minRuntimeMin"] = clampInt(t.get("minRuntimeMin"), 15, 5, 120);
    o["tests"]["minVoltage"] = clampNum(t.get("minVoltage"), 0, 0, 600);   // 0: 11.5 V per 12 V block
    o["tests"]["maxMinutes"] = clampInt(t.get("maxMinutes"), 30, 5, 90);
    o["tests"]["quick"] = oneOf(t.get("quick"), "monthly", {"off", "weekly", "monthly"});
    o["tests"]["deep"] = oneOf(t.get("deep"), "quarterly", {"off", "monthly", "quarterly", "yearly"});
    o["tests"]["day"] = clampInt(t.get("day"), 1, 1, 28);
    o["tests"]["hour"] = clampInt(t.get("hour"), 3, 0, 23);

    // power quality: what counts as an incident, around the nominal values the UPS reports
    const Json& pw = c.get("power");
    o["power"]["sagPct"] = clampInt(pw.get("sagPct"), 10, 3, 30);
    o["power"]["swellPct"] = clampInt(pw.get("swellPct"), 10, 3, 30);
    o["power"]["freqTol"] = std::round(clampNum(pw.get("freqTol"), 1.0, 0.2, 5.0) * 10) / 10;
    // electricity price per kWh for the energy cost (0: not shown) and its currency symbol
    o["power"]["price"] = std::round(clampNum(pw.get("price"), 0, 0, 100) * 10000) / 10000;
    o["power"]["currency"] = text(pw.get("currency"), 6);

    // history and incidents kept 1 day to 1 year (default 1 month); "minuteDays" was its name in 0.1.0 builds
    const Json& h = c.get("history");
    o["history"]["days"] = clampInt(h.get("days").isNumber() ? h.get("days") : h.get("minuteDays"), 30, 1, 365);
    // detailed debug log: beta builds only, on by default there
    o["history"]["debug"] = UPSI_BETA ? boolOr(h.get("debug"), true) : false;
    return o;
}

Json loadSettings(const std::string& file) {
    Json j = readJsonFile(file);
    return j.isObject() ? sanitizeSettings(j) : sanitizeSettings(defaultSettings());
}

}  // namespace upsi
