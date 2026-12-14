// Monitoring service.
//
// Reads the UPS through DSM's own NUT server (upsd, read-only, no account needed), keeps the
// history, raises alerts, runs and supervises battery tests. Everything it publishes is plain
// JSON, so the unprivileged web API only ever reads files:
//
//   <run>/state.json          latest reading, estimates, advice, running test (tmpfs)
//   <run>/recent.json         last 24 h, one point per minute (tmpfs)
//   <run>/nut.json            every NUT variable, writable setting and command, with NUT's descriptions
//   <run>/requests/*.req      commands dropped by the web API; <run>/responses/*.res their outcome
//   <var>/settings.json       written by the web API
//   <var>/battery.json        current pack: install date, resistance baseline, cycle count
//   <var>/tests.json          test history (with discharge curves of deep tests)
//   <var>/events.json         event log, kept as long as the history
//   <var>/history/minutes/YYYY-MM-DD.csv   one row per minute (written once an hour)
//   <var>/history/incidents.jsonl          power incidents: outages, sags, surges, frequency…
//                             both kept for history.days (1–365, default 30)
//   <var>/history/daily.csv   one row per day, kept for good
//   <var>/debug.log           detailed debug log of the beta (history.debug)
//
// Coexistence with DSM's UPS service. DSM owns the UPS: its NUT driver holds the USB device,
// its upsd serves the values, its upsmon decides the Safe Mode shutdown. UPS Insight never
// changes any of it: it installs no NUT, runs no driver, never opens the USB device, never
// writes DSM's UPS configuration (/usr/syno/etc/ups, /etc/synoinfo.conf) and never restarts a
// service. It reads upsd like any network client. The only thing it sends is a battery test,
// beeper or battery.date command to the UPS itself. A deep test looks like an outage to DSM's
// upsmon: it is governed by the remaining charge, and always ends at least 10 points above the
// UPS's own low-battery level (battery.charge.low), where DSM's "until low battery" Safe Mode
// would start.
//
// Privileges. Reading needs none. Sending a test command does: NUT's upsd only accepts
// INSTCMD from an account with "instcmds", which DSM does not create, so commands go to the
// driver's own socket, which belongs to root. The systemd unit starts this program as root;
// it forks at once:
//   - the monitor (this file's Daemon) becomes the package's service account with no
//     capability at all, for good;
//   - the parent stays as a minimal helper: it reads one line at a time from the monitor,
//     accepts only the commands of commandAllowed()/setAllowed() (tests, beeper, battery.date;
//     never anything that can cut the power) and forwards them to the driver socket.
#include "app.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstring>
#include <deque>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <grp.h>
#include <linux/capability.h>
#include <poll.h>
#include <map>
#include <set>
#include <sstream>
#include <sys/file.h>
#include <sys/prctl.h>
#ifndef PR_SET_NO_NEW_PRIVS   // old C library headers (evansport toolchain); kernel ABI value since Linux 3.5
#define PR_SET_NO_NEW_PRIVS 38
#endif
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

namespace upsi {

static volatile sig_atomic_t g_stop = 0;
static void onSignal(int) { g_stop = 1; }

namespace {

constexpr double kEta = 0.85;   // inverter efficiency, battery current estimate

bool isRealDir(const std::string& p) {
    struct stat st;
    return lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool ensureDir(const std::string& p, mode_t mode) {
    if (isRealDir(p)) return true;
    struct stat st;
    if (lstat(p.c_str(), &st) == 0) return false;
    return mkdir(p.c_str(), mode) == 0;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string w;
    while (std::getline(ss, w, sep)) if (!w.empty()) out.push_back(w);
    return out;
}

Json arr(std::initializer_list<Json> l) { Json a = Json::array(); for (auto& x : l) a.push(x); return a; }

double r1(double v) { return std::round(v * 10) / 10; }

std::vector<std::string> driverDirs() {
#ifdef UPSI_DEV
    if (!envStr("UPSI_DRIVER_DIRS").empty()) return split(envStr("UPSI_DRIVER_DIRS"), ':');
#endif
    return defaultDriverDirs();
}

// ---------------------------------------------------------------- privileges

bool setCaps(unsigned keep) {
    struct __user_cap_header_struct hdr;
    struct __user_cap_data_struct data[2];
    memset(&hdr, 0, sizeof hdr);
    memset(data, 0, sizeof data);
    hdr.version = _LINUX_CAPABILITY_VERSION_3;
    data[0].permitted = data[0].effective = keep;
    return syscall(SYS_capset, &hdr, data) == 0;
}

void dropBounding(unsigned keep) {
    for (int cap = 0; cap < 64; cap++) {
        if (cap < 32 && (keep & (1u << cap))) continue;
        if (prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) != 0 && errno == EINVAL) break;
    }
}

// The monitor: service account, no capabilities, irreversible.
bool becomeServiceAccount(uid_t uid, gid_t gid) {
    dropBounding(0);
    if (setgroups(0, nullptr) != 0 || setgid(gid) != 0 || setuid(uid) != 0) return false;
    setCaps(0);
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    return setuid(0) != 0 && geteuid() == uid;
}

// The helper: root, but only what reaching the driver socket and stopping the monitor need.
void helperLoop(int fd, pid_t child) {
    const unsigned keep = (1u << CAP_DAC_OVERRIDE) | (1u << CAP_KILL);
    dropBounding(keep);
    setCaps(keep);
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    logLine("helper", "ready, monitor pid " + std::to_string((long)child));
    std::string buf;
    for (;;) {
        if (g_stop) { kill(child, SIGTERM); g_stop = 0; }
        int st = 0;
        if (waitpid(child, &st, WNOHANG) == child) {
            logLine("helper", "monitor exited (" + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st)) + ")");
            _exit(WIFEXITED(st) ? WEXITSTATUS(st) : 1);
        }
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 1000) <= 0) continue;
        char tmp[512];
        ssize_t n = read(fd, tmp, sizeof tmp);
        if (n <= 0) { if (n < 0 && errno == EINTR) continue; kill(child, SIGTERM); waitpid(child, &st, 0); _exit(0); }
        buf.append(tmp, (size_t)n);
        if (buf.size() > 4096) buf.clear();
        size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, nl);
            buf.erase(0, nl + 1);
            auto w = NutClient::words(line);
            std::string reply, result;
            if (w.size() == 3 && w[0] == "INSTCMD" && commandAllowed(w[2])) {
                bool ok = driverCommand(driverDirs(), w[1], "INSTCMD " + w[2], result);
                reply = (ok ? "OK " : "ERR ") + result;
            } else if (w.size() == 4 && w[0] == "SET" && setAllowed(w[2], w[3])) {
                bool ok = driverCommand(driverDirs(), w[1], "SET " + w[2] + " \"" + w[3] + "\"", result);
                reply = (ok ? "OK " : "ERR ") + result;
            } else if (w.size() == 2 && w[0] == "PING") {   // reachability check, changes nothing
                bool ok = driverPing(driverDirs(), w[1], result);
                reply = (ok ? "OK " : "ERR ") + result;
            } else {
                reply = "ERR refused";
            }
            logLine("helper", line.substr(0, 120) + " -> " + reply);
            reply += "\n";
            if (write(fd, reply.data(), reply.size()) < 0) {}
        }
    }
}

}  // namespace

// ---------------------------------------------------------------- upsi cmd
// Diagnostic and manual use, with the rights of whoever runs it (DSM refuses a package that
// gives a file of its own a capability, so this never holds one):
//   INSTCMD <ups> <cmd>       forwards an allowed command (commandAllowed) to the driver's socket
//   SET <ups> <var> <value>   same for setAllowed (battery.date)
//   probe <ups>               checks that the socket can be reached (PING, changes nothing)
//   dsmups                    prints DSM's UPS settings (/usr/syno/etc/ups), read-only,
//                             passwords masked
// and prints one line "OK <result>" or "ERR <result>". It never writes a file.
int runCmdTool(int argc, char** argv) {
    std::vector<std::string> a;
    for (int i = 1; i < argc; i++) a.push_back(argv[i]);
    std::string res;
    bool ok = false;
    if (a.size() == 3 && a[0] == "INSTCMD" && commandAllowed(a[2])) ok = driverCommand(driverDirs(), a[1], "INSTCMD " + a[2], res);
    else if (a.size() == 4 && a[0] == "SET" && setAllowed(a[2], a[3])) ok = driverCommand(driverDirs(), a[1], "SET " + a[2] + " \"" + a[3] + "\"", res);
    else if (a.size() == 2 && a[0] == "probe") ok = driverPing(driverDirs(), a[1], res);
    else if (a.size() == 1 && a[0] == "dsmups") {
        const std::string dir = "/usr/syno/etc/ups";
        auto names = listDir(dir);
        std::sort(names.begin(), names.end());
        for (auto& n : names) {
            struct stat st;
            std::string p = dir + "/" + n;
            if (lstat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > 65536) continue;
            std::ifstream f(p);
            if (!f) { printf("== %s: not readable\n", n.c_str()); continue; }
            printf("== %s\n", n.c_str());
            for (std::string l; std::getline(f, l);) {
                std::string low = l;
                std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                if (low.find("pass") != std::string::npos || low.find("secret") != std::string::npos) {
                    size_t eq = l.find_first_of("= ");
                    l = (eq == std::string::npos ? l : l.substr(0, eq + 1)) + " ***";
                }
                printf("%s\n", l.c_str());
            }
        }
        res = std::to_string(names.size()) + " file(s)";
        ok = true;
    } else {
        printf("ERR refused\n");
        return 2;
    }
    printf("%s %s\n", ok ? "OK" : "ERR", res.c_str());
    return ok ? 0 : 1;
}

namespace {

// ---------------------------------------------------------------- monitor

struct Minute {
    long long t = 0;
    int n = 0, inN = 0, hzN = 0, outN = 0;
    double load = 0, inV = 0, inMin = 1e9, inMax = 0, battV = 0, charge = -1, runtime = -1;
    double hz = 0, hzMin = 1e9, hzMax = 0, outV = 0, loadW = 0;
    int obSeconds = 0, boostS = 0, trimS = 0;
};

// A power incident while it lasts: outage, sag, surge, frequency, overload, lowBattery, linkLost.
struct Incident {
    bool open = false;
    time_t start = 0, last = 0;
    double lo = 1e9, hi = -1e9;
    Json info = Json::object();
};

struct TestRun {
    bool active = false, stopping = false, sawOB = false;
    std::string kind, by, stopReason, resultBefore;
    time_t startedAt = 0, stopSentAt = 0, obAt = 0, remindedAt = 0;
    double floor = 60, chargeStart = -1, v0 = -1, stepV = -1, ir = -1, loadW = 0, usedWh = 0, sohStart = -1;
    double lastT = 0;
    Json curve = Json::array();
};

class Monitor {
public:
    Monitor(const std::string& var, const std::string& run, int helperFd) : var_(var), run_(run), helper_(helperFd) {}

    int run(bool once) {
        startedAt_ = time(nullptr);
        battery_ = readJsonFile(var_ + "/battery.json");
        if (!battery_.isObject()) battery_ = Json::object();
        tests_ = readJsonFile(var_ + "/tests.json");
        if (!tests_.isArray()) tests_ = Json::array();
        events_ = readJsonFile(var_ + "/events.json");
        if (!events_.isArray()) events_ = Json::array();
        reloadSettings(true);
        debugEnvironment();
        ensureDirOk(var_ + "/history/minutes");
        migrateMinutes();
        int pruned = pruneHistory(var_, (int)settings_.get("history").get("days").i(30), startedAt_);
        if (pruned) debugLine("history", "start: " + std::to_string(pruned) + " day file(s) past the retention removed");
        pruneEvents(startedAt_);
        loadHistory();
        writeFileAtomic(run_ + "/daemon.pid", std::to_string((long)getpid()) + "\n");
        logLine("daemon", "started, version " UPSI_PACKAGE_VERSION ", uid " + std::to_string((long)geteuid()) +
                              (helper_ >= 0 ? ", with privileged helper" : canCommand() ? ", no helper (commands sent directly)"
                                                                       : ", started by the package without root: monitoring only, commands to the UPS unavailable"));
        poll(time(nullptr));
        if (once) { flush(true); return 0; }

        time_t lastPoll = time(nullptr), lastMinute = time(nullptr) / 60;
        while (!g_stop) {
            time_t now = time(nullptr);
            if (now % 5 == 0 && now - startedAt_ > 120 && !packageActive()) break;
            processRequests();
            if (reloadSettings(false)) lastPoll = 0;
            if (now - lastPoll >= settings_.get("nut").get("pollSeconds").i(5)) { lastPoll = now; poll(now); }
            if (now / 60 != lastMinute) { lastMinute = now / 60; everyMinute(now); }
            sleep(1);
        }
        if (test_.active && test_.kind == "deep" && test_.sawOB) sendCommand("test.battery.stop");   // never leave a test running
        if (test_.active && test_.kind == "unplug" && test_.sawOB) { test_.stopReason = "stopped"; plugBack(); }
        closeMinute();
        flush(true);
        unlink((run_ + "/daemon.pid").c_str());
        return 0;
    }

private:
    // ---- settings ------------------------------------------------------------
    bool reloadSettings(bool force) {
        struct stat st;
        std::string f = var_ + "/settings.json";
        time_t m = lstat(f.c_str(), &st) == 0 ? st.st_mtime : 0;
        long sz = m ? (long)st.st_size : 0;
        if (!force && m == settingsMtime_ && sz == settingsSize_) return false;
        settingsMtime_ = m;
        settingsSize_ = sz;
        Json before = settings_;
        settings_ = loadSettings(f);
        setDebugFile(settings_.get("history").get("debug").b(true) ? var_ + "/debug.log" : "");
        if (before.dump() != settings_.dump()) debugLine("settings", settings_.dump());
        nut_.close();   // host or UPS may have changed
        upsName_.clear();
        return !force;
    }

    static bool ensureDirOk(const std::string& d) { return mkdir(d.c_str(), 0755) == 0 || errno == EEXIST; }

    // What helps to understand a report: the NAS, DSM, the package and DSM's UPS settings.
    void debugEnvironment() {
        if (!debugOn()) return;
        auto kv = [](const std::string& file, std::initializer_list<const char*> keys) {
            std::string out, text = readTextFile(file);
            std::stringstream ss(text);
            for (std::string l; std::getline(ss, l);)
                for (const char* k : keys)
                    if (l.compare(0, strlen(k) + 1, std::string(k) + "=") == 0) out += l + " ";
            return out;
        };
        struct utsname un;
        std::string kernel = uname(&un) == 0 ? std::string(un.sysname) + " " + un.release + " " + un.machine : "?";
        debugLine("env", "UPS Insight " UPSI_PACKAGE_VERSION ", pid " + std::to_string((long)getpid()) + ", uid " + std::to_string((long)geteuid()) +
                             ", helper " + (helper_ >= 0 ? "yes" : "no") + ", kernel " + kernel);
        debugLine("env", "DSM " + kv("/etc.defaults/VERSION", {"productversion", "buildnumber", "smallfixnumber"}) +
                             kv("/etc.defaults/synoinfo.conf", {"upnpmodelname", "unique", "synobios"}));
        debugLine("env", "DSM UPS settings " + synology().get("raw").dump());
        debugLine("env", "settings " + settings_.dump());
        lastSynoRaw_ = synology().get("raw").dump();
    }
    const Json& profile() const { return settings_.get("profile"); }

    // ---- NUT -----------------------------------------------------------------
    bool readUps(time_t now) {
        const Json& n = settings_.get("nut");
        if (!nut_.connected()) {
            if (!nut_.connect(n.get("host").str(), (int)n.get("port").i(3493))) {
                lastError_ = nut_.error();
                if (lastError_ != lastDebugError_) debugLine("nut", "connect " + n.get("host").str() + ":" + std::to_string(n.get("port").i()) + " failed: " + lastError_);
                lastDebugError_ = lastError_;
                return false;
            }
            serverVersion_ = nut_.serverVersion();
            debugLine("nut", "connected to " + n.get("host").str() + ":" + std::to_string(n.get("port").i()) + ", server \"" + serverVersion_ + "\"");
            lastDebugError_.clear();
            upsName_.clear();
            lastSlow_ = 0;
        }
        if (upsName_.empty()) {
            upsName_ = n.get("ups").str();
            auto all = nut_.listUps();
            upsList_ = Json::array();
            for (auto& u : all) upsList_.push(u);
            if (upsName_.empty() && !all.empty()) upsName_ = all[0];
            debugLine("nut", "UPS list " + upsList_.dump() + ", using \"" + upsName_ + "\"");
            if (upsName_.empty()) { lastError_ = nut_.connected() ? "no UPS on this NUT server" : nut_.error(); nut_.close(); return false; }
        }
        if (canCommand() && time(nullptr) - driverProbeAt_ >= 3600) probeDriver();
        VarMap v;
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        if (!nut_.listVar(upsName_, v)) {
            lastError_ = nut_.error();
            debugLine("nut", "LIST VAR " + upsName_ + " failed: " + lastError_);
            nut_.close(); upsName_.clear(); return false;
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
        if (ms > 1000) debugLine("nut", "LIST VAR took " + std::to_string(ms) + " ms");
        debugVarChanges(v, now);
        vars_ = v;
        if (now - lastSlow_ >= 60) {   // what changes rarely
            lastSlow_ = now;
            std::vector<std::string> c, cl;
            VarMap rw;
            if (nut_.listCmd(upsName_, c)) cmds_ = c;
            if (nut_.listRw(upsName_, rw)) rw_ = rw;
            clientsOk_ = nut_.listClients(upsName_, cl);
            if (cl != clients_) { std::string a; for (auto& x : cl) a += x + " "; debugLine("nut", "clients " + (clientsOk_ ? a : std::string("(LIST CLIENT refused)"))); }
            clients_ = cl;
            std::string raw = synology().get("raw").dump();
            if (raw != lastSynoRaw_) { debugLine("dsm", "DSM UPS settings changed " + raw); lastSynoRaw_ = raw; }
            if (now - lastNutInfo_ >= 3600) { lastNutInfo_ = now; writeNutInfo(); }
        }
        lastError_.clear();
        return true;
    }

    // DSM's upsd ships without NUT's description table: it answers "Description unavailable".
    static std::string cleanDesc(const std::string& d) { return d == "Description unavailable" || d == "Unavailable" ? "" : d; }

    // Every variable with NUT's description, writable ones with their type, enum and range.
    void writeNutInfo() {
        Json out = Json::object();
        out["ups"] = upsName_;
        out["server"] = serverVersion_;
        out["at"] = (long long)time(nullptr);
        Json vars = Json::array();
        for (auto& kv : vars_) {
            Json e = Json::object();
            e["name"] = kv.first;
            e["value"] = kv.second;
            e["desc"] = cleanDesc(nut_.getDesc(upsName_, kv.first));
            if (rw_.count(kv.first)) {
                e["rw"] = true;
                e["type"] = nut_.getType(upsName_, kv.first);
                std::vector<std::string> en;
                std::vector<std::pair<std::string, std::string>> rg;
                if (nut_.listEnum(upsName_, kv.first, en) && !en.empty()) { Json a = Json::array(); for (auto& x : en) a.push(x); e["enum"] = a; }
                if (nut_.listRange(upsName_, kv.first, rg) && !rg.empty()) { Json a = Json::array(); for (auto& x : rg) a.push(arr({x.first, x.second})); e["range"] = a; }
            }
            vars.push(e);
        }
        out["vars"] = vars;
        Json cmds = Json::array();
        for (auto& c : cmds_) {
            Json e = Json::object();
            e["name"] = c;
            e["desc"] = cleanDesc(nut_.getCmdDesc(upsName_, c));
            e["usedByApp"] = commandAllowed(c);
            cmds.push(e);
        }
        out["cmds"] = cmds;
        writeFileAtomic(run_ + "/nut.json", out.dump());
    }

    std::string var(const char* k) const { auto it = vars_.find(k); return it == vars_.end() ? "" : it->second; }
    double num(const char* k, double def = -1) const { return toNum(var(k), def); }
    bool hasCmd(const std::string& c) const { return std::find(cmds_.begin(), cmds_.end(), c) != cmds_.end(); }

    // Debug log: every change of a status-like variable at once; the measurements that move
    // all the time (voltages, load, charge, runtime) in a full snapshot every 15 minutes.
    void debugVarChanges(const VarMap& v, time_t now) {
        if (!debugOn()) return;
        static const std::set<std::string> noisy = {"input.voltage", "output.voltage", "ups.load", "battery.charge", "battery.runtime",
                                                    "battery.voltage", "input.frequency", "output.frequency", "ups.realpower",
                                                    "ups.power", "input.current", "output.current", "ups.temperature", "battery.temperature"};
        if (vars_.empty() || now - lastSnapshot_ >= 900) {
            lastSnapshot_ = now;
            std::string all;
            for (auto& kv : v) all += kv.first + "=" + kv.second + "; ";
            debugLine("snapshot", all);
            return;
        }
        std::string ch;
        for (auto& kv : v) {
            if (noisy.count(kv.first)) continue;
            auto it = vars_.find(kv.first);
            if (it == vars_.end()) ch += "+" + kv.first + "=" + kv.second + "; ";
            else if (it->second != kv.second) ch += kv.first + ": " + it->second + " -> " + kv.second + "; ";
        }
        for (auto& kv : vars_) if (!v.count(kv.first)) ch += "-" + kv.first + "; ";
        if (!ch.empty()) debugLine("vars", ch);
    }

    Json derive() const {
        Json d = Json::object();
        auto flags = split(var("ups.status"), ' ');
        auto has = [&](const char* f) { return std::find(flags.begin(), flags.end(), f) != flags.end(); };
        Json fl = Json::array();
        for (auto& f : flags) fl.push(f);
        d["flags"] = fl;
        d["online"] = has("OL");
        d["onBattery"] = has("OB");
        d["lowBattery"] = has("LB");
        d["replaceBattery"] = has("RB");
        d["charging"] = has("CHRG");
        d["overload"] = has("OVER");
        d["calibrating"] = has("CAL");
        d["mode"] = has("OB") ? "battery" : has("BYPASS") ? "bypass" : has("OFF") ? "off" : has("OL") ? "line" : "unknown";
        d["avr"] = has("TRIM") ? "trim" : has("BOOST") ? "boost" : "idle";
        double pct = num("ups.load"), nomW = num("ups.realpower.nominal");
        if (nomW <= 0 && num("ups.power.nominal") > 0) nomW = num("ups.power.nominal") * 0.6;   // VA rating, typical PF
        double w = num("ups.realpower");
        if (w < 0 && pct >= 0 && nomW > 0) w = pct * nomW / 100.0;
        // Some UPSs report 0 % below a few percent of their rating (Eaton Ellipse ECO: 8-bit
        // PercentLoad): then the power entered in the battery profile stands in for the reading.
        double known = profile().get("loadW").num(0);
        bool fromProfile = w <= 0 && known > 0;
        if (fromProfile) w = known;
        d["loadSource"] = fromProfile ? "profile" : w >= 0 ? "ups" : "";
        auto opt = [](double v) { return v < 0 ? Json() : Json(v); };
        d["loadPct"] = opt(pct);
        d["loadW"] = opt(w < 0 ? -1 : std::round(w));
        d["nominalW"] = opt(nomW);
        d["nominalVA"] = opt(num("ups.power.nominal"));
        d["charge"] = opt(num("battery.charge"));
        d["runtimeS"] = opt(num("battery.runtime"));
        d["battV"] = opt(num("battery.voltage"));
        d["battVnom"] = opt(num("battery.voltage.nominal"));
        d["inV"] = opt(num("input.voltage"));
        d["inHz"] = opt(num("input.frequency"));
        d["outV"] = opt(num("output.voltage"));
        d["outHz"] = opt(num("output.frequency"));
        d["inVnom"] = opt(num("input.voltage.nominal"));
        d["transferLow"] = opt(num("input.transfer.low"));
        d["transferHigh"] = opt(num("input.transfer.high"));
        d["chargeLow"] = opt(num("battery.charge.low"));
        d["runtimeLow"] = opt(num("battery.runtime.low"));
        d["temperature"] = opt(num("ups.temperature", num("battery.temperature")));
        double amps = w > 0 && num("battery.voltage") > 0 ? w / (kEta * num("battery.voltage")) : -1;
        d["currentA"] = has("OB") && amps > 0 ? Json(r1(amps)) : Json();
        for (auto& kv : std::initializer_list<std::pair<const char*, const char*>>{
                 {"testResult", "ups.test.result"}, {"beeper", "ups.beeper.status"}, {"batteryDate", "battery.date"},
                 {"batteryMfrDate", "battery.mfr.date"}, {"batteryType", "battery.type"}, {"sensitivity", "input.sensitivity"},
                 {"transferReason", "input.transfer.reason"}, {"serial", "ups.serial"}, {"firmware", "ups.firmware"},
                 {"driver", "driver.name"}, {"driverVersion", "driver.version"}, {"upsMfrDate", "ups.mfr.date"}})
            d[kv.first] = var(kv.second);
        std::string model = var("ups.model");
        if (model.empty()) model = var("device.model");
        std::string mfr = var("ups.mfr");
        if (mfr.empty()) mfr = var("device.mfr");
        d["model"] = model;
        d["mfr"] = mfr;
        d["outlets"] = outlets();
        // Ellipse ECO, Protection Station: outlet.power is not a reading but the energy-saving
        // threshold (VA) of the main outlet; ECO-controlled outlets go off below it.
        d["ecoThresholdVA"] = rw_.count("outlet.power") ? opt(num("outlet.power")) : Json();
        return d;
    }

    // Outlet groups as the driver reports them: the main outlet ("outlet.*"), then outlet.1, outlet.2...
    // Eaton: Main outlet and PowerShare/load segments. Read-only, nothing here is ever switched.
    Json outlets() const {
        Json out = Json::array();
        bool ecoThreshold = rw_.count("outlet.power") > 0;
        for (int n = 0; n <= 9; n++) {
            std::string p = n ? "outlet." + std::to_string(n) + "." : std::string("outlet.");
            auto get = [&](const char* k) { return var((p + k).c_str()); };
            std::string desc = get("desc"), status = get("status"), sw = get("switchable"), eco = get("ecocontrol");
            if (desc.empty() && status.empty() && get("id").empty()) continue;
            Json o = Json::object();
            o["n"] = n;
            o["desc"] = desc;
            o["status"] = status;
            o["switchable"] = sw == "yes";
            // ECO control: the outlet goes off when the main outlet draws less than the threshold
            bool ecoOn = eco.find("is ECO controlled") != std::string::npos ||
                         (ecoThreshold && n >= 1 && rw_.count(p + "switchable") && sw == "yes");
            o["eco"] = ecoOn;
            if (!(n == 0 && ecoThreshold)) {
                double va = toNum(get("power"), -1), w = toNum(get("realpower"), -1), a = toNum(get("current"), -1);
                if (va >= 0) o["va"] = va;
                if (w >= 0) o["w"] = w;
                if (a >= 0) o["a"] = a;
            }
            out.push(o);
        }
        return out;
    }

    // DSM's own UPS settings (read-only). Key names to be confirmed on the NAS (B4).
    Json synology() const {
        Json s = Json::object(), raw = Json::object();
        std::string path = "/etc/synoinfo.conf";
#ifdef UPSI_DEV
        if (!envStr("UPSI_SYNOINFO").empty()) path = envStr("UPSI_SYNOINFO");
#endif
        std::ifstream f(path);
        for (std::string l; std::getline(f, l);) {
            size_t eq = l.find('=');
            if (eq == std::string::npos || l.compare(0, 3, "ups") != 0) continue;
            std::string v = l.substr(eq + 1);
            if (v.size() >= 2 && v.front() == '"') v = v.substr(1, v.size() - 2);
            raw[l.substr(0, eq)] = v;
        }
        s["raw"] = raw;
        // Safe Mode: after N minutes on battery, or (no value) when the UPS reports low battery.
        Json mins;
        for (const char* k : {"ups_safeshutdown_time", "ups_shutdown_time", "ups_time_shutdown"}) {
            double v = toNum(raw.get(k).str(), -1);
            if (v > 0) { mins = v >= 60 && std::fmod(v, 60) == 0 ? v / 60 : v; break; }
        }
        s["safeModeMinutes"] = mins;
        // "until the UPS reports low battery" (key name to be confirmed on the NAS)
        std::string lb = raw.get("ups_safeshutdown_lowbattery").str();
        s["safeModeLowBattery"] = lb == "yes";
        int remote = 0;
        for (auto& c : clients_) if (c != "127.0.0.1" && c != "::1" && c.compare(0, 4, "127.") != 0) remote++;
        s["clients"] = remote;
        s["clientsKnown"] = clientsOk_;
        std::string net = raw.get("upsnet_enabled").str(raw.get("ups_net_server").str());
        s["networkServer"] = net.empty() ? (remote > 0 ? Json(true) : Json()) : Json(net == "yes");
        return s;
    }

    // ---- poll ------------------------------------------------------------------
    void poll(time_t now) {
        bool ok = readUps(now);
        if (!ok) {
            failures_++;
            if (failures_ == 3 && linkUp_) {
                linkUp_ = false;
                addEvent(now, "warning", "linkLost", arr({lastError_}));
                if (alert("linkLost")) notify("linkLost", {lastError_});
                Json info = Json::object();
                info["error"] = lastError_;
                openIncident("linkLost", lastOkPoll_ ? lastOkPoll_ : now, -1, info);
            }
        } else {
            if (!linkUp_ && failures_ >= 3) { addEvent(now, "info", "linkRestored", arr({})); closeIncident("linkLost", now); }
            failures_ = 0;
            linkUp_ = true;
            lastOkPoll_ = now;
        }
        Json dv = ok ? derive() : Json::object();
        if (ok) { watchEvents(dv, now); watchPower(dv, now); accumulate(dv, now); }
        superviseTest(dv, now);
        publish(dv, ok, now);
    }

    bool alert(const char* k) const { return settings_.get("alerts").get(k).b(true); }

    void watchEvents(const Json& dv, time_t now) {
        const Json& al = settings_.get("alerts");
        bool ob = dv.get("onBattery").b(), testOB = test_.active && (test_.kind == "deep" || test_.kind == "unplug");
        if (ob && !prevOB_) {
            obSince_ = now;
            obStartCharge_ = dv.get("charge").num(-1);
            obMinCharge_ = obStartCharge_;
            obByTest_ = testOB || dv.get("testResult").str() == "In progress";
            if (!obByTest_) {
                std::string reason = dv.get("transferReason").str();
                bool guessed = false;
                if (reason.empty()) {   // DSM's driver maps no transfer reason for most UPSs: read it from the input voltage
                    double vin = dv.get("inV").num(-1), lo = dv.get("transferLow").num(-1), hi = dv.get("transferHigh").num(-1);
                    double before = prevInV_;
                    if (vin >= 0 && vin < 50) reason = "blackout";
                    else if (lo > 0 && ((vin > 0 && vin <= lo + 3) || (before > 0 && before <= lo + 3))) reason = "lowVoltage";
                    else if (hi > 0 && ((vin > 0 && vin >= hi - 3) || (before > 0 && before >= hi - 3))) reason = "highVoltage";
                    guessed = !reason.empty();
                }
                // Battery internal resistance from the voltage step at the transfer, as a deep test measures it:
                // float voltage on utility just before, voltage under the load at the first sample on battery.
                double v = dv.get("battV").num(-1), w = dv.get("loadW").num(-1), irOut = -1;
                if (prevBattV_ > 0 && v > 0 && w > 0 && prevBattV_ > v && dv.get("loadSource").str() != "profile") {
                    double amps = w / (kEta * v);
                    if (amps > 0.5) irOut = std::round((prevBattV_ - v) / amps * 1000);
                    if (irOut < 5 || irOut > 2000) irOut = -1;
                }
                if (irOut > 0) {
                    Json list = battery_.get("irOutages").isArray() ? battery_.get("irOutages") : Json::array(), keep = Json::array();
                    Json e = Json::object(); e["t"] = (long long)now; e["ir"] = irOut;
                    list.push(e);
                    size_t n = list.elems().size(), i = 0;
                    for (const Json& x : list.elems()) if (i++ + 40 >= n) keep.push(x);
                    battery_["irOutages"] = keep;
                    batteryDirty_ = true;
                    debugLine("health", "outage IR " + fmtNum(Json(irOut)) + " mOhm: " + fmtNum(Json(prevBattV_)) + " V -> " + fmtNum(dv.get("battV")) + " V at " + fmtNum(dv.get("loadW")) + " W");
                }
                addEvent(now, "warning", "onBattery", arr({dv.get("inV"), reason}));
                if (alert("onBattery")) notify("onBattery", {fmtNum(dv.get("inV")), fmtNum(dv.get("charge")), fmtNum(Json(std::round(dv.get("runtimeS").num(0) / 60)))});
                transfers_.push_back(now);
                Json info = Json::object();
                info["unit"] = "%";   // min/max: battery charge during the outage
                info["reason"] = reason;
                if (guessed) info["reasonGuessed"] = true;
                if (irOut > 0) info["ir"] = irOut;
                info["inV"] = dv.get("inV");
                info["inVBefore"] = prevInV_ > 0 ? Json(prevInV_) : Json();
                info["loadW"] = dv.get("loadW");
                info["chargeStart"] = dv.get("charge");
                openIncident("outage", now, dv.get("charge").num(-1), info);
            }
        }
        if (ob) obMinCharge_ = std::min(obMinCharge_, dv.get("charge").num(obMinCharge_));
        if (ob && !obByTest_) {
            trackIncident("outage", now, dv.get("charge").num(-1));
            Incident& o = incidents_["outage"];
            if (dv.get("runtimeS").isNumber() && (!o.info.get("runtimeMinS").isNumber() || dv.get("runtimeS").num() < o.info.get("runtimeMinS").num()))
                o.info["runtimeMinS"] = dv.get("runtimeS");
            if (dv.get("inV").num(-1) > 0) o.info["inVDuring"] = dv.get("inV");
        }
        if (!ob && prevOB_ && prevKnown_) {
            long secs = (long)(now - obSince_);
            if (!obByTest_) {
                addEvent(now, "info", "powerRestored", arr({(long long)secs}));
                if (alert("onBattery")) notify("powerRestored", {std::to_string(secs)});
                Json extra = Json::object();
                extra["chargeEnd"] = dv.get("charge");
                extra["inVAfter"] = dv.get("inV");
                closeIncident("outage", now, extra);
            }
            if (obStartCharge_ >= 0 && obStartCharge_ - obMinCharge_ >= 20) {   // a cycle worth counting
                battery_["cycles"] = battery_.get("cycles").i(0) + 1;
                batteryDirty_ = true;
            }
        }
        // low battery / runtime
        bool low = dv.get("lowBattery").b() || (ob && dv.get("runtimeS").isNumber() && dv.get("runtimeS").num() < al.get("lowRuntimeMin").i(10) * 60);
        if (low && !prevLow_) {
            addEvent(now, "error", "lowBattery", arr({dv.get("charge"), Json(std::round(dv.get("runtimeS").num(0) / 60))}));
            if (alert("lowBattery") && !(test_.active)) notify("lowBattery", {fmtNum(dv.get("charge")), fmtNum(Json(std::round(dv.get("runtimeS").num(0) / 60)))});
            if (!test_.active) { Json info = Json::object(); info["unit"] = "%"; info["runtimeS"] = dv.get("runtimeS"); openIncident("lowBattery", now, dv.get("charge").num(-1), info); }
        }
        if (low) trackIncident("lowBattery", now, dv.get("charge").num(-1));
        else closeIncident("lowBattery", now);
        bool rb = dv.get("replaceBattery").b();
        if (rb && !prevRB_) {
            addEvent(now, "error", "replaceBattery", arr({}));
            if (alert("replace")) notify("replaceBattery", {});
        }
        // input voltage outside the range chosen in the alerts (only while on utility)
        double inV = dv.get("inV").num(-1);
        bool out = inV > 0 && (inV < al.get("inputLow").i(207) || inV > al.get("inputHigh").i(253));
        if (out && !prevOut_ && al.get("inputRange").b()) {
            addEvent(now, "warning", "inputOut", arr({inV, al.get("inputLow"), al.get("inputHigh")}));
            notify("inputOut", {fmtNum(Json(inV)), std::to_string(al.get("inputLow").i()), std::to_string(al.get("inputHigh").i())});
        }
        // overload
        if (dv.get("overload").b() && !prevOver_) {
            addEvent(now, "warning", "overload", arr({dv.get("loadPct")}));
            Json info = Json::object();
            info["unit"] = "% load";
            openIncident("overload", now, dv.get("loadPct").num(-1), info);
        }
        if (dv.get("overload").b()) trackIncident("overload", now, dv.get("loadPct").num(-1));
        else closeIncident("overload", now);
        // alarms the UPS raises itself (ups.alarm, NUT ≥ 2.8)
        std::string alarm = var("ups.alarm");
        if (alarm != prevAlarm_ && !alarm.empty()) addEvent(now, "warning", "alarm", arr({alarm}));
        prevAlarm_ = alarm;
        // an outlet group switched on or off (Eaton PowerShare, ECO-controlled outlets, load segments)
        std::map<int, std::string> outletNow;
        for (const Json& o : dv.get("outlets").elems()) {
            const std::string& st = o.get("status").str();
            if (st.empty()) continue;
            int n = (int)o.get("n").i();
            outletNow[n] = st;
            auto it = prevOutlets_.find(n);
            if (it != prevOutlets_.end() && it->second != st) {
                std::string name = o.get("desc").str().empty() ? (n ? "outlet " + std::to_string(n) : "main outlet") : o.get("desc").str();
                addEvent(now, st == "off" ? "warning" : "info", st == "off" ? "outletOff" : "outletOn", arr({name, o.get("eco")}));
            }
        }
        prevOutlets_ = outletNow;
        if (dv.get("inV").num(-1) > 0 && !ob) prevInV_ = dv.get("inV").num();
        if (dv.get("battV").num(-1) > 0 && !ob) prevBattV_ = dv.get("battV").num();
        // a test started from the UPS front panel or by DSM
        std::string tr = dv.get("testResult").str();
        if (!prevTestResult_.empty() && tr != prevTestResult_ && !test_.active && tr.compare(0, 4, "Done") == 0)
            addEvent(now, tr == "Done and passed" ? "info" : "warning", "testResult", arr({tr}));
        prevTestResult_ = tr;
        prevOB_ = ob; prevLow_ = low; prevRB_ = rb; prevOut_ = out; prevOver_ = dv.get("overload").b(); prevKnown_ = true;
    }

    // ---- power quality ---------------------------------------------------------------------
    // Voltage sags and surges (around input.voltage.nominal, or the UPS's AVR boosting or
    // trimming) and frequency out of tolerance, while on utility. Seen at the polling interval:
    // what lasts less than a poll can only show up through the UPS's own flags.
    void watchPower(const Json& dv, time_t now) {
        const Json& pw = settings_.get("power");
        bool ob = dv.get("onBattery").b();
        double inV = dv.get("inV").num(-1), hz = dv.get("inHz").num(-1);
        double nomV = num("input.voltage.nominal");
        if (nomV <= 0 && inV > 0) nomV = inV > 160 ? 230 : inV > 105 ? 120 : 100;
        double nomHz = num("input.frequency.nominal");
        if (nomHz <= 0 && hz > 0) nomHz = hz < 55 ? 50 : 60;
        if (ob || inV <= 0) {   // the outage takes over
            closeIncident("sag", now);
            closeIncident("swell", now);
            closeIncident("frequency", now);
            return;
        }
        std::string avr = dv.get("avr").str();
        double lowV = nomV * (1 - pw.get("sagPct").num(10) / 100), highV = nomV * (1 + pw.get("swellPct").num(10) / 100);
        auto level = [&](const char* type, bool enter, bool stay, double value, const char* unit, double nominal, double limit) {
            Incident& in = incidents_[type];
            if (!in.open && enter) {
                Json info = Json::object();
                info["unit"] = unit;
                info["nominal"] = nominal;
                info["limit"] = std::round(limit * 10) / 10;
                openIncident(type, now, value, info);
                if (std::string(type) == "frequency" && alert("frequency"))
                    notify("frequencyOut", {fmtNum(Json(value)), fmtNum(Json(nominal)), fmtNum(pw.get("freqTol"))});
            } else if (in.open && (enter || stay)) {
                trackIncident(type, now, value);
            } else if (in.open) {
                closeIncident(type, now);
            }
            if (in.open && ((std::string(type) == "sag" && avr == "boost") || (std::string(type) == "swell" && avr == "trim")))
                in.info["avrS"] = in.info.get("avrS").i(0) + settings_.get("nut").get("pollSeconds").i(5);
        };
        level("sag", inV < lowV || avr == "boost", inV < lowV + 2, inV, "V", nomV, lowV);
        level("swell", inV > highV || avr == "trim", inV > highV - 2, inV, "V", nomV, highV);
        if (hz > 0) {
            double tol = pw.get("freqTol").num(1.0), dev = std::fabs(hz - nomHz);
            level("frequency", dev > tol, dev > tol - 0.1, hz, "Hz", nomHz, tol);
        }
    }

    void openIncident(const std::string& type, time_t now, double value, const Json& info) {
        Incident& in = incidents_[type];
        if (in.open) return;
        in = Incident();
        in.open = true;
        in.start = in.last = now;
        in.info = info.isObject() ? info : Json::object();
        if (value >= 0) in.lo = in.hi = value;
        debugLine("incident", "open " + type + " value " + fmtNum(Json(value)) + " " + in.info.dump());
    }

    void trackIncident(const std::string& type, time_t now, double value) {
        auto it = incidents_.find(type);
        if (it == incidents_.end() || !it->second.open) return;
        it->second.last = now;
        if (value >= 0) { it->second.lo = std::min(it->second.lo, value); it->second.hi = std::max(it->second.hi, value); }
    }

    void closeIncident(const std::string& type, time_t now, const Json& extra = Json()) {
        auto it = incidents_.find(type);
        if (it == incidents_.end() || !it->second.open) return;
        Incident& in = it->second;
        Json r = incidentJson(type, in, now);
        for (auto& kv : extra.items()) r[kv.first] = kv.second;
        appendFile(var_ + "/history/incidents.jsonl", r.dump() + "\n");
        recentIncidents_.push_back(r);
        while (recentIncidents_.size() > 300) recentIncidents_.pop_front();
        debugLine("incident", "close " + r.dump());
        const std::string& u = r.get("unit").str();
        if (type == "sag") addEvent(now, "warning", "sag", arr({r.get("min"), r.get("durationS"), u}));
        else if (type == "swell") addEvent(now, "warning", "swell", arr({r.get("max"), r.get("durationS"), u}));
        else if (type == "frequency") addEvent(now, "warning", "frequency", arr({r.get("min"), r.get("max"), r.get("durationS")}));
        in.open = false;
    }

    Json incidentJson(const std::string& type, const Incident& in, time_t now) const {
        Json r = Json::object();
        r["type"] = type;
        r["start"] = (long long)in.start;
        r["end"] = (long long)now;
        r["durationS"] = (long long)(now - in.start);
        r["min"] = in.lo < 1e8 ? Json(std::round(in.lo * 100) / 100) : Json();
        r["max"] = in.hi > -1e8 ? Json(std::round(in.hi * 100) / 100) : Json();
        r["resolutionS"] = settings_.get("nut").get("pollSeconds");
        for (auto& kv : in.info.items()) r[kv.first] = kv.second;
        return r;
    }

    // Health thresholds, checked once a day and when a test ends.
    void watchHealth(const Json& h, time_t now) {
        const Json& al = settings_.get("alerts");
        auto once = [&](const char* key, bool cond, const char* level, Json args, std::vector<std::string> nargs) {
            bool was = battery_.get("raised").get(key).b();
            if (cond && !was) {
                addEvent(now, level, key, args);
                if (alert(key == std::string("sohLow") ? "soh" : key == std::string("irHigh") ? "ir" : "age")) notify(key, nargs);
            }
            if (cond != was) { battery_["raised"][key] = cond; batteryDirty_ = true; }
        };
        if (h.get("soh").isNumber()) once("sohLow", h.get("soh").num() < al.get("sohBelow").i(70), "warning", arr({h.get("soh")}), {fmtNum(h.get("soh"))});
        if (h.get("irDeltaPct").isNumber()) once("irHigh", h.get("irDeltaPct").num() > al.get("irAbove").i(50), "warning", arr({h.get("irDeltaPct")}), {fmtNum(h.get("irDeltaPct"))});
        if (h.get("ageMonths").isNumber()) once("batteryOld", h.get("ageMonths").num() >= al.get("ageYears").i(4) * 12, "warning", arr({h.get("ageMonths")}), {std::to_string(h.get("ageMonths").i() / 12)});
    }

    static std::string fmtNum(const Json& v) {
        if (!v.isNumber()) return "?";
        double x = v.num();
        char b[32];
        snprintf(b, sizeof b, x == std::floor(x) ? "%.0f" : "%.1f", x);
        return b;
    }

    // ---- history -------------------------------------------------------------------
    void accumulate(const Json& dv, time_t now) {
        long long m = now / 60 * 60;
        if (cur_.t != m) { closeMinute(); cur_ = Minute(); cur_.t = m; }
        int ps = (int)settings_.get("nut").get("pollSeconds").i(5);
        cur_.n++;
        cur_.load += dv.get("loadPct").num(0);
        double inV = dv.get("inV").num(0);
        if (inV > 0) { cur_.inV += inV; cur_.inN++; }
        if (dv.get("inV").isNumber()) { cur_.inMin = std::min(cur_.inMin, inV); cur_.inMax = std::max(cur_.inMax, inV); }
        cur_.battV += dv.get("battV").num(0);
        cur_.charge = dv.get("charge").num(-1);
        cur_.runtime = dv.get("runtimeS").num(-1);
        if (dv.get("onBattery").b()) cur_.obSeconds += ps;
        double hz = dv.get("inHz").num(0);
        if (hz > 0) { cur_.hz += hz; cur_.hzN++; cur_.hzMin = std::min(cur_.hzMin, hz); cur_.hzMax = std::max(cur_.hzMax, hz); }
        if (dv.get("outV").num(0) > 0) { cur_.outV += dv.get("outV").num(); cur_.outN++; }
        cur_.loadW += dv.get("loadW").num(0);
        if (dv.get("avr").str() == "boost") cur_.boostS += ps;
        if (dv.get("avr").str() == "trim") cur_.trimS += ps;
        // best full-charge runtime of the day, normalised to 100 W, for the 12-month chart
        double load = dv.get("loadW").num(-1), rt = dv.get("runtimeS").num(-1), ch = dv.get("charge").num(-1);
        if (dv.get("online").b() && !dv.get("onBattery").b() && ch >= 95 && rt > 0 && load >= 10) {
            double r100 = runtimeAt100W(profile(), rt / 60.0 / (ch / 100.0), load);
            dayRt100_ = std::max(dayRt100_, r100);
        }
        if (load > 0) { dayLoad_ += load; dayLoadN_++; }
        if (dv.get("inV").isNumber()) { dayMin_ = std::min(dayMin_, inV); dayMax_ = std::max(dayMax_, inV); }
        if (dv.get("onBattery").b()) dayOb_ += (int)settings_.get("nut").get("pollSeconds").i(5);
    }

    void closeMinute() {
        if (cur_.n == 0) return;
        if (cur_.t <= lastSavedMinute_) { cur_ = Minute(); return; }   // already saved before a restart: never twice
        double n = cur_.n;
        char row[300];
        // see kMinuteColumns
        snprintf(row, sizeof row, "%lld,%.1f,%.1f,%.1f,%.1f,%.0f,%.0f,%.2f,%d,%.2f,%.2f,%.2f,%.1f,%.0f,%d,%d\n", cur_.t, cur_.load / n,
                 cur_.inN ? cur_.inV / cur_.inN : 0.0, cur_.inMin > 1e8 ? 0.0 : cur_.inMin, cur_.inMax, cur_.charge, cur_.runtime, cur_.battV / n,
                 cur_.obSeconds, cur_.hzN ? cur_.hz / cur_.hzN : 0.0, cur_.hzMin > 1e8 ? 0.0 : cur_.hzMin, cur_.hzMax,
                 cur_.outN ? cur_.outV / cur_.outN : 0.0, cur_.loadW / n, cur_.boostS, cur_.trimS);
        pendingMinutes_[minuteFile(var_, cur_.t)] += row;
        recent_.push_back(row);
        while (recent_.size() > 1440) recent_.pop_front();
        cur_ = Minute();
        writeRecent();
    }

    void writeRecent() {
        Json pts = Json::array();
        for (auto& r : recent_) {
            Json p = Json::array();
            for (auto& x : split(r.substr(0, r.size() - 1), ',')) p.push(toNum(x, 0));
            pts.push(p);
        }
        Json out = Json::object();
        Json cols = Json::array();
        for (int i = 0; i < kMinuteColumnCount; i++) cols.push(kMinuteColumns[i]);
        out["columns"] = cols;
        out["points"] = pts;
        writeFileAtomic(run_ + "/recent.json", out.dump());
    }

    void loadHistory() {
        time_t now = time(nullptr);
        for (const std::string& file : {minuteFile(var_, now - 86400), minuteFile(var_, now)}) {
            std::ifstream f(file);
            for (std::string l; std::getline(f, l);) {
                if (atoll(l.c_str()) < (long long)now - 86400) continue;
                recent_.push_back(l + "\n");
                if (recent_.size() > 1440) recent_.pop_front();
                lastSavedMinute_ = std::max(lastSavedMinute_, atoll(l.c_str()));
            }
        }
        std::ifstream d(var_ + "/history/daily.csv");
        for (std::string l; std::getline(d, l);) {
            auto c = split(l, ',');
            if (c.size() >= 2 && toNum(c[1]) > 0) daily_.emplace_back(toNum(c[0]), toNum(c[1]));
        }
        for (const Json& e : events_.elems())
            if (e.get("code").str() == "onBattery" && e.get("t").num() > now - 86400) transfers_.push_back((time_t)e.get("t").i());
        Json inc = readIncidents(var_, (long long)now - 90 * 86400, (long long)now);
        for (size_t i = inc.size() > 300 ? inc.size() - 300 : 0; i < inc.size(); i++) recentIncidents_.push_back(inc.at(i));
        if (!recent_.empty()) writeRecent();
    }

    // 0.1.0 development builds kept one minutes.csv: split it into day files once.
    void migrateMinutes() {
        std::string old = var_ + "/history/minutes.csv";
        std::string text = readTextFile(old);
        if (text.empty()) { unlink(old.c_str()); return; }
        std::map<std::string, std::string> byFile;
        std::stringstream ss(text);
        for (std::string l; std::getline(ss, l);) if (!l.empty()) byFile[minuteFile(var_, atoll(l.c_str()))] += l + "\n";
        for (auto& kv : byFile) appendFile(kv.first, kv.second);
        unlink(old.c_str());
        debugLine("history", "minutes.csv split into " + std::to_string(byFile.size()) + " day file(s)");
    }

    void pruneEvents(time_t now) {
        long long cutoff = (long long)now - settings_.get("history").get("days").i(30) * 86400LL;
        size_t from = 0;
        while (from < events_.size() && events_.at(from).get("t").num() < cutoff) from++;
        if (events_.size() - from > 20000) from = events_.size() - 20000;
        if (!from) return;
        Json keep = Json::array();
        for (size_t i = from; i < events_.size(); i++) keep.push(events_.at(i));
        events_ = keep;
        eventsDirty_ = true;
        debugLine("history", std::to_string(from) + " event(s) past the retention removed");
    }

    void closeDay(time_t now) {
        struct tm tm;
        time_t y = now - 3600;
        localtime_r(&y, &tm);
        tm.tm_hour = 12; tm.tm_min = tm.tm_sec = 0;
        long long day = (long long)mktime(&tm);
        char row[200];
        snprintf(row, sizeof row, "%lld,%.1f,%s,%.0f,%d,%.0f,%.0f\n", day, dayRt100_ > 0 ? dayRt100_ : 0.0,
                 lastHealth_.get("soh").isNumber() ? std::to_string(lastHealth_.get("soh").i()).c_str() : "",
                 dayLoadN_ ? dayLoad_ / dayLoadN_ : 0.0, dayOb_, dayMin_ > 1e8 ? 0.0 : dayMin_, dayMax_);
        appendFile(var_ + "/history/daily.csv", row);
        if (dayRt100_ > 0) daily_.emplace_back((double)day, dayRt100_);
        if (lastHealth_.get("soh").isNumber()) { battery_["lastSoh"] = lastHealth_.get("soh"); batteryDirty_ = true; }
        dayRt100_ = -1; dayLoad_ = 0; dayLoadN_ = 0; dayOb_ = 0; dayMin_ = 1e9; dayMax_ = 0;
        int pruned = pruneHistory(var_, (int)settings_.get("history").get("days").i(30), now);
        if (pruned) debugLine("history", std::to_string(pruned) + " day file(s) past the retention removed");
        pruneEvents(now);
        watchHealth(lastHealth_, now);
    }

    void appendFile(const std::string& f, const std::string& text) {
        int fd = open(f.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_CLOEXEC, 0644);
        if (fd < 0) { debugLine("history", "cannot append to " + f + ": " + strerror(errno)); return; }
        if (write(fd, text.data(), text.size()) < 0) {}
        close(fd);
    }

    // Writes to the system partition are grouped: minute rows once an hour.
    void flush(bool force) {
        time_t now = time(nullptr);
        if (!pendingMinutes_.empty() && (force || now - lastFlush_ >= 3600)) {
            for (auto& kv : pendingMinutes_) appendFile(kv.first, kv.second);
            pendingMinutes_.clear();
            lastFlush_ = now;
        }
        if (eventsDirty_) {
            if (events_.size() > 20000) {
                Json keep = Json::array();
                for (size_t i = events_.size() - 20000; i < events_.size(); i++) keep.push(events_.at(i));
                events_ = keep;
            }
            if (!writeFileAtomic(var_ + "/events.json", events_.dump())) debugLine("history", "cannot write events.json");
            eventsDirty_ = false;
        }
        if (batteryDirty_) { writeFileAtomic(var_ + "/battery.json", battery_.dump(1)); batteryDirty_ = false; }
        if (testsDirty_) { writeFileAtomic(var_ + "/tests.json", tests_.dump()); testsDirty_ = false; }
    }

    void addEvent(time_t now, const char* level, const std::string& code, const Json& args) {
        Json e = Json::object();
        e["t"] = (long long)now;
        e["level"] = level;
        e["code"] = code;
        e["args"] = args;
        events_.push(e);
        eventsDirty_ = true;
        logLine("event", code + " " + args.dump());
    }

    // DSM notification (desktop, and e-mail/push/SMS as set in DSM's Notification settings).
    // The text lives in ui/texts/<lang>/strings, key notify:<key>.
    void notify(const std::string& key, const std::vector<std::string>& args) {
        std::vector<std::string> argv;
        std::string custom = envStr("UPSI_NOTIFY_CMD");
        if (!custom.empty()) {
            argv = {custom, key};
        } else {
            if (access("/usr/syno/bin/synodsmnotify", X_OK) != 0) return;
            argv = {"/usr/syno/bin/synodsmnotify", "-c", "SYNO.SDS.App.UPSInsight.Instance", "@administrators",
                    "upsinsight:notify:title", "upsinsight:notify:" + key};
        }
        for (auto& a : args) argv.push_back(a);
        pid_t pid = fork();
        if (pid == 0) {
            std::vector<char*> c;
            for (auto& a : argv) c.push_back(const_cast<char*>(a.c_str()));
            c.push_back(nullptr);
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
            execv(c[0], c.data());
            _exit(127);
        }
        if (pid > 0) {
            int st = 0;
            waitpid(pid, &st, 0);
            logLine("daemon", "notification " + key + " -> exit " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : -1));
        }
    }

    // ---- commands to the UPS ---------------------------------------------------------
    bool sendLine(const std::string& line, std::string& result, int timeoutMs = 12000) {
        if (upsName_.empty()) { result = "no UPS"; return false; }
        if (helper_ < 0) {   // not started as root (development, or a manual start)
            auto w = NutClient::words(line);
            if (w.size() == 2 && w[0] == "INSTCMD" && commandAllowed(w[1])) return driverCommand(driverDirs(), upsName_, line, result);
            if (w.size() == 3 && w[0] == "SET" && setAllowed(w[1], w[2])) return driverCommand(driverDirs(), upsName_, "SET " + w[1] + " \"" + w[2] + "\"", result);
            result = "refused";
            return false;
        }
        auto w = NutClient::words(line);
        std::string req = w[0] + " " + upsName_;
        for (size_t i = 1; i < w.size(); i++) req += " " + w[i];
        req += "\n";
        if (write(helper_, req.data(), req.size()) < 0) { result = "helper gone"; return false; }
        std::string buf;
        struct pollfd p = {helper_, POLLIN, 0};
        while (buf.find('\n') == std::string::npos) {
            if (::poll(&p, 1, timeoutMs) <= 0) { result = "helper timeout"; return false; }
            char tmp[4096];
            ssize_t n = read(helper_, tmp, sizeof tmp);
            if (n <= 0) { result = "helper gone"; return false; }
            buf.append(tmp, (size_t)n);
        }
        buf = buf.substr(0, buf.find('\n'));
        result = buf.size() > 3 ? buf.substr(buf.find(' ') + 1) : buf;
        return buf.compare(0, 2, "OK") == 0;
    }

    // Checks that commands can really reach the NUT driver's socket (PING only, changes
    // nothing): once when the UPS is found, then hourly. The result is published in the state.
    void probeDriver() {
        driverProbeAt_ = time(nullptr);
        std::string res;
        bool ok = helper_ >= 0 ? sendLine("PING", res) : driverPing(driverDirs(), upsName_, res);
        driverProbe_ = Json::object();
        driverProbe_["ok"] = ok;
        driverProbe_["result"] = res;
        driverProbe_["at"] = (double)driverProbeAt_;
        debugLine("command", std::string("driver socket check ") + (ok ? "OK " : "FAILED ") + res + " (" +
                                 (helper_ >= 0 ? "through the helper" : "direct") + ")");
        if (ok != lastProbeOk_) logLine("daemon", std::string("driver socket ") + (ok ? "reachable: " : "NOT reachable: ") + res);
        lastProbeOk_ = ok;
    }

    bool sendCommand(const std::string& cmd) {
        std::string res;
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        bool ok = sendLine("INSTCMD " + cmd, res);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        debugLine("command", "INSTCMD " + cmd + " -> " + (ok ? "OK " : "FAILED ") + res + " (" +
                                 std::to_string((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000) + " ms, " +
                                 (helper_ >= 0 ? "through the helper" : "direct") + ")");
        logLine("daemon", "command " + cmd + " -> " + (ok ? "ok " : "failed ") + res);
        lastCommandResult_ = res;
        return ok;
    }

    // ---- battery tests ------------------------------------------------------------------
    double minVoltage() const {
        double v = settings_.get("tests").get("minVoltage").num(0);
        if (v > 0) return v;
        return profile().get("blocks").num(2) * profile().get("blockVolts").num(12) / 12.0 * 11.5;
    }

    // Lowest charge a deep test may reach. It is governed by the remaining charge, never by time:
    // the floor chosen, and always 10 points above the UPS's own low-battery level
    // (battery.charge.low), where the UPS raises LB and DSM's "until low battery" Safe Mode starts.
    double floorMin() const {
        double low = num("battery.charge.low");
        return low > 0 ? std::min(95.0, low + 10) : 0;
    }
    double effectiveFloor(double requested) const { return std::max(requested, floorMin()); }

    // Why a test cannot start now (empty: it can).
    // Commands go to the NUT driver's socket, which belongs to root: they need the helper that
    // only exists when DSM's systemd unit started the service as root.
    bool canCommand() const {
#ifdef UPSI_DEV
        return true;
#else
        return helper_ >= 0 || geteuid() == 0;
#endif
    }
    // How commands reach the UPS: the root helper, root itself, or not at all.
    std::string route() const { return helper_ >= 0 ? "helper" : geteuid() == 0 ? "root" : ""; }

    std::string testBlocker(const std::string& kind, const Json& dv) const {
        if (!linkUp_ || vars_.empty()) return "no_ups";

        if (test_.active) return "test_running";
        if (kind == "quick" && !hasCmd("test.battery.start.quick")) return "not_supported";
        if (kind == "deep" && !hasCmd("test.battery.start.deep")) return "not_supported";
        if (kind == "deep" && !hasCmd("test.battery.stop")) return "no_stop_command";
        if (kind != "quick" && kind != "deep" && kind != "unplug") return "bad_kind";
        if (kind != "unplug" && !canCommand()) return "no_helper";   // the guided test sends nothing to the UPS
        if (!dv.get("online").b() || dv.get("onBattery").b()) return "not_on_utility";
        if (dv.get("lowBattery").b()) return "low_battery";
        if (kind == "deep" || kind == "unplug") {
            double floor = effectiveFloor(settings_.get("tests").get("floor").num(60));
            if (!dv.get("charge").isNumber()) return "no_charge";   // the guard needs battery.charge
            if (dv.get("charge").num(0) < std::max(90.0, floor + 20)) return "not_charged";
            if (dv.get("runtimeS").num(0) < settings_.get("tests").get("minRuntimeMin").num(15) * 60 * 1.5) return "runtime_short";
            double inV = dv.get("inV").num(-1), lo = dv.get("transferLow").num(-1);
            if (inV > 0 && lo > 0 && inV < lo + 5) return "utility_unstable";
        }
        return "";
    }

    std::string startTest(const std::string& kind, const std::string& by, double floor) {
        Json dv = derive();
        std::string why = testBlocker(kind, dv);
        if (!why.empty()) return why;
        test_ = TestRun();
        test_.kind = kind;
        test_.by = by;
        test_.floor = effectiveFloor(floor > 0 ? floor : settings_.get("tests").get("floor").num(60));
        if (kind != "quick" && dv.get("charge").num(0) < test_.floor + 10) { test_ = TestRun(); return "not_charged"; }
        test_.startedAt = time(nullptr);
        test_.chargeStart = dv.get("charge").num(-1);
        test_.v0 = dv.get("battV").num(-1);
        test_.loadW = dv.get("loadW").num(0);
        test_.resultBefore = dv.get("testResult").str();
        test_.sohStart = lastHealth_.get("soh").num(-1);
        // Guided test: the administrator unplugs the UPS from the wall and plugs it back when told;
        // UPS Insight follows the discharge as for a deep test and sends nothing to the UPS.
        if (kind != "unplug" && !sendCommand(kind == "quick" ? "test.battery.start.quick" : "test.battery.start.deep")) { test_ = TestRun(); return "command_failed: " + lastCommandResult_; }
        test_.active = true;
        addEvent(test_.startedAt, "info", "testStarted", arr({kind, by}));
        debugLine("test", "start " + kind + " by " + by + ", floor " + fmtNum(Json(test_.floor)) + " (asked " + fmtNum(Json(floor)) +
                              ", UPS low battery " + var("battery.charge.low") + " %), charge " + fmtNum(dv.get("charge")) + ", battery " +
                              fmtNum(dv.get("battV")) + " V, load " + fmtNum(dv.get("loadW")) + " W, runtime " + fmtNum(dv.get("runtimeS")) +
                              " s, ups.test.result \"" + test_.resultBefore + "\"");
        return "";
    }

    void stopTest(const std::string& reason) {
        if (!test_.active || test_.stopping) return;
        if (test_.kind == "unplug" && !test_.sawOB) { finishTest(derive(), time(nullptr), "aborted", reason); return; }   // still plugged in
        test_.stopReason = reason;
        test_.stopping = true;
        debugLine("test", "stop requested: " + reason);
        test_.stopSentAt = time(nullptr);
        if (test_.kind == "unplug") { plugBack(); return; }
        sendCommand("test.battery.stop");
    }

    // The guided test cannot end by itself: ask, whatever the alert settings, to plug the UPS back.
    void plugBack() {
        notify("plugBack", {fmtNum(derive().get("charge"))});
        addEvent(time(nullptr), "warning", "plugBack", arr({derive().get("charge"), test_.stopReason}));
    }

    void superviseTest(const Json& dv, time_t now) {
        if (!test_.active) return;
        double elapsed = (double)(now - test_.startedAt);
        if (vars_.empty() || !linkUp_) {
            if (elapsed > 120) finishTest(dv, now, "aborted", "link");
            return;
        }
        std::string tr = dv.get("testResult").str();
        bool ob = dv.get("onBattery").b();
        debugLine("test", test_.kind + " t+" + std::to_string((long)elapsed) + "s status \"" + var("ups.status") + "\" result \"" + tr +
                              "\" charge " + fmtNum(dv.get("charge")) + " V " + fmtNum(dv.get("battV")) + " load " + fmtNum(dv.get("loadW")) +
                              " W runtime " + fmtNum(dv.get("runtimeS")) + " in " + fmtNum(dv.get("inV")) + (test_.stopping ? " stopping" : ""));

        if (test_.kind == "quick") {
            // ups.test.result often reads "Done and passed" before and after: follow the test
            // through its own phase ("In progress" or a few seconds on battery).
            if (tr == "In progress" || ob) test_.sawOB = true;
            bool done = tr.compare(0, 4, "Done") == 0 && (test_.sawOB ? !ob : tr != test_.resultBefore);
            if (done) finishTest(dv, now, tr == "Done and passed" ? "passed" : tr == "Done and warning" ? "warning" : "failed", "");
            else if (tr == "Aborted" && elapsed > 2) finishTest(dv, now, "aborted", "ups");
            else if (elapsed > 90) finishTest(dv, now, ob ? "warning" : "passed", "timeout");
            return;
        }

        // safe deep test
        double charge = dv.get("charge").num(-1), v = dv.get("battV").num(-1), load = dv.get("loadW").num(test_.loadW);
        if (ob && !test_.sawOB) {
            test_.sawOB = true;
            test_.obAt = now;
            test_.stepV = v;
            double amps = load / (kEta * (v > 0 ? v : 1));
            if (test_.v0 > 0 && v > 0 && amps > 0.5 && test_.v0 > v) test_.ir = std::round((test_.v0 - v) / amps * 1000);   // mΩ
            test_.lastT = (double)now;
        }
        if (test_.sawOB && ob) {
            double dt = (double)now - test_.lastT;
            if (dt > 0 && dt < 120) test_.usedWh += load * dt / 3600.0;
            test_.lastT = (double)now;
            if (test_.curve.size() < 1500) test_.curve.push(arr({(long long)(now - test_.startedAt), v, charge}));
        }
        if (!test_.sawOB) {
            if (test_.kind == "unplug") { if (elapsed > 300) finishTest(dv, now, "aborted", "not_unplugged"); }   // 5 min to unplug it
            else if (elapsed > 30) finishTest(dv, now, "failed", tr == "Aborted" || tr.compare(0, 4, "Done") == 0 ? "ups_refused" : "not_started");
            return;
        }
        if (test_.stopping && test_.kind == "unplug") {
            if (!ob) finishTest(dv, now, "", test_.stopReason);
            else if (now - test_.stopSentAt >= 120 && !test_.remindedAt) { test_.remindedAt = now; plugBack(); }   // once more after 2 min
            else if (now - test_.stopSentAt > 900) finishTest(dv, now, "warning", "not_plugged_back");
            return;
        }
        if (test_.stopping) {
            if (!ob) finishTest(dv, now, "", test_.stopReason);
            else if (now - test_.stopSentAt > 20 && now - test_.stopSentAt < 25) sendCommand("test.battery.stop");   // once more
            else if (now - test_.stopSentAt > 90) finishTest(dv, now, "warning", "stop_ignored");
            return;
        }
        if (!ob) {   // the UPS ended the test by itself, or the guided test was plugged back early
            if (test_.kind == "unplug") finishTest(dv, now, "aborted", "plugged_early");
            else finishTest(dv, now, tr == "Done and error" ? "failed" : tr == "Aborted" ? "aborted" : "passed", "ups");
            return;
        }
        const Json& ts = settings_.get("tests");
        double inV = dv.get("inV").num(-1), lo = dv.get("transferLow").num(-1);
        if (charge >= 0 && charge <= test_.floor) stopTest("floor");
        else if (charge < 0) stopTest("no_charge");   // the guard is the charge: never run blind
        else if (dv.get("lowBattery").b()) stopTest("low_battery");
        else if (dv.get("runtimeS").isNumber() && dv.get("runtimeS").num() < ts.get("minRuntimeMin").num(15) * 60) stopTest("runtime");
        else if (v > 0 && v < minVoltage()) stopTest("voltage");
        else if (test_.kind != "unplug" && inV >= 0 && lo > 0 && inV < lo) stopTest("utility");   // real outage: hand back to the UPS's own logic
        else if (elapsed > ts.get("maxMinutes").num(30) * 60) stopTest("timeout");   // safety net if the charge stalls
    }

    void finishTest(const Json& dv, time_t now, std::string result, const std::string& reason) {
        Json r = Json::object();
        double chargeEnd = dv.get("charge").num(-1);
        if (result.empty()) {   // stopped by UPS Insight
            bool early = reason == "low_battery" || reason == "voltage" || reason == "runtime";
            result = reason == "utility" || reason == "user" ? "aborted" : early ? "failed" : "passed";
            if (dv.get("testResult").str() == "Done and error") result = "failed";
        }
        r["t"] = (long long)test_.startedAt;
        r["kind"] = test_.kind;
        r["by"] = test_.by;
        r["durationS"] = (long long)(now - test_.startedAt);
        r["chargeStart"] = test_.chargeStart;
        r["chargeEnd"] = chargeEnd;
        r["floor"] = test_.kind != "quick" ? Json(test_.floor) : Json();
        r["result"] = result;
        r["reason"] = reason;
        r["upsResult"] = dv.get("testResult").str();
        if (test_.kind != "quick" && test_.sawOB) {
            // discharge speed on battery, and how it compares with the first guided test:
            // the same load draining faster means less capacity left (no load or voltage needed)
            double drop = test_.chargeStart - chargeEnd, minutes = (double)(now - test_.obAt) / 60.0;
            if (drop >= 10 && minutes > 0) {
                double rate = drop / minutes;
                r["pctPerMin"] = std::round(rate * 100) / 100;
                if (test_.kind == "unplug") {
                    double base = battery_.get("unplugBaseline").num(0), baseW = battery_.get("unplugBaselineW").num(0);
                    if (base <= 0) { battery_["unplugBaseline"] = r.get("pctPerMin"); battery_["unplugBaselineW"] = test_.loadW; batteryDirty_ = true; }
                    else if (baseW <= 0 || test_.loadW <= 0 || std::fabs(test_.loadW - baseW) <= baseW * 0.2) r["capacityIdx"] = std::round(base / rate * 100);
                }
            }
            r["ir"] = test_.ir > 0 ? Json(test_.ir) : Json();
            r["v0"] = test_.v0 > 0 ? Json(test_.v0) : Json();
            r["stepV"] = test_.stepV > 0 ? Json(test_.stepV) : Json();
            r["loadW"] = test_.loadW;
            r["usedWh"] = r1(test_.usedWh);
            // energy the full pack would deliver to the load at this rate
            r["capacityWh"] = drop >= 10 ? Json(std::round(test_.usedWh / (drop / 100.0))) : Json();
            r["soh"] = test_.sohStart > 0 ? Json(test_.sohStart) : Json();
            // the curve, at most ~150 points
            Json c = Json::array();
            size_t n = test_.curve.size(), step = n > 150 ? (n + 149) / 150 : 1;
            for (size_t i = 0; i < n; i += step) c.push(test_.curve.at(i));
            if (n && (n - 1) % step) c.push(test_.curve.at(n - 1));
            r["curve"] = c;
            if (test_.ir > 0 && !battery_.get("irBaseline").isNumber()) { battery_["irBaseline"] = test_.ir; batteryDirty_ = true; }
        }
        debugLine("test", "done " + r.dump());
        tests_.push(r);
        while (tests_.size() > 200) { Json k = Json::array(); for (size_t i = 1; i < tests_.size(); i++) k.push(tests_.at(i)); tests_ = k; }
        testsDirty_ = true;
        bool bad = result == "failed" || result == "aborted" || result == "warning";
        addEvent(now, bad ? "warning" : "info", "testDone", arr({test_.kind, result, reason, chargeEnd, r.get("ir")}));
        if (bad && alert("testFailed")) notify("testFailed", {test_.kind, result});
        test_ = TestRun();
        flush(true);
    }

    Json testState(const Json& dv, time_t now) const {
        Json t = Json::object();
        t["active"] = test_.active;
        if (!test_.active) return t;
        t["kind"] = test_.kind;
        t["by"] = test_.by;
        t["startedAt"] = (long long)test_.startedAt;
        t["elapsedS"] = (long long)(now - test_.startedAt);
        t["floor"] = test_.floor;
        t["stopping"] = test_.stopping;
        t["onBattery"] = test_.sawOB;
        t["v0"] = test_.v0;
        t["stepV"] = test_.stepV > 0 ? Json(test_.stepV) : Json();
        t["ir"] = test_.ir > 0 ? Json(test_.ir) : Json();
        t["usedWh"] = r1(test_.usedWh);
        t["curve"] = test_.curve;
        // projected stop: charge trend over the last minute
        size_t n = test_.curve.size();
        if (n >= 4) {
            std::vector<std::pair<double, double>> pts;
            for (size_t i = n > 20 ? n - 20 : 0; i < n; i++) pts.emplace_back(test_.curve.at(i).at(0).num(), test_.curve.at(i).at(2).num());
            double s, b;
            if (fitLine(pts, s, b) && s < 0) {
                double at = (test_.floor - b) / s;
                t["projectedStop"] = (long long)(test_.startedAt + (time_t)at);
            }
        }
        (void)dv;
        return t;
    }

    // ---- publish -------------------------------------------------------------------------
    void publish(const Json& dv, bool ok, time_t now) {
        Json syn = synology();
        Json health = computeHealth(profile(), dv, battery_, tests_, daily_, syn, now);
        Json advice = Json::array(), all = computeAdvice(profile(), dv, health, syn);
        for (const Json& a : all.elems())   // no deep-test tip for a UPS without the test
            if (a.get("code").str() != "tipDeep" || hasCmd("test.battery.start.deep")) advice.push(a);
        if (ok) lastHealth_ = health;
        while (!transfers_.empty() && transfers_.front() < now - 86400) transfers_.pop_front();

        Json s = Json::object();
        s["version"] = UPSI_PACKAGE_VERSION;
        s["at"] = (long long)now;
        s["demo"] = !envStr("UPSI_DEMO").empty();
        Json n = Json::object();
        n["host"] = settings_.get("nut").get("host");
        n["port"] = settings_.get("nut").get("port");
        n["ups"] = upsName_;
        n["list"] = upsList_;
        n["server"] = serverVersion_;
        n["connected"] = ok;
        n["error"] = lastError_;
        n["pollSeconds"] = settings_.get("nut").get("pollSeconds");
        n["helper"] = helper_ >= 0;
        n["commands"] = canCommand();
        n["route"] = route();
        n["driverProbe"] = driverProbe_;
        {   // the Task Scheduler root route (rootcmd.cpp): its last state, for the interface
            Json rt = readJsonFile(var_ + "/run/root.json");
            n["rootTask"] = rt.isObject() ? rt : Json();
        }
        n["uid"] = (long long)geteuid();
        s["nut"] = n;
        s["ups"] = dv;
        Json cmds = Json::array();
        for (auto& c : cmds_) cmds.push(c);
        s["cmds"] = cmds;
        s["synology"] = syn;
        s["health"] = health;
        s["advice"] = advice;
        s["test"] = testState(dv, now);
        Json can = Json::object();
        can["quick"] = testBlocker("quick", dv);
        can["deep"] = testBlocker("deep", dv);
        can["unplug"] = testBlocker("unplug", dv);
        can["beeper"] = !canCommand() ? "" : hasCmd("beeper.mute") ? "beeper.mute" : hasCmd("beeper.disable") ? "beeper.disable" : "";
        can["beeperOn"] = canCommand() && hasCmd("beeper.enable") ? "beeper.enable" : "";   // alarm back on after a mute or disable
        can["setBatteryDate"] = canCommand() && rw_.count("battery.date") > 0;
        s["can"] = can;
        s["minVoltage"] = r1(minVoltage());
        s["floorMin"] = floorMin();
        s["transfers24h"] = (long long)transfers_.size();
        // the last 30 tests; only the last deep test keeps its discharge curve here
        size_t lastDeep = tests_.size();
        for (size_t i = tests_.size(); i-- > 0;) if (tests_.at(i).get("curve").size() > 2) { lastDeep = i; break; }
        Json tl = Json::array();
        size_t from = tests_.size() > 30 ? tests_.size() - 30 : 0;
        if (lastDeep < from) { tl.push(tests_.at(lastDeep)); }
        for (size_t i = from; i < tests_.size(); i++) {
            Json t = tests_.at(i);
            if (i != lastDeep) t["curve"] = Json();
            tl.push(t);
        }
        s["tests"] = tl;
        Json ev = Json::array();
        for (size_t i = events_.size() > 100 ? events_.size() - 100 : 0; i < events_.size(); i++) ev.push(events_.at(i));
        s["events"] = ev;
        // incidents in progress, and the last ones closed
        Json open = Json::array(), rec = Json::array();
        for (auto& kv : incidents_) if (kv.second.open) { Json j = incidentJson(kv.first, kv.second, now); j["open"] = true; open.push(j); }
        for (size_t i = recentIncidents_.size() > 50 ? recentIncidents_.size() - 50 : 0; i < recentIncidents_.size(); i++) rec.push(recentIncidents_[i]);
        Json inc = Json::object();
        inc["open"] = open;
        inc["recent"] = rec;
        inc["days"] = settings_.get("history").get("days");
        s["incidents"] = inc;
        s["battery"] = battery_;
        writeFileAtomic(run_ + "/state.json", s.dump());
    }

    // ---- periodic -------------------------------------------------------------------------
    void everyMinute(time_t now) {
        struct tm tm;
        localtime_r(&now, &tm);
        if (tm.tm_mday != lastDay_) { if (lastDay_ != -1) closeDay(now); lastDay_ = tm.tm_mday; }
        flush(false);
        cleanDir(run_ + "/responses", now, 300);
        cleanDir(run_ + "/requests", now, 300);

        // schedule: deep first (it includes what a quick test checks)
        const Json& ts = settings_.get("tests");
        char key[16];
        strftime(key, sizeof key, "%Y%m%d", &tm);
        bool atHour = tm.tm_hour == ts.get("hour").i(3);
        bool onDay = tm.tm_mday == ts.get("day").i(1);
        std::string deep = ts.get("deep").str(), quick = ts.get("quick").str();
        bool deepDue = onDay && (deep == "monthly" || (deep == "quarterly" && tm.tm_mon % 3 == 0) || (deep == "yearly" && tm.tm_mon == 0));
        bool quickDue = (quick == "monthly" && onDay) || (quick == "weekly" && tm.tm_wday == 0);
        if (atHour && deepDue && firedDeep_ != key) { firedDeep_ = key; wantDeepUntil_ = now + 86400; }
        else if (atHour && quickDue && !deepDue && firedQuick_ != key) { firedQuick_ = key; wantQuickUntil_ = now + 6 * 3600; }
        Json dv = derive();
        if (wantDeepUntil_ > now && tm.tm_min == 0) {   // retried every hour until the conditions are met
            std::string why = startTest("deep", "scheduled", 0);
            if (why.empty() || why == "not_supported") wantDeepUntil_ = 0;
            else logLine("daemon", "scheduled deep test postponed: " + why);
        }
        if (wantQuickUntil_ > now && !test_.active) {
            std::string why = startTest("quick", "scheduled", 0);
            if (why.empty() || why == "not_supported") wantQuickUntil_ = 0;
        }
        (void)dv;
    }

    void cleanDir(const std::string& dir, time_t now, int maxAge) {
        DIR* dp = opendir(dir.c_str());
        if (!dp) return;
        while (dirent* e = readdir(dp)) {
            if (e->d_name[0] == '.') continue;
            std::string f = dir + "/" + e->d_name;
            struct stat st;
            if (lstat(f.c_str(), &st) == 0 && now - st.st_mtime > maxAge) unlink(f.c_str());
        }
        closedir(dp);
    }

    // ---- requests from the web API ------------------------------------------------------------
    void processRequests() {
        std::string dir = run_ + "/requests";
        DIR* dp = opendir(dir.c_str());
        if (!dp) return;
        std::vector<std::string> names;
        while (dirent* e = readdir(dp)) {
            std::string n = e->d_name;
            if (n.size() > 4 && n.size() <= 44 && n.substr(n.size() - 4) == ".req") names.push_back(n);
        }
        closedir(dp);
        std::sort(names.begin(), names.end());
        for (auto& n : names) {
            std::string id = n.substr(0, n.size() - 4);
            bool clean = !id.empty() && std::all_of(id.begin(), id.end(), [](char c) { return isalnum((unsigned char)c); });
            std::string text = clean ? readTextFile(dir + "/" + n) : "";
            unlink((dir + "/" + n).c_str());
            if (text.empty() || text.size() > 4096) continue;
            bool ok = false;
            Json req = Json::parse(text, &ok);
            Json res = Json::object();
            std::string cmd = ok ? req.get("cmd").str() : "";
            time_t now = time(nullptr);
            if (cmd == "refresh" || cmd == "reload") {
                reloadSettings(true);
                lastSlow_ = lastNutInfo_ = 0;
                poll(now);
                res["ok"] = true;
            } else if (cmd == "test") {
                std::string why = startTest(req.get("kind").str(), "manual", req.get("floor").num(0));
                res["ok"] = why.empty();
                if (!why.empty()) res["error"] = why;
                poll(now);
            } else if (cmd == "stoptest") {
                if (test_.active && (test_.kind == "deep" || test_.kind == "unplug")) { stopTest("user"); res["ok"] = true; }
                else if (test_.active) { sendCommand("test.battery.stop"); res["ok"] = true; }
                else { res["ok"] = false; res["error"] = "no_test"; }
                poll(now);
            } else if (cmd == "beeper") {
                std::string c = req.get("command").str();
                if (!canCommand()) { res["ok"] = false; res["error"] = "no_helper"; poll(now); writeFileAtomic(run_ + "/responses/" + id + ".res", res.dump()); continue; }
                res["ok"] = (c == "beeper.mute" || c == "beeper.disable" || c == "beeper.enable") && hasCmd(c) && sendCommand(c);
                if (!res.get("ok").b()) res["error"] = lastCommandResult_.empty() ? "not_supported" : lastCommandResult_;
                lastSlow_ = 0;
                poll(now);
            } else if (cmd == "newbattery") {
                time_t since = parseDate(req.get("date").str());
                battery_ = Json::object();
                battery_["since"] = (long long)(since > 0 ? since : now);
                battery_["cycles"] = 0;
                batteryDirty_ = true;
                addEvent(now, "info", "newBattery", arr({req.get("date").str()}));
                res["ok"] = true;
                if (req.get("setUps").b() && canCommand() && rw_.count("battery.date") && since > 0) {
                    // keep the format the UPS uses (APC: MM/DD/YY)
                    struct tm tm;
                    localtime_r(&since, &tm);
                    char b[16];
                    const std::string& old = rw_["battery.date"];
                    strftime(b, sizeof b, old.size() == 8 && old[2] == '/' ? "%m/%d/%y" : "%Y/%m/%d", &tm);
                    std::string r;
                    res["upsDate"] = sendLine(std::string("SET battery.date ") + b, r);
                    debugLine("command", std::string("SET battery.date ") + b + " -> " + r);
                    if (!res.get("upsDate").b()) res["upsDateError"] = r;
                    lastSlow_ = 0;
                }
                flush(true);
                poll(now);
            } else {
                res["ok"] = false;
                res["error"] = "unknown_command";
            }
            debugLine("request", text + " -> " + res.dump());
            writeFileAtomic(run_ + "/responses/" + id + ".res", res.dump());
        }
    }

    std::string var_, run_;
    int helper_;
    Json driverProbe_;
    time_t driverProbeAt_ = 0;
    int lastProbeOk_ = -1;
    Json settings_, battery_, tests_, events_, lastHealth_, upsList_ = Json::array();
    NutClient nut_;
    std::map<int, std::string> prevOutlets_;
    std::string upsName_, serverVersion_, lastError_, lastCommandResult_, prevTestResult_, prevAlarm_, lastDebugError_, lastSynoRaw_;
    std::map<std::string, Incident> incidents_;
    std::deque<Json> recentIncidents_;
    time_t lastSnapshot_ = 0, lastOkPoll_ = 0;
    double prevInV_ = -1, prevBattV_ = -1;
    VarMap vars_, rw_;
    std::vector<std::string> cmds_, clients_;
    bool clientsOk_ = false, linkUp_ = true;
    int failures_ = 0;
    time_t settingsMtime_ = -1, startedAt_ = 0, lastSlow_ = 0, lastNutInfo_ = 0, lastFlush_ = 0;
    long settingsSize_ = -1;
    bool prevOB_ = false, prevLow_ = false, prevRB_ = false, prevOut_ = false, prevOver_ = false, prevKnown_ = false, obByTest_ = false;
    time_t obSince_ = 0;
    double obStartCharge_ = -1, obMinCharge_ = -1;
    std::deque<time_t> transfers_;
    Minute cur_;
    std::deque<std::string> recent_;
    long long lastSavedMinute_ = 0;
    std::map<std::string, std::string> pendingMinutes_;   // day file -> rows
    std::vector<std::pair<double, double>> daily_;
    double dayRt100_ = -1, dayLoad_ = 0, dayMin_ = 1e9, dayMax_ = 0;
    int dayLoadN_ = 0, dayOb_ = 0, lastDay_ = -1;
    bool eventsDirty_ = false, batteryDirty_ = false, testsDirty_ = false;
    TestRun test_;
    std::string firedDeep_, firedQuick_;
    time_t wantDeepUntil_ = 0, wantQuickUntil_ = 0;
};

}  // namespace

// True while the package is started in Package Center and this binary is still the installed one.
bool packageActive() {
    const char* flag = getenv("UPSI_ENABLED_FLAG");
    if (flag && *flag && access(flag, F_OK) != 0) return false;
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0;
        if (strstr(buf, " (deleted)")) return false;
    }
    return true;
}

// Started as root (DSM's systemd unit, enabled once by the administrator) while the package
// already runs the monitor under its own account (monitoring only): stop that one and take over,
// so the commands to the UPS become available. Only a monitor of this package is stopped: the
// pid comes from its own runtime folder and must be this program, not running as root.
static bool takeOver(const std::string& var, int lock) {
    std::string pidText = readTextFile(var + "/run/daemon.pid");
    pid_t pid = (pid_t)atol(pidText.c_str());
    if (pid <= 1) { logLine("daemon", "lock held, no package monitor pid in " + var + "/run"); return false; }
    struct stat st;
    std::string proc = "/proc/" + std::to_string((long)pid);
    // argv[0] and argv[1] from cmdline (readable by all, unlike exe without CAP_SYS_PTRACE)
    auto args = split(readTextFile(proc + "/cmdline"), '\0');
    std::string e = args.size() >= 2 && args[1] == "daemon" ? args[0] : "";
    uid_t owner = 0;
    for (auto& l : split(readTextFile(proc + "/status"), '\n'))
        if (l.compare(0, 4, "Uid:") == 0) owner = (uid_t)atol(l.substr(4).c_str());   // real uid
    if (e.size() < 5 || e.compare(e.size() - 5, 5, "/upsi") != 0 || owner == 0 || stat(proc.c_str(), &st) != 0) {
        logLine("daemon", "lock held by pid " + std::to_string((long)pid) + " (" + (e.empty() ? "?" : e) + ", uid " + std::to_string((long)owner) +
                              "): not a package monitor, not taking over");
        return false;
    }
    st.st_uid = owner;
    logLine("daemon", "started as root: taking over from the monitor " + std::to_string((long)pid) + " started by the package (uid " +
                          std::to_string((long)st.st_uid) + ")");
    kill(pid, SIGTERM);
    for (int i = 0; i < 60; i++) {
        usleep(500000);
        if (flock(lock, LOCK_EX | LOCK_NB) == 0) return true;
    }
    return false;
}

int runDaemon(const std::string& var, bool once) {
    std::string run = envStr("UPSI_RUN");
    if (run.empty()) run = daemonRunDir(var);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = onSignal;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    umask(022);
    setLogFile(var + "/upsi.log");
    if (!ensureDir(run, 0755) || !ensureDir(run + "/requests", 0700) || !ensureDir(run + "/responses", 0755) || !ensureDir(var + "/history", 0755)) {
        fprintf(stderr, "upsi daemon: cannot prepare %s or %s\n", run.c_str(), var.c_str());
        logLine("daemon", "cannot prepare " + run + " or " + var + ": " + strerror(errno));
        return 1;
    }
    // One daemon at a time, whoever started it (DSM's systemd unit as root, or the package
    // itself under its account): the lock lives in the data folder, and flock() works on a
    // read-only descriptor, so either account can take it whoever created the file.
    std::string lockFile = var + "/.daemon.lock";
    int lock = open(lockFile.c_str(), O_RDONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (lock < 0) lock = open(lockFile.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) != 0 && !(geteuid() == 0 && takeOver(var, lock))) {
        logLine("daemon", "already running (uid " + std::to_string((long)geteuid()) + "), exiting");
        return 0;
    }

    struct stat st;
    int helperFd = -1;
    if (geteuid() == 0 && stat(var.c_str(), &st) == 0 && st.st_uid != 0) {
        // hand the working files to the service account, then split
        for (const std::string& d : {run, run + "/requests", run + "/responses", var + "/history"}) {
            if (chown(d.c_str(), st.st_uid, st.st_gid) != 0) {}
            if (DIR* dir = opendir(d.c_str())) {
                while (struct dirent* e = readdir(dir)) if (e->d_name[0] != '.') if (lchown((d + "/" + e->d_name).c_str(), st.st_uid, st.st_gid) != 0) {}
                closedir(dir);
            }
        }
        // the log must exist before it is handed over, or the helper would create it as root
        int lf = open((var + "/upsi.log").c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (lf >= 0) close(lf);
        for (const char* f : {"/battery.json", "/tests.json", "/events.json", "/settings.json", "/upsi.log"})
            if (lchown((var + f).c_str(), st.st_uid, st.st_gid) != 0) {}
        int sv[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) return 1;
        pid_t pid = fork();
        if (pid < 0) return 1;
        if (pid > 0) {
            close(sv[1]);
            helperLoop(sv[0], pid);   // does not return
            return 0;
        }
        close(sv[0]);
        if (lock >= 0) close(lock);   // the helper keeps it for the life of the service
        if (!becomeServiceAccount(st.st_uid, st.st_gid)) {
            logLine("daemon", std::string("cannot switch to the service account: ") + strerror(errno));
            return 1;
        }
        helperFd = sv[1];
    }
    Monitor m(var, run, helperFd);
    int rc = m.run(once);
    logLine("daemon", "stopped, exit " + std::to_string(rc));
    return rc;
}

}  // namespace upsi
