// Per-minute history and power incidents, shared by the daemon (writes) and the web API (reads).
//
// One file per local day keeps the retention cheap: removing a day is deleting a file, and
// nothing is rewritten on the system partition. A year of minutes is about 40 MB.
#include "app.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace upsi {

const char* const kMinuteColumns[] = {"t",   "loadPct", "inV",   "inMin", "inMax", "charge", "runtimeS", "battV",
                                      "obS", "hz",      "hzMin", "hzMax", "outV",  "loadW",  "boostS",   "trimS"};
const int kMinuteColumnCount = 16;

namespace {

std::string dayName(long long t) {
    time_t tt = (time_t)t;
    struct tm tm;
    localtime_r(&tt, &tm);
    char b[16];
    strftime(b, sizeof b, "%Y-%m-%d", &tm);
    return b;
}

std::vector<double> parseRow(const std::string& line) {
    std::vector<double> v;
    std::stringstream ss(line);
    for (std::string c; std::getline(ss, c, ',');) v.push_back(toNum(c, 0));
    // rows written before a column existed read as 0 for it
    while ((int)v.size() < kMinuteColumnCount) v.push_back(0);
    return v;
}

}  // namespace

std::string minuteFile(const std::string& var, long long t) { return var + "/history/minutes/" + dayName(t) + ".csv"; }

Json readMinutes(const std::string& var, long long from, long long to, int maxPoints, const Json& recent) {
    if (maxPoints < 10) maxPoints = 10;
    if (maxPoints > 5000) maxPoints = 5000;
    long long span = std::max(60LL, to - from);
    long long bucket = std::max(60LL, (long long)std::ceil((double)span / maxPoints / 60.0) * 60);
    std::set<std::string> files;
    for (long long t = from - 86400; t <= to + 86400; t += 6 * 3600) files.insert(minuteFile(var, t));

    // per bucket: sums and extremes
    struct B {
        long long t = 0;
        double n = 0, load = 0, inV = 0, inN = 0, inMin = 1e9, inMax = 0, charge = 1e9, runtime = 1e9, battV = 0, battN = 0;
        double ob = 0, hz = 0, hzN = 0, hzMin = 1e9, hzMax = 0, outV = 0, outN = 0, loadW = 0, boost = 0, trim = 0;
    };
    std::map<long long, B> out;
    // rows on disk, then the last 24 h the daemon still holds in memory (written once an hour);
    // processed one at a time: a year is half a million rows
    long long lastOnDisk = 0;
    // energy: each row is one minute at its average power
    double energyWh = 0, peakW = 0;
    long long energyMin = 0;
    auto add = [&](const std::vector<double>& v) {
        long long t = (long long)v[0];
        if (t < from || t > to) return;
        long long bt = t - (t - from) % bucket;
        B& b = out[bt];
        b.t = bt;
        b.n++;
        b.load += v[1];
        if (v[2] > 0) { b.inV += v[2]; b.inN++; }
        if (v[3] > 0) b.inMin = std::min(b.inMin, v[3]);
        b.inMax = std::max(b.inMax, v[4]);
        if (v[5] >= 0) b.charge = std::min(b.charge, v[5]);
        if (v[6] > 0) b.runtime = std::min(b.runtime, v[6]);
        if (v[7] > 0) { b.battV += v[7]; b.battN++; }
        b.ob += v[8];
        if (v[9] > 0) { b.hz += v[9]; b.hzN++; }
        if (v[10] > 0) b.hzMin = std::min(b.hzMin, v[10]);
        b.hzMax = std::max(b.hzMax, v[11]);
        if (v[12] > 0) { b.outV += v[12]; b.outN++; }
        b.loadW += v[13];
        if (v[13] > 0) { energyWh += v[13] / 60.0; energyMin++; peakW = std::max(peakW, v[13]); }
        b.boost += v[14];
        b.trim += v[15];
    };
    for (auto& f : files) {
        std::ifstream in(f);
        for (std::string l; std::getline(in, l);) {
            if (l.empty()) continue;
            auto v = parseRow(l);
            lastOnDisk = std::max(lastOnDisk, (long long)v[0]);
            add(v);
        }
    }
    for (const Json& p : recent.get("points").elems()) {
        if (p.at(0).i() <= lastOnDisk) continue;
        std::vector<double> v;
        for (const Json& x : p.elems()) v.push_back(x.num(0));
        while ((int)v.size() < kMinuteColumnCount) v.push_back(0);
        add(v);
    }
    auto r1 = [](double x) { return std::round(x * 10) / 10; };
    Json pts = Json::array();
    for (auto& kv : out) {
        const B& b = kv.second;
        Json p = Json::array();
        p.push(b.t);
        p.push(r1(b.load / b.n));
        p.push(b.inN ? r1(b.inV / b.inN) : 0.0);
        p.push(b.inMin > 1e8 ? 0.0 : r1(b.inMin));
        p.push(r1(b.inMax));
        p.push(b.charge > 1e8 ? -1.0 : b.charge);
        p.push(b.runtime > 1e8 ? -1.0 : b.runtime);
        p.push(b.battN ? std::round(b.battV / b.battN * 100) / 100 : 0.0);
        p.push(b.ob);
        p.push(b.hzN ? std::round(b.hz / b.hzN * 100) / 100 : 0.0);
        p.push(b.hzMin > 1e8 ? 0.0 : b.hzMin);
        p.push(b.hzMax);
        p.push(b.outN ? r1(b.outV / b.outN) : 0.0);
        p.push(r1(b.loadW / b.n));
        p.push(b.boost);
        p.push(b.trim);
        pts.push(p);
    }
    Json res = Json::object();
    Json cols = Json::array();
    for (int i = 0; i < kMinuteColumnCount; i++) cols.push(kMinuteColumns[i]);
    res["columns"] = cols;
    res["bucketS"] = bucket;
    res["points"] = pts;
    res["energyWh"] = std::round(energyWh * 10) / 10;
    res["energyMinutes"] = energyMin;
    res["peakW"] = std::round(peakW);
    return res;
}

Json readIncidents(const std::string& var, long long from, long long to) {
    std::vector<Json> all;
    std::ifstream in(var + "/history/incidents.jsonl");
    for (std::string l; std::getline(in, l);) {
        bool ok = false;
        Json j = Json::parse(l, &ok);
        if (!ok || !j.isObject()) continue;
        if (j.get("end").num(0) < from || j.get("start").num(0) > to) continue;
        all.push_back(j);
    }
    size_t first = all.size() > 5000 ? all.size() - 5000 : 0;
    Json out = Json::array();
    for (size_t i = first; i < all.size(); i++) out.push(all[i]);
    return out;
}

int pruneHistory(const std::string& var, int days, time_t now) {
    if (days < 1) days = 1;
    long long cutoff = (long long)now - (long long)days * 86400;
    std::string keepFrom = dayName(cutoff), dir = var + "/history/minutes";
    int removed = 0;
    for (auto& n : listDir(dir)) {
        // YYYY-MM-DD.csv, compared as text
        if (n.size() == 14 && n.compare(10, 4, ".csv") == 0 && n.substr(0, 10) < keepFrom) {
            if (unlink((dir + "/" + n).c_str()) == 0) removed++;
        }
    }
    std::string f = var + "/history/incidents.jsonl", text = readTextFile(f), keep;
    std::stringstream ss(text);
    bool dropped = false;
    for (std::string l; std::getline(ss, l);) {
        bool ok = false;
        Json j = Json::parse(l, &ok);
        if (!ok || j.get("end").num(0) < cutoff) { dropped = true; continue; }
        keep += l + "\n";
    }
    if (dropped) writeFileAtomic(f, keep);
    return removed;
}

long long dirBytes(const std::string& dir) {
    long long total = 0;
    for (auto& n : listDir(dir)) {
        struct stat st;
        std::string p = dir + "/" + n;
        if (lstat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) total += dirBytes(p);
        else total += (long long)st.st_size;
    }
    return total;
}

}  // namespace upsi
