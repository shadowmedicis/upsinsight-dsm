// `upsi root`: the one root entry point, run by a DSM Task Scheduler task (user root, event
// Boot-up) that the administrator creates once. It never touches DSM's UPS service or its
// configuration.
//
// DSM 7 runs third-party packages under their own account and never starts the package's root
// systemd unit, so commands to the UPS (battery tests, beeper) are unavailable: DSM's NUT driver
// socket is root only (/run/ups_state/usbhid-ups-<ups>, 0660 root:root on DSM 7.2.2 and 7.4.1).
//
// The task starts a small root watcher and returns at once. Every 15 s the watcher checks that
// the package is started (its "enabled" flag) and that the monitor runs with its root helper; if
// not, it starts `upsi daemon` as root, which takes over from the monitor the package started
// under its own account and splits at once (monitor: service account, no capability; helper:
// root with CAP_DAC_OVERRIDE and CAP_KILL only, forwarding only tests, beeper and battery.date).
// So after a package upgrade or restart, commands come back within a minute, without a reboot.
//
// The program file belongs to the package account. So that this account can never get root by
// replacing it, nothing is run as root unless its SHA-256 matches the fingerprint written at
// build time in the package's systemd unit, a file DSM installs owned by root
// (conf/systemd/pkg-upsinsight-monitor.service, "# upsi-sha256: <hex>"). The file is hashed
// through the descriptor that is then executed (fexecve), so it cannot be swapped in between.
// The task's command line checks the same fingerprint before its first run.
//
// Every step goes to upsi.log (shown in the diagnostic file), and the last state to
// var/run/root.json, shown by the interface.
#include "app.h"

#include <cstdint>
#include <cstdio>
#include <sstream>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace upsi {

namespace {

// ---------------------------------------------------------------- SHA-256 (FIPS 180-4)

struct Sha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char buf[64];
    size_t len = 0;
    uint64_t total = 0;
    static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const unsigned char* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
            0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
            0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
            0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
            0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
            0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = hh + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void add(const unsigned char* p, size_t n) {
        total += n;
        while (n) {
            size_t take = std::min(n, 64 - len);
            memcpy(buf + len, p, take);
            len += take; p += take; n -= take;
            if (len == 64) { block(buf); len = 0; }
        }
    }
    std::string hex() {
        uint64_t bits = total * 8;
        unsigned char pad = 0x80, zero = 0;
        add(&pad, 1);
        while (len != 56) add(&zero, 1);
        unsigned char l[8];
        for (int i = 0; i < 8; i++) l[i] = (unsigned char)(bits >> (56 - 8 * i));
        add(l, 8);
        static const char* x = "0123456789abcdef";
        std::string r;
        for (uint32_t v : h) for (int s = 28; s >= 0; s -= 4) r += x[(v >> s) & 15];
        return r;
    }
};

std::string sha256Fd(int fd) {
    Sha256 s;
    unsigned char b[65536];
    if (lseek(fd, 0, SEEK_SET) != 0) return "";
    for (;;) {
        ssize_t n = read(fd, b, sizeof b);
        if (n < 0) { if (errno == EINTR) continue; return ""; }
        if (n == 0) break;
        s.add(b, (size_t)n);
    }
    return s.hex();
}

// ---------------------------------------------------------------- paths

struct Paths {
    std::string pkg, bin, unit, var, enabled, pidFile;
};

Paths paths() {
    Paths p;
    p.pkg = "/var/packages/upsinsight";
    p.pidFile = "/run/upsinsight-root.pid";
#ifdef UPSI_DEV
    if (!envStr("UPSI_PKG").empty()) { p.pkg = envStr("UPSI_PKG"); p.pidFile = p.pkg + "/root.pid"; }
#endif
    p.bin = p.pkg + "/target/bin/upsi";
    p.unit = p.pkg + "/conf/systemd/pkg-upsinsight-monitor.service";
    p.var = p.pkg + "/var";
    p.enabled = p.pkg + "/enabled";
    return p;
}

bool exists(const std::string& f) { struct stat st; return stat(f.c_str(), &st) == 0; }

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

std::vector<std::string> nulSplit(const std::string& s) {
    std::vector<std::string> r;
    std::string cur;
    for (char c : s) { if (c) cur += c; else { r.push_back(cur); cur.clear(); } }
    if (!cur.empty()) r.push_back(cur);
    return r;
}

long statusField(pid_t pid, const char* key) {   // first number of a /proc/<pid>/status line
    std::string st = readTextFile("/proc/" + std::to_string((long)pid) + "/status");
    size_t k = st.find(std::string("\n") + key + ":");
    if (k == std::string::npos) return -1;
    return atol(st.c_str() + k + strlen(key) + 2);
}

bool isUpsi(pid_t pid, const char* sub) {
    auto a = nulSplit(readTextFile("/proc/" + std::to_string((long)pid) + "/cmdline"));
    return a.size() >= 2 && a[0].size() >= 4 && a[0].compare(a[0].size() - 4, 4, "upsi") == 0 && a[1] == sub;
}

// The monitor runs and its parent is the root helper: commands to the UPS are available.
bool rootRouteActive(const Paths& p, pid_t* helper = nullptr) {
    std::vector<std::string> dirs = {"/run/upsinsight", p.var + "/run"};   // the daemon's run folder as root, as the package
#ifdef UPSI_DEV
    if (!envStr("UPSI_RUN").empty()) dirs.insert(dirs.begin(), envStr("UPSI_RUN"));
#endif
    for (auto& d : dirs) {
        pid_t mon = (pid_t)atol(readTextFile(d + "/daemon.pid").c_str());
        if (mon <= 1 || (kill(mon, 0) != 0 && errno == ESRCH)) continue;
        pid_t parent = (pid_t)statusField(mon, "PPid");
        if (parent <= 1 || statusField(parent, "Uid") != 0 || !isUpsi(parent, "daemon")) continue;
        if (helper) *helper = parent;
        return true;
    }
    return false;
}

// Opens the program and checks it against the root-owned fingerprint. Returns the descriptor
// to execute, or -1 with the reason.
int openVerified(const Paths& p, std::string& why) {
    struct stat us;
    if (stat(p.unit.c_str(), &us) != 0) { why = "no " + p.unit; return -1; }
    if (us.st_uid != 0 || (us.st_mode & 022)) { why = p.unit + " is not owned by root and protected"; return -1; }
    std::string want;
    std::stringstream ss(readTextFile(p.unit));
    for (std::string l; std::getline(ss, l);)
        if (l.compare(0, 15, "# upsi-sha256: ") == 0) want = trim(l.substr(15));
    int fd = open(p.bin.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) { why = "cannot open " + p.bin + ": " + strerror(errno); return -1; }
    struct stat bs;
    if (fstat(fd, &bs) != 0 || !S_ISREG(bs.st_mode)) { close(fd); why = p.bin + " is not a file"; return -1; }
    std::string got = sha256Fd(fd);
    if (want.size() != 64) {
#ifdef UPSI_DEV
        return fd;   // development build: no fingerprint in the test package
#else
        close(fd);
        why = "no fingerprint in " + p.unit;
        return -1;
#endif
    }
    if (got != want) { close(fd); why = "the program does not match the package fingerprint (" + got.substr(0, 12) + " instead of " + want.substr(0, 12) + ")"; return -1; }
    return fd;
}

void giveToPackage(const Paths& p, const std::string& f) {
    struct stat st;
    if (stat(p.var.c_str(), &st) == 0 && st.st_uid != 0) if (lchown(f.c_str(), st.st_uid, st.st_gid) != 0) {}
}

void status(const Paths& p, const std::string& event, bool ok) {
    Json j = Json::object();
    j["pid"] = (long long)getpid();
    j["at"] = (long long)time(nullptr);
    j["event"] = event;
    j["ok"] = ok;
    std::string f = p.var + "/run/root.json";
    writeFileAtomic(f, j.dump() + "\n");
    giveToPackage(p, f);
}

// Runs the verified program as `upsi <args...>` in a new session, detached from the caller.
bool spawnVerified(const Paths& p, int fd, const std::vector<std::string>& args, bool enabledFlag) {
    pid_t a = fork();
    if (a < 0) return false;
    if (a == 0) {
        setsid();
        if (fork() != 0) _exit(0);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); if (null > 2) close(null); }
        if (chdir("/") != 0) {}
        std::vector<std::string> env = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin"};
        if (enabledFlag) env.push_back("UPSI_ENABLED_FLAG=" + p.enabled);
#ifdef UPSI_DEV
        for (const char* k : {"UPSI_PKG", "UPSI_DRIVER_DIRS", "UPSI_RUN", "UPSI_SYNOINFO", "UPSI_NOTIFY_CMD", "UPSI_DEV_NOAUTH"})
            if (getenv(k)) env.push_back(std::string(k) + "=" + getenv(k));
#endif
        std::vector<char*> av, ev;
        std::string argv0 = p.bin;   // so that /proc/<pid>/cmdline names the program, as takeOver() checks
        av.push_back(&argv0[0]);
        std::vector<std::string> copy = args;
        for (auto& s : copy) av.push_back(&s[0]);
        av.push_back(nullptr);
        for (auto& s : env) ev.push_back(&s[0]);
        ev.push_back(nullptr);
        fexecve(fd, av.data(), ev.data());
        _exit(127);
    }
    int st;
    waitpid(a, &st, 0);
    return true;
}

volatile sig_atomic_t g_quit = 0;
void onQuit(int) { g_quit = 1; }

int watch(const Paths& p) {
    signal(SIGTERM, onQuit);
    signal(SIGINT, onQuit);
    signal(SIGHUP, SIG_IGN);
    writeFileAtomic(p.pidFile, std::to_string((long)getpid()) + "\n");
    struct stat self;
    stat(p.bin.c_str(), &self);
    logLine("root", "watcher started: keeps the monitor running with its root helper while the package is started");
    status(p, "watcher started", true);
    time_t missingSince = 0, nextTry = 0;
    int failures = 0;
    bool wasActive = false;
    while (!g_quit) {
        time_t now = time(nullptr);
        // package removed: stop for good (the task stays in Task Scheduler and does nothing)
        if (!exists(p.pkg + "/INFO")) {
            if (!missingSince) missingSince = now;
            if (now - missingSince > 600) { logLine("root", "package removed, watcher stops"); break; }
        } else {
            missingSince = 0;
        }
        // package upgraded: continue from the new version, once its file is settled
        struct stat cur;
        if (stat(p.bin.c_str(), &cur) == 0 && (cur.st_ino != self.st_ino || cur.st_mtime != self.st_mtime) && now - cur.st_mtime > 30) {
            std::string why;
            int fd = openVerified(p, why);
            if (fd >= 0) {
                logLine("root", "package updated: watcher continues with the new version");
                unlink(p.pidFile.c_str());
                std::string argv0 = p.bin, a1 = "root", a2 = "--watch";
                char* av[] = {&argv0[0], &a1[0], &a2[0], nullptr};
                fexecve(fd, av, environ);
                close(fd);
                logLine("root", std::string("cannot run the new version: ") + strerror(errno));
            } else {
                logLine("root", "new version not run as root: " + why);
                status(p, "new version refused: " + why, false);
            }
            self = cur;   // do not retry every 15 s
        }
        bool enabled = exists(p.enabled), active = rootRouteActive(p);
        if (active && !wasActive) { logLine("root", "monitor running with its root helper: commands to the UPS available"); status(p, "commands available", true); failures = 0; }
        if (!active && wasActive) logLine("root", enabled ? "root helper gone, restarting" : "package stopped: waiting for it to start again");
        wasActive = active;
        if (enabled && !active && now >= nextTry) {
            std::string why;
            int fd = openVerified(p, why);
            if (fd < 0) {
                logLine("root", "not started: " + why);
                status(p, "not started: " + why, false);
            } else {
                logLine("root", "starting the monitor as root (it takes over from the one the package started)");
                spawnVerified(p, fd, {"daemon", "--var", p.var}, true);
                close(fd);
                pid_t helper = 0;
                for (int i = 0; i < 40 && !g_quit && !rootRouteActive(p, &helper); i++) usleep(500000);
                if (rootRouteActive(p, &helper)) {
                    logLine("root", "monitor started, root helper pid " + std::to_string((long)helper));
                    status(p, "commands available", true);
                    wasActive = true;
                    failures = 0;
                } else {
                    failures++;
                    logLine("root", "the monitor did not start with its root helper (attempt " + std::to_string(failures) + "): see the daemon lines above");
                    status(p, "monitor did not start as root", false);
                }
            }
            nextTry = now + (failures >= 3 ? 300 : 60);
        }
        for (int i = 0; i < 15 && !g_quit; i++) sleep(1);
    }
    unlink(p.pidFile.c_str());
    return 0;
}

}  // namespace

// upsi root [--watch]
int runRootCmd(int argc, char** argv) {
    Paths p = paths();
    setLogFile(p.var + "/upsi.log");
    if (geteuid() != 0) {
        printf("ERR run it as root: DSM Task Scheduler, task user root\n");
        return 1;
    }
    if (argc >= 2 && std::string(argv[1]) == "--watch") return watch(p);

    // run by the Task Scheduler: start the watcher unless one already runs, then return
    logLine("root", "run by DSM Task Scheduler");
    giveToPackage(p, p.var + "/upsi.log");   // in case this line created it
    pid_t w = (pid_t)atol(readTextFile(p.pidFile).c_str());
    if (w > 1 && kill(w, 0) == 0 && isUpsi(w, "root")) {
        logLine("root", "watcher already running, pid " + std::to_string((long)w));
        printf("OK watcher already running (pid %ld)%s\n", (long)w, rootRouteActive(p) ? ", commands to the UPS available" : "");
        return 0;
    }
    std::string why;
    int fd = openVerified(p, why);
    if (fd < 0) {
        logLine("root", "not started: " + why);
        status(p, "not started: " + why, false);
        printf("ERR %s\n", why.c_str());
        return 1;
    }
    spawnVerified(p, fd, {"root", "--watch"}, false);
    close(fd);
    for (int i = 0; i < 20; i++) {
        usleep(100000);
        w = (pid_t)atol(readTextFile(p.pidFile).c_str());
        if (w > 1 && kill(w, 0) == 0) break;
    }
    printf("OK UPS Insight root watcher started (pid %ld): commands to the UPS within a minute; details in upsi.log\n", (long)w);
    return 0;
}

}  // namespace upsi
