// Web API, run by DSM's web server as the package user for
// /webman/3rdparty/upsinsight/api.cgi. It never talks to the UPS: it reads what the daemon
// published and leaves requests for it. Every call must come from a logged-in DSM
// administrator (DSM's own authenticate.cgi, which also checks the SynoToken against CSRF).
#include "app.h"
#include "nut.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <sys/stat.h>

namespace upsi {

namespace {

const char* kPkgVar = "/var/packages/upsinsight/var";

std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else o += s[i];
    }
    return o;
}

std::map<std::string, std::string> parseQuery(const std::string& q) {
    std::map<std::string, std::string> m;
    std::stringstream ss(q);
    for (std::string kv; std::getline(ss, kv, '&');) {
        size_t eq = kv.find('=');
        if (!kv.empty()) m[urlDecode(kv.substr(0, eq))] = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
    }
    return m;
}

void reply(int status, const Json& body) {
    const char* text = status == 200 ? "OK" : status == 400 ? "Bad Request" : status == 401 ? "Unauthorized" : status == 403 ? "Forbidden"
                     : status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" : "Error";
    printf("Status: %d %s\r\nContent-Type: application/json; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n%s\n",
           status, text, body.dump().c_str());
}

void fail(int status, const std::string& code) {
    Json j = Json::object();
    j["ok"] = false;
    j["error"] = code;
    reply(status, j);
}

// Runs DSM's authenticate.cgi with our CGI environment; it prints the user name.
std::string dsmUser() {
    const char* auth = "/usr/syno/synoman/webman/modules/authenticate.cgi";
    if (access(auth, X_OK) != 0) auth = "/usr/syno/synoman/webman/authenticate.cgi";
    if (access(auth, X_OK) != 0) return "";
    int fds[2];
    if (pipe(fds) != 0) return "";
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return ""; }
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 2); }
        std::string token = envStr("HTTP_X_SYNO_TOKEN"), q = envStr("QUERY_STRING");
        if (!token.empty() && q.find("SynoToken=") == std::string::npos) {
            bool safe = std::all_of(token.begin(), token.end(), [](char c) { return isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_'; });
            if (safe) setenv("QUERY_STRING", (q.empty() ? "" : q + "&").append("SynoToken=").append(token).c_str(), 1);
        }
        setenv("REQUEST_METHOD", "GET", 1);
        unsetenv("CONTENT_LENGTH");
        execl(auth, auth, (char*)nullptr);
        _exit(127);
    }
    close(fds[1]);
    std::string out;
    char buf[256];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 && out.size() < 1024) out.append(buf, (size_t)n);
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) return "";
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    bool clean = !out.empty() && out.size() <= 256 && std::none_of(out.begin(), out.end(), [](char c) { return c == ':' || c == ',' || c == '\n' || c == '/'; });
    return clean ? out : "";
}

// Membership of DSM's "administrators" group, read from /etc/group (no NSS in a static binary).
bool isAdmin(const std::string& user) {
    std::ifstream f("/etc/group");
    for (std::string line; std::getline(f, line);) {
        if (line.compare(0, 15, "administrators:") != 0) continue;
        std::stringstream ss(line.substr(line.rfind(':') + 1));
        for (std::string m; std::getline(ss, m, ',');) if (m == user) return true;
    }
    return false;
}

std::string readBody() {
    long len = atol(envStr("CONTENT_LENGTH").c_str());
    if (len <= 0 || len > 65536) return "";
    std::string b((size_t)len, '\0');
    size_t got = 0;
    while (got < (size_t)len) {
        ssize_t n = read(0, &b[got], (size_t)len - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    b.resize(got);
    return b;
}


// Leaves a request for the daemon and waits for its answer.
Json request(const std::string& run, const Json& req, int waitSeconds) {
    Json res = Json::object();
    if (!daemonAlive(run)) { res["ok"] = false; res["error"] = "service_not_running"; return res; }
    unsigned char rnd[8] = {0};
    int ur = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (ur >= 0) { if (read(ur, rnd, sizeof rnd) < 0) {} close(ur); }
    std::string id;
    for (unsigned char c : rnd) { char h[3]; snprintf(h, sizeof h, "%02x", c); id += h; }
    id += std::to_string((long)getpid());
    if (!writeFileAtomic(run + "/requests/" + id + ".req", req.dump(), 0644)) { res["ok"] = false; res["error"] = "cannot_queue"; return res; }
    std::string resFile = run + "/responses/" + id + ".res";
    for (int i = 0; i < waitSeconds * 5; i++) {
        usleep(200 * 1000);
        bool ok = false;
        std::string text = readTextFile(resFile, &ok);
        if (ok && !text.empty()) {
            bool parsed = false;
            Json j = Json::parse(text, &parsed);
            if (parsed) return j;
        }
    }
    res["ok"] = false;
    res["error"] = "timeout";
    return res;
}

// daily.csv: t,runtime100,soh,loadW,obSeconds,minV,maxV
Json dailyRows(const std::string& var, long long since) {
    Json out = Json::array();
    std::ifstream f(var + "/history/daily.csv");
    for (std::string l; std::getline(f, l);) {
        if (atoll(l.c_str()) < since) continue;
        Json row = Json::array();
        std::stringstream ss(l);
        for (std::string c; std::getline(ss, c, ',');) row.push(c.empty() ? Json() : Json(toNum(c, 0)));
        out.push(row);
    }
    return out;
}

Json fileOrEmpty(const std::string& f, Json def) {
    Json j = readJsonFile(f);
    return j.isNull() ? def : j;
}

// Output of a short command (systemctl show), at most 64 KB.

std::string pathInfo(const std::string& p) {
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return p + ": missing (" + strerror(errno) + ")\n";
    char mode[8];
    snprintf(mode, sizeof mode, "%04o", (unsigned)(st.st_mode & 07777));
    std::string kind = S_ISDIR(st.st_mode) ? "dir" : S_ISLNK(st.st_mode) ? "link" : S_ISSOCK(st.st_mode) ? "socket" : "file";
    std::string r = p + ": " + kind + " " + mode + " uid " + std::to_string((long)st.st_uid) + " gid " + std::to_string((long)st.st_gid) +
                    " size " + std::to_string((long long)st.st_size) + (access(p.c_str(), R_OK) == 0 ? " readable" : " NOT readable");
    if (S_ISLNK(st.st_mode)) { char b[512]; ssize_t n = readlink(p.c_str(), b, sizeof b - 1); if (n > 0) { b[n] = 0; r += " -> " + std::string(b); } }
    return r + "\n";
}

// Why the monitoring service runs or not: unit files, systemd's view, processes, folders.
std::string serviceReport(const std::string& var, const std::string& run) {
    std::string r = "web API runs as uid " + std::to_string((long)getuid()) + " gid " + std::to_string((long)getgid()) +
                    ", runtime folder " + run + "\n";
    r += std::string("daemon alive: /run/upsinsight ") + (daemonAlive("/run/upsinsight") ? "yes" : "no") + ", " + var + "/run " +
         (daemonAlive(var + "/run") ? "yes" : "no") + "\n";
    for (const char* p : {"/usr/local/lib/systemd/system/pkg-upsinsight-monitor.service", "/etc/systemd/system/pkg-upsinsight-monitor.service",
                          "/usr/lib/systemd/system/pkg-upsinsight-monitor.service", "/run/systemd/system/pkg-upsinsight-monitor.service",
                          "/usr/local/lib/systemd/system/pkgctl-upsinsight.service.wants", "/etc/systemd/system/pkgctl-upsinsight.service.wants",
                          "/usr/lib/systemd/system/pkgctl-upsinsight.service", "/var/packages/upsinsight/enabled", "/var/packages/upsinsight/target/bin/upsi", "/var/packages/upsinsight/conf/privilege",
                          "/var/packages/upsinsight/conf/systemd/pkg-upsinsight-monitor.service", "/var/packages/upsinsight/var", "/run/upsinsight",
                          "/etc/synoinfo.conf", "/usr/syno/bin/synodsmnotify", "/usr/syno/etc/ups"})
        r += pathInfo(p);
    for (const char* d : {"/usr/local/lib/systemd/system", "/etc/systemd/system", "/run/systemd/system"})
        for (auto& n : listDir(d))
            if (n.find("upsinsight") != std::string::npos) r += std::string(d) + "/" + n + " present\n";
    for (auto& n : listDir(var)) r += pathInfo(var + "/" + n);
    for (auto& n : listDir("/usr/local/lib/systemd/system")) if (n.find("upsinsight") != std::string::npos) r += pathInfo("/usr/local/lib/systemd/system/" + n);
    for (const char* sc : {"/bin/systemctl", "/usr/bin/systemctl"}) {
        if (access(sc, X_OK) != 0) continue;
        r += "--- systemctl show\n" + capture({sc, "show", "--no-pager", "-p", "Id,LoadState,ActiveState,SubState,UnitFileState,Result,ExecMainStatus,ExecMainStartTimestamp,FragmentPath,WantedBy,PartOf",
                                               "pkg-upsinsight-monitor.service", "pkgctl-upsinsight.service"});
        r += "--- systemctl status\n" + capture({sc, "status", "--no-pager", "-n", "20", "pkg-upsinsight-monitor.service"});
        // how DSM starts its own unit for the package, and what the target pulls in
        r += "--- systemctl cat\n" + capture({sc, "cat", "--no-pager", "pkgctl-upsinsight.service"});
        r += "--- systemctl list-dependencies\n" + capture({sc, "list-dependencies", "--no-pager", "pkgctl-upsinsight.service"});
        break;
    }
    // processes of interest (command lines are readable by anyone)
    r += "--- processes\n";
    for (auto& pid : listDir("/proc")) {
        if (pid.find_first_not_of("0123456789") != std::string::npos) continue;
        std::string cmd = readTextFile("/proc/" + pid + "/cmdline");
        for (auto& c : cmd) if (c == 0) c = ' ';
        if (cmd.find("upsi") == std::string::npos && cmd.find("upsd") == std::string::npos && cmd.find("upsmon") == std::string::npos &&
            cmd.find("usbhid-ups") == std::string::npos && cmd.find("nut") == std::string::npos) continue;
        std::string status = readTextFile("/proc/" + pid + "/status"), uid;
        size_t u = status.find("Uid:");
        if (u != std::string::npos) uid = status.substr(u + 4, status.find('\n', u) - u - 4);
        r += pid + " uid" + uid + " " + cmd + "\n";
    }
    return r;
}

// How commands can reach the UPS: the route the monitor uses (root helper or none), the
// privileges of each process, and where DSM's driver socket is.
static std::string capLine(const std::string& status) {
    std::string r;
    std::stringstream ss(status);
    for (std::string l; std::getline(ss, l);)
        if (l.compare(0, 3, "Cap") == 0 || l.compare(0, 10, "NoNewPrivs") == 0 || l.compare(0, 4, "Uid:") == 0) r += "  " + l + "\n";
    return r;
}

std::string commandReport(const std::string& var, const std::string& run) {
    Json nut = readJsonFile(run + "/state.json").get("nut");
    std::string ups = nut.get("ups").str(), r;
    r += "route: " + (nut.get("route").str().empty() ? std::string("none (monitoring only)") : nut.get("route").str()) + "\n";
    const std::string bin = "/var/packages/upsinsight/target/bin/upsi";
    r += "web API process:\n" + capLine(readTextFile("/proc/self/status"));
    for (const std::string& d : {std::string("/run/upsinsight"), var + "/run"}) {
        std::string pid = readTextFile(d + "/daemon.pid");
        while (!pid.empty() && (pid.back() == '\n' || pid.back() == ' ')) pid.pop_back();
        if (!pid.empty() && pid.find_first_not_of("0123456789") == std::string::npos && daemonAlive(d))
            r += "monitor " + pid + " (" + d + "):\n" + capLine(readTextFile("/proc/" + pid + "/status"));
    }
    r += "--- NUT driver socket folders\n";
    for (auto& d : defaultDriverDirs()) {
        struct stat st;
        if (lstat(d.c_str(), &st) != 0) continue;
        r += pathInfo(d);
        for (auto& e : listDir(d)) r += "  " + pathInfo(d + "/" + e);
    }
    // where DSM's driver really listens: the kernel's list of Unix sockets (readable by all)
    r += "--- /proc/net/unix (ups, nut)\n";
    {
        std::stringstream ss(readTextFile("/proc/net/unix"));
        int shown = 0;
        for (std::string l; std::getline(ss, l) && shown < 60;) {
            std::string low = l;
            for (auto& c : low) c = (char)tolower((unsigned char)c);
            if (low.find("ups") == std::string::npos && low.find("nut") == std::string::npos) continue;
            r += "  " + l + "\n";
            shown++;
        }
        std::string sock = ups.empty() ? std::string() : procNetUnixSocket(ups);
        if (!ups.empty()) r += "driver socket for \"" + ups + "\": " + (sock.empty() ? std::string("not listed") : sock) + "\n";
        if (!sock.empty() && sock[0] == '/') {   // its rights: why the service account is refused
            std::string dir = sock.substr(0, sock.rfind('/'));
            r += pathInfo(dir.empty() ? "/" : dir) + pathInfo(sock);
        }
    }
    // the Task Scheduler root route (rootcmd.cpp)
    r += "--- root task (upsi root)\n";
    {
        std::string rj = readTextFile(var + "/run/root.json");
        r += "last state: " + (rj.empty() ? std::string("never ran\n") : rj);
        long w = atol(readTextFile("/run/upsinsight-root.pid").c_str());
        r += "watcher: " + (w > 1 ? std::to_string(w) + (kill((pid_t)w, 0) == 0 || errno == EPERM ? " alive" : " not running") : std::string("none")) + "\n";
        bool shaOk = false;
        for (const char* t : {"/usr/bin/sha256sum", "/bin/sha256sum"}) if (access(t, X_OK) == 0) { r += std::string("sha256sum: ") + t + "\n"; shaOk = true; break; }
        if (!shaOk) r += "sha256sum: NOT FOUND (the task command needs it)\n";
        std::string unit = readTextFile("/var/packages/upsinsight/conf/systemd/pkg-upsinsight-monitor.service");
        size_t k = unit.find("# upsi-sha256: ");
        r += "package fingerprint: " + (k == std::string::npos ? std::string("missing") : unit.substr(k + 15, 16) + "...") + "\n";
        std::string sv = capture({"/bin/systemctl", "--version"}, false);
        r += "systemd: " + sv.substr(0, sv.find('\n')) + "\n";
    }
    // the UPS on the USB bus, from sysfs (cached descriptors, readable by all: the device is not touched)
    r += "--- USB UPS devices (sysfs)\n";
    for (auto& d : listDir("/sys/bus/usb/devices")) {
        std::string base = "/sys/bus/usb/devices/" + d + "/";
        std::string vid = readTextFile(base + "idVendor");
        while (!vid.empty() && vid.back() == '\n') vid.pop_back();
        if (vid != "051d" && vid != "0463" && vid != "09ae" && vid != "0764" && vid != "06da" && vid != "0665") continue;
        auto f = [&](const char* n) { std::string v = readTextFile(base + n); while (!v.empty() && (v.back() == '\n' || v.back() == ' ')) v.pop_back(); return v; };
        r += d + ": " + vid + ":" + f("idProduct") + " \"" + f("manufacturer") + "\" \"" + f("product") + "\" bcdDevice " + f("bcdDevice") +
             " speed " + f("speed") + " busnum " + f("busnum") + " devnum " + f("devnum") + "\n";
        std::string desc = readTextFile(base + "descriptors");
        r += "  descriptors (" + std::to_string(desc.size()) + " bytes): ";
        static const char* hx = "0123456789abcdef";
        for (size_t i = 0; i < desc.size() && i < 128; i++) { r += hx[(unsigned char)desc[i] >> 4]; r += hx[(unsigned char)desc[i] & 15]; r += ' '; }
        r += "\n";
        for (auto& sub : listDir(base)) if (sub.find(':') != std::string::npos) {
            char link[512];
            ssize_t n = readlink((base + sub + "/driver").c_str(), link, sizeof link - 1);
            r += "  interface " + sub + " driver: " + (n > 0 ? std::string(link, (size_t)n).substr(std::string(link, (size_t)n).rfind('/') + 1) : std::string("none (claimed through usbfs, e.g. by NUT)")) + "\n";
        }
        std::string node = "/dev/bus/usb/" + std::string(3 - std::min<size_t>(3, f("busnum").size()), '0') + f("busnum") + "/" +
                           std::string(3 - std::min<size_t>(3, f("devnum").size()), '0') + f("devnum");
        r += "  " + pathInfo(node);
    }
    for (const char* m : {"/sys/kernel/debug/usb/usbmon", "/sys/module/usbmon", "/dev/usbmon0"}) r += pathInfo(m);
    {   // the monitor's own check, through its root helper when it has one
        Json dp = nut.get("driverProbe");
        r += "--- driver socket check by the monitor (route " + nut.get("route").str() + ")\n";
        r += dp.isObject() ? dp.dump() + "\n" : std::string("(not run: no root helper, or no UPS yet)\n");
    }
    if (access(bin.c_str(), X_OK) == 0 && !ups.empty())   // with the web API's rights, which DSM keeps away from the socket
        r += "--- upsi cmd probe " + ups + " (web API account: \"Permission denied\" is expected here)\n" + capture({bin, "cmd", "probe", ups});
    return r;
}

// DSM's NUT server, read like the daemon does.
std::string nutReport(const std::string& var) {
    Json st = loadSettings(var + "/settings.json");
    std::string host = st.get("nut").get("host").str();
    int port = (int)st.get("nut").get("port").i(3493);
    NutClient c;
    std::string r = "connect " + host + ":" + std::to_string(port) + ": ";
    if (!c.connect(host, port)) return r + "FAILED: " + c.error() + "\n(is UPS support enabled in Control Panel › Hardware & Power › UPS?)\n";
    r += "ok, server \"" + c.serverVersion() + "\"\n";
    auto ups = c.listUps();
    r += "LIST UPS: " + std::to_string(ups.size()) + " UPS";
    for (auto& u : ups) r += " " + u;
    r += "\n";
    if (!ups.empty()) {
        VarMap v;
        if (c.listVar(ups[0], v)) {
            r += "LIST VAR " + ups[0] + ": " + std::to_string(v.size()) + " variables\n";
            for (auto& kv : v) r += "  " + kv.first + " = " + kv.second + "\n";
        } else r += "LIST VAR failed: " + c.error() + "\n";
    }
    return r;
}

// Diagnostic bundle: everything that helps to understand a report, as one text file. Serial
// numbers are masked; there are no passwords in any of these files.
std::string diagnosticBundle(const std::string& var, const std::string& run) {
    std::string out;
    auto section = [&](const std::string& title, const std::string& body) {
        out += "\n===== " + title + "\n" + (body.empty() ? std::string("(empty)\n") : body);
        if (!out.empty() && out.back() != '\n') out += "\n";
    };
    auto tail = [](const std::string& text, size_t max) { return text.size() > max ? "[… " + std::to_string(text.size() - max) + " bytes cut]\n" + text.substr(text.size() - max) : text; };
    auto keyLines = [](const std::string& file, const char* prefix) {
        std::string res, text = readTextFile(file);
        std::stringstream ss(text);
        for (std::string l; std::getline(ss, l);) if (prefix == nullptr || l.compare(0, strlen(prefix), prefix) == 0) res += l + "\n";
        return res;
    };
    out += "UPS Insight diagnostic bundle\n";
    out += "generated " + isoLocal(time(nullptr)) + ", package " UPSI_PACKAGE_VERSION + ", service " + (daemonAlive(run) ? "running" : "NOT running") + "\n";
    section("DSM version (/etc.defaults/VERSION)", keyLines("/etc.defaults/VERSION", nullptr));
    std::string model;
    for (const char* k : {"upnpmodelname", "unique", "synobios", "support_ups"}) model += keyLines("/etc.defaults/synoinfo.conf", k);
    section("NAS model", model);
    section("DSM UPS settings (/etc/synoinfo.conf ups*, read-only)", keyLines("/etc/synoinfo.conf", "ups"));
    section("monitoring service", serviceReport(var, run));
    section("commands to the UPS", commandReport(var, run));
    // DSM 7.4 keeps no ups* keys in synoinfo.conf: its UPS settings are in /usr/syno/etc/ups.
    // Read-only; any line that mentions a password is masked.
    {
        std::string ups;
        auto names = listDir("/usr/syno/etc/ups");
        std::sort(names.begin(), names.end());
        for (auto& n : names) {
            std::string f = "/usr/syno/etc/ups/" + n;
            ups += pathInfo(f);
            if (access(f.c_str(), R_OK) != 0 || fileSize(f) > 64 * 1024) continue;
            std::stringstream ss(readTextFile(f));
            for (std::string l; std::getline(ss, l);) {
                std::string low = l;
                for (auto& c : low) c = (char)tolower((unsigned char)c);
                if (low.empty() || low[0] == '#') continue;
                if (low.find("pass") != std::string::npos || low.find("secret") != std::string::npos) l = l.substr(0, std::min(l.find_first_of(" =\t"), l.size())) + " ***";
                ups += "    " + l + "\n";
            }
        }
        section("DSM UPS configuration (/usr/syno/etc/ups, read-only, passwords masked)", ups);
    }
    section("DSM's NUT server", nutReport(var));
    section("settings.json", readTextFile(var + "/settings.json"));
    section("battery.json", readTextFile(var + "/battery.json"));
    section("state.json", readJsonFile(run + "/state.json").dump(1));
    section("nut.json", readJsonFile(run + "/nut.json").dump(1));
    section("tests.json", tail(readTextFile(var + "/tests.json"), 400 * 1024));
    section("events.json (end)", tail(readTextFile(var + "/events.json"), 200 * 1024));
    section("incidents.jsonl (end)", tail(readTextFile(var + "/history/incidents.jsonl"), 200 * 1024));
    std::string files;
    auto names = listDir(var + "/history/minutes");
    std::sort(names.begin(), names.end());
    for (auto& n : names) files += n + " " + std::to_string(fileSize(var + "/history/minutes/" + n)) + "\n";
    section("history files (" + std::to_string(names.size()) + ")", files);
    section("today's minutes", tail(readTextFile(minuteFile(var, time(nullptr))), 120 * 1024));
    section("DSM package log (upsinsight.log)", tail(readTextFile(var + "/upsinsight.log"), 100 * 1024));
    section("upsi.log", tail(readTextFile(var + "/upsi.log.1") + readTextFile(var + "/upsi.log"), 600 * 1024));
    std::string dbg;
    for (const char* f : {"/debug.log.3", "/debug.log.2", "/debug.log.1", "/debug.log"}) dbg += readTextFile(var + f);
    section("debug.log", tail(dbg, 4 * 1024 * 1024));

    // serial numbers: keep the last 4 characters
    std::set<std::string> serials;
    Json st = readJsonFile(run + "/state.json");
    serials.insert(st.get("ups").get("serial").str());
    for (const Json& v : readJsonFile(run + "/nut.json").get("vars").elems())
        if (v.get("name").str().find("serial") != std::string::npos) serials.insert(v.get("value").str());
    for (const std::string& sn : serials) {
        if (sn.size() < 5) continue;
        std::string mask = "***" + sn.substr(sn.size() - 4);
        for (size_t pos = 0; (pos = out.find(sn, pos)) != std::string::npos; pos += mask.size()) out.replace(pos, sn.size(), mask);
    }
    return out;
}

}  // namespace

int runCgi() {
    std::string var = kPkgVar, run, user;
#ifdef UPSI_DEV
    // development harness only (never compiled into the package)
    if (!envStr("UPSI_VAR").empty()) var = envStr("UPSI_VAR");
    if (!envStr("UPSI_RUN").empty()) run = envStr("UPSI_RUN");
    const bool devNoAuth = envStr("UPSI_DEV_NOAUTH") == "1";
#else
    const bool devNoAuth = false;
#endif
    if (run.empty()) run = apiRunDir(var);
    setLogFile(var + "/upsi.log");
    if (!devNoAuth) {
        user = dsmUser();
        if (user.empty()) { logLine("api", "refused: no DSM session"); fail(401, "not_logged_in"); return 0; }
        if (!isAdmin(user)) { logLine("api", "refused: " + user + " is not an administrator"); fail(403, "admin_required"); return 0; }
    }

    auto q = parseQuery(envStr("QUERY_STRING"));
    const std::string m = q["m"];
    const bool post = envStr("REQUEST_METHOD") == "POST";
    Json out = Json::object();
    out["ok"] = true;

    if (m == "state") {
        out["version"] = UPSI_PACKAGE_VERSION;
        out["beta"] = UPSI_BETA != 0;   // the interface offers the diagnostic file and debug log only then
        out["serviceRunning"] = daemonAlive(run);
        out["now"] = (long long)time(nullptr);
        out["settings"] = loadSettings(var + "/settings.json");
        out["state"] = readJsonFile(run + "/state.json");
        Json storage = Json::object();
        storage["historyBytes"] = dirBytes(var + "/history") + std::max(0LL, fileSize(var + "/events.json"));
        long long dbg = 0;
        for (const char* f : {"/debug.log", "/debug.log.1", "/debug.log.2", "/debug.log.3"}) dbg += std::max(0LL, fileSize(var + f));
        storage["debugBytes"] = dbg;
        out["storage"] = storage;
        reply(200, out);
        return 0;
    }
    if (m == "history") {   // minute history between from and to, merged into at most max points
        long long now = (long long)time(nullptr), to = atoll(q["to"].c_str()), from = atoll(q["from"].c_str());
        if (to <= 0 || to > now) to = now;
        if (from <= 0 || from >= to) from = to - 86400;
        if (to - from > 366LL * 86400) from = to - 366LL * 86400;
        int maxPts = atoi(q["max"].c_str());
        Json h = readMinutes(var, from, to, maxPts > 0 ? maxPts : 800, readJsonFile(run + "/recent.json"));
        out["from"] = from;
        out["to"] = to;
        out["columns"] = h.get("columns");
        out["bucketS"] = h.get("bucketS");
        out["points"] = h.get("points");
        for (const char* k : {"energyWh", "energyMinutes", "peakW"}) out[k] = h.get(k);
        reply(200, out);
        return 0;
    }
    if (m == "incidents") {
        long long now = (long long)time(nullptr), to = atoll(q["to"].c_str()), from = atoll(q["from"].c_str());
        if (to <= 0 || to > now) to = now;
        if (from <= 0 || from >= to) from = to - 30LL * 86400;
        out["incidents"] = readIncidents(var, from, to);
        out["open"] = readJsonFile(run + "/state.json").get("incidents").get("open");
        reply(200, out);
        return 0;
    }
    if (m == "diag" && UPSI_BETA) {   // beta builds only
        std::string text = diagnosticBundle(var, run);
        printf("Status: 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
               "Content-Disposition: attachment; filename=\"upsinsight-diagnostic.txt\"\r\n\r\n");
        fwrite(text.data(), 1, text.size(), stdout);
        logLine("api", "diagnostic bundle downloaded by " + (user.empty() ? std::string("?") : user));
        return 0;
    }
    if (m == "recent") { out["recent"] = fileOrEmpty(run + "/recent.json", Json::object()); reply(200, out); return 0; }
    if (m == "daily") {
        long long days = atoll(q["days"].c_str());
        if (days <= 0 || days > 3650) days = 365;
        out["columns"] = Json::parse(R"(["t","runtime100","soh","loadW","obSeconds","minV","maxV"])");
        out["rows"] = dailyRows(var, (long long)time(nullptr) - days * 86400);
        reply(200, out);
        return 0;
    }
    if (m == "tests") { out["tests"] = fileOrEmpty(var + "/tests.json", Json::array()); reply(200, out); return 0; }
    if (m == "nut") { out["nut"] = fileOrEmpty(run + "/nut.json", Json::object()); reply(200, out); return 0; }
    if (m == "events") { out["events"] = fileOrEmpty(var + "/events.json", Json::array()); reply(200, out); return 0; }
    if (m == "log") {
        std::string text = readTextFile(var + "/upsi.log.1") + readTextFile(var + "/upsi.log");
        if (text.size() > 300 * 1024) text = text.substr(text.size() - 300 * 1024);
        out["serviceRunning"] = daemonAlive(run);
        out["log"] = text;
        reply(200, out);
        return 0;
    }

    // Everything below changes something.
    if (!post) { fail(405, "post_required"); return 0; }
    Json body;
    {
        std::string raw = readBody();
        bool parsed = false;
        body = raw.empty() ? Json::object() : Json::parse(raw, &parsed);
        if (!raw.empty() && !parsed) { fail(400, "bad_json"); return 0; }
    }
    if (m == "clientlog") { logLine("ui", body.get("message").str().substr(0, 2000)); reply(200, out); return 0; }
    logLine("api", "call " + m + " by " + (user.empty() ? "?" : user));

    Json req = Json::object();
    if (m == "settings") {
        Json clean = sanitizeSettings(body);
        if (!writeFileAtomic(var + "/settings.json", clean.dump(2) + "\n", 0644)) { fail(500, "cannot_save"); return 0; }
        req["cmd"] = "reload";
        Json res = request(run, req, 20);
        out["settings"] = clean;
        out["applied"] = res.get("ok").b();
        reply(200, out);
        return 0;
    }
    if (m == "refresh") { req["cmd"] = "refresh"; reply(200, request(run, req, 20)); return 0; }
    if (m == "test") {
        std::string kind = body.get("kind").str();
        if (kind != "quick" && kind != "deep" && kind != "unplug") { fail(400, "bad_kind"); return 0; }
        req["cmd"] = "test";
        req["kind"] = kind;
        double floor = body.get("floor").num(0);
        if (floor) req["floor"] = std::max(40.0, std::min(90.0, floor));
        reply(200, request(run, req, 30));
        return 0;
    }
    if (m == "stoptest") { req["cmd"] = "stoptest"; reply(200, request(run, req, 30)); return 0; }
    if (m == "beeper") {
        req["cmd"] = "beeper";
        req["command"] = body.get("command").str();
        reply(200, request(run, req, 30));
        return 0;
    }
    if (m == "newbattery") {
        std::string date = body.get("date").str();
        if (parseDate(date) <= 0) { fail(400, "bad_date"); return 0; }
        // the profile's install date follows
        Json s = loadSettings(var + "/settings.json");
        s["profile"]["installed"] = date.substr(0, 7);
        writeFileAtomic(var + "/settings.json", sanitizeSettings(s).dump(2) + "\n", 0644);
        req["cmd"] = "newbattery";
        req["date"] = date;
        req["setUps"] = body.get("setUps").b();
        reply(200, request(run, req, 30));
        return 0;
    }
    fail(404, "unknown_method");
    return 0;
}

}  // namespace upsi
