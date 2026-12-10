#include "nut.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <sstream>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace upsi {

namespace {

long long nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

bool waitFd(int fd, short events, int timeoutMs) {
    struct pollfd p = {fd, events, 0};
    int r;
    do { r = poll(&p, 1, timeoutMs); } while (r < 0 && errno == EINTR);
    return r > 0;
}

bool writeAll(int fd, const std::string& s, int timeoutMs) {
    size_t off = 0;
    while (off < s.size()) {
        if (!waitFd(fd, POLLOUT, timeoutMs)) return false;
        ssize_t n = send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
        if (n < 0) { if (errno == EINTR || errno == EAGAIN) continue; return false; }
        off += (size_t)n;
    }
    return true;
}

// Reads one line from fd, buffering the rest. False on timeout, EOF or error.
bool readLineFd(int fd, std::string& buf, std::string& line, long long deadline) {
    for (;;) {
        size_t nl = buf.find('\n');
        if (nl != std::string::npos) {
            line = buf.substr(0, nl);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            buf.erase(0, nl + 1);
            return true;
        }
        if (buf.size() > 64 * 1024) return false;
        long long left = deadline - nowMs();
        if (left <= 0 || !waitFd(fd, POLLIN, (int)left)) return false;
        char tmp[4096];
        ssize_t n = recv(fd, tmp, sizeof tmp, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return false;
        buf.append(tmp, (size_t)n);
    }
}

bool safeToken(const std::string& s) {
    return !s.empty() && s.size() <= 128 &&
           std::all_of(s.begin(), s.end(), [](char c) { return isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_' || c == '@' || c == ':'; });
}

}  // namespace

NutClient::~NutClient() { close(); }

void NutClient::close() {
    if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    buf_.clear();
}

bool NutClient::connect(const std::string& host, int port, int timeoutMs) {
    close();
    struct addrinfo hints, *res = nullptr;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    std::string ps = std::to_string(port);
    int rc = getaddrinfo(host.c_str(), ps.c_str(), &hints, &res);
    if (rc != 0 || !res) { err_ = "cannot resolve " + host; return false; }
    for (auto* ai = res; ai; ai = ai->ai_next) {
        int fd = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, ai->ai_protocol);
        if (fd < 0) continue;
        if (::connect(fd, ai->ai_addr, ai->ai_addrlen) == 0 || (errno == EINPROGRESS && waitFd(fd, POLLOUT, timeoutMs))) {
            int soerr = 0;
            socklen_t sl = sizeof soerr;
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
            if (soerr == 0) { fd_ = fd; break; }
            errno = soerr;
        }
        err_ = std::string("connect ") + host + ":" + ps + ": " + strerror(errno);
        ::close(fd);
    }
    freeaddrinfo(res);
    if (fd_ < 0 && err_.empty()) err_ = "cannot connect";
    return fd_ >= 0;
}

bool NutClient::sendLine(const std::string& line) {
    if (fd_ < 0) return false;
    if (!writeAll(fd_, line + "\n", 3000)) { err_ = "write failed"; close(); return false; }
    return true;
}

bool NutClient::readLine(std::string& line) {
    if (fd_ < 0) return false;
    if (!readLineFd(fd_, buf_, line, nowMs() + 5000)) { err_ = "no answer from upsd"; close(); return false; }
    return true;
}

std::vector<std::string> NutClient::words(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && line[i] == ' ') i++;
        if (i >= line.size()) break;
        std::string w;
        if (line[i] == '"') {
            i++;
            while (i < line.size() && line[i] != '"') {
                if (line[i] == '\\' && i + 1 < line.size()) i++;
                w += line[i++];
            }
            i++;
        } else {
            while (i < line.size() && line[i] != ' ') w += line[i++];
        }
        out.push_back(w);
    }
    return out;
}

// LIST <what>: BEGIN LIST <what> / rows / END LIST <what>
bool NutClient::list(const std::string& what, std::vector<std::vector<std::string>>& rows) {
    rows.clear();
    if (!sendLine("LIST " + what)) return false;
    std::string line;
    if (!readLine(line)) return false;
    if (line.compare(0, 3, "ERR") == 0) { err_ = line; return false; }
    if (line != "BEGIN LIST " + what) { err_ = "unexpected: " + line.substr(0, 80); close(); return false; }
    for (int n = 0; n < 5000; n++) {
        if (!readLine(line)) return false;
        if (line == "END LIST " + what) return true;
        rows.push_back(words(line));
    }
    close();
    return false;
}

bool NutClient::single(const std::string& query, std::vector<std::string>& reply) {
    if (!sendLine(query)) return false;
    std::string line;
    if (!readLine(line)) return false;
    if (line.compare(0, 3, "ERR") == 0) { err_ = line; return false; }
    reply = words(line);
    return true;
}

std::vector<std::string> NutClient::listUps() {
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> out;
    if (list("UPS", rows))
        for (auto& r : rows) if (r.size() >= 2 && r[0] == "UPS") out.push_back(r[1]);
    return out;
}

bool NutClient::listVar(const std::string& ups, VarMap& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !list("VAR " + ups, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 4 && r[0] == "VAR") out[r[2]] = r[3];
    return true;
}

bool NutClient::listRw(const std::string& ups, VarMap& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !list("RW " + ups, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 4 && r[0] == "RW") out[r[2]] = r[3];
    return true;
}

bool NutClient::listCmd(const std::string& ups, std::vector<std::string>& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !list("CMD " + ups, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 3 && r[0] == "CMD") out.push_back(r[2]);
    return true;
}

bool NutClient::listClients(const std::string& ups, std::vector<std::string>& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !list("CLIENT " + ups, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 3 && r[0] == "CLIENT") out.push_back(r[2]);
    return true;
}

bool NutClient::listEnum(const std::string& ups, const std::string& var, std::vector<std::string>& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !safeToken(var) || !list("ENUM " + ups + " " + var, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 4 && r[0] == "ENUM") out.push_back(r[3]);
    return true;
}

bool NutClient::listRange(const std::string& ups, const std::string& var, std::vector<std::pair<std::string, std::string>>& out) {
    std::vector<std::vector<std::string>> rows;
    if (!safeToken(ups) || !safeToken(var) || !list("RANGE " + ups + " " + var, rows)) return false;
    out.clear();
    for (auto& r : rows) if (r.size() >= 5 && r[0] == "RANGE") out.emplace_back(r[3], r[4]);
    return true;
}

std::string NutClient::getDesc(const std::string& ups, const std::string& var) {
    std::vector<std::string> r;
    if (!safeToken(ups) || !safeToken(var) || !single("GET DESC " + ups + " " + var, r)) return "";
    return r.size() >= 4 && r[0] == "DESC" ? r[3] : "";
}

std::string NutClient::getCmdDesc(const std::string& ups, const std::string& cmd) {
    std::vector<std::string> r;
    if (!safeToken(ups) || !safeToken(cmd) || !single("GET CMDDESC " + ups + " " + cmd, r)) return "";
    return r.size() >= 4 && r[0] == "CMDDESC" ? r[3] : "";
}

std::string NutClient::getType(const std::string& ups, const std::string& var) {
    std::vector<std::string> r;
    if (!safeToken(ups) || !safeToken(var) || !single("GET TYPE " + ups + " " + var, r)) return "";
    std::string t;
    for (size_t i = 3; i < r.size(); i++) t += (i > 3 ? " " : "") + r[i];
    return t;
}

std::string NutClient::serverVersion() {
    if (!sendLine("VER")) return "";
    std::string line;
    if (!readLine(line) || line.compare(0, 3, "ERR") == 0) return "";
    return line;
}

// ---------------------------------------------------------------- driver socket

bool commandAllowed(const std::string& cmd) {
    static const char* ok[] = {"test.battery.start.quick", "test.battery.start.deep", "test.battery.stop",
                               "beeper.mute", "beeper.disable", "beeper.enable", "beeper.toggle"};
    for (const char* c : ok) if (cmd == c) return true;
    return false;
}

bool setAllowed(const std::string& var, const std::string& value) {
    // After a battery swap: the replacement date the UPS keeps (APC: APCBattReplaceDate).
    if (var != "battery.date") return false;
    if (value.size() < 8 || value.size() > 10) return false;
    return std::all_of(value.begin(), value.end(), [](char c) { return isdigit((unsigned char)c) || c == '/' || c == '-'; });
}

std::vector<std::string> defaultDriverDirs() {
    // DSM's statepath is not documented: try the usual NUT locations (to verify on the NAS).
    return {"/run/ups", "/var/run/ups", "/run/nut", "/var/run/nut", "/var/state/ups", "/tmp/ups"};
}

std::string procNetUnixSocket(const std::string& ups);

static std::string findDriverSocket(const std::vector<std::string>& dirs, const std::string& ups) {
    const std::string suffix = "-" + ups;
    for (auto& d : dirs) {
        DIR* dp = opendir(d.c_str());
        if (!dp) continue;
        std::string found;
        while (dirent* e = readdir(dp)) {
            std::string n = e->d_name;
            if (n.size() <= suffix.size() || n.compare(n.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
            struct stat st;
            std::string p = d + "/" + n;
            if (lstat(p.c_str(), &st) == 0 && S_ISSOCK(st.st_mode)) { found = p; break; }
        }
        closedir(dp);
        if (!found.empty()) return found;
    }
    return procNetUnixSocket(ups);
}

// Where the folders above do not have it (DSM 7.4.1 keeps only ups.info and ups_drv.* in
// /tmp/ups), the kernel's list of Unix sockets tells where the driver listens: readable by all,
// it needs no privilege. An abstract socket shows as "@name".
std::string procNetUnixSocket(const std::string& ups) {
    std::ifstream f("/proc/net/unix");
    const std::string suffix = "-" + ups;
    std::string line;
    std::getline(f, line);   // header
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string num, ref, proto, flags, type, st, inode, path;
        if (!(ss >> num >> ref >> proto >> flags >> type >> st >> inode >> path)) continue;
        if (flags != "00010000") continue;   // __SO_ACCEPTCON: the listening socket
        std::string base = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
        if (!base.empty() && base[0] == '@') base.erase(0, 1);
        if (base.size() > suffix.size() && base.compare(base.size() - suffix.size(), suffix.size(), suffix) == 0) return path;
    }
    return "";
}

// Connects to a Unix socket path, or to an abstract one written "@name".
static int connectUnix(const std::string& path, std::string& result) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) { result = strerror(errno); return -1; }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    bool abstract = !path.empty() && path[0] == '@';
    std::string name = abstract ? path.substr(1) : path;
    if (name.size() + (abstract ? 1 : 0) >= sizeof sa.sun_path) { ::close(fd); result = "socket path too long"; return -1; }
    memcpy(sa.sun_path + (abstract ? 1 : 0), name.data(), name.size());
    socklen_t len = abstract ? (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + name.size()) : (socklen_t)sizeof sa;
    if (::connect(fd, (struct sockaddr*)&sa, len) != 0) {
        result = std::string("connect ") + path + ": " + strerror(errno);
        ::close(fd);
        return -1;
    }
    return fd;
}

bool driverCommand(const std::vector<std::string>& dirs, const std::string& ups, const std::string& line, std::string& result) {
    if (!safeToken(ups)) { result = "bad ups name"; return false; }
    std::string path = findDriverSocket(dirs, ups);
    if (path.empty()) { result = "driver socket not found"; return false; }
    int fd = connectUnix(path, result);
    if (fd < 0) return false;
    // NUT >= 2.8.0 answers "TRACKING <id> <status>" (0 = handled). Older drivers do not
    // know TRACKING: a PING/PONG round trip then only tells that the line was read.
    std::string id = std::to_string((long)getpid()) + "-" + std::to_string(nowMs() % 1000000);
    std::string buf, reply;
    bool ok = writeAll(fd, "NOBROADCAST\n" + line + " TRACKING " + id + "\nPING\n", 3000);
    bool pong = false;
    long long deadline = nowMs() + 8000;
    while (ok && readLineFd(fd, buf, reply, deadline)) {
        if (reply.compare(0, 9 + id.size(), "TRACKING " + id) == 0) {
            std::string st = reply.substr(9 + id.size());
            while (!st.empty() && st[0] == ' ') st.erase(0, 1);
            ::close(fd);
            static const char* names[] = {"handled", "unknown", "invalid argument", "failed", "conversion failed"};
            int s = atoi(st.c_str());
            result = s >= 0 && s <= 4 ? names[s] : "status " + st;
            return s == 0;
        }
        if (reply == "PONG") {
            pong = true;
            deadline = std::min(deadline, nowMs() + 3000);   // a TRACKING reply may still follow
        }
    }
    ::close(fd);
    if (pong) { result = "sent (driver without TRACKING)"; return true; }
    result = ok ? "no answer from the driver" : "write failed";
    return false;
}

// Can this process reach the driver's socket? Sends only PING, which changes nothing.
bool driverPing(const std::vector<std::string>& dirs, const std::string& ups, std::string& result) {
    if (!safeToken(ups)) { result = "bad ups name"; return false; }
    std::string path = findDriverSocket(dirs, ups);
    if (path.empty()) { result = "driver socket not found"; return false; }
    int fd = connectUnix(path, result);
    if (fd < 0) return false;
    std::string buf, reply;
    long long deadline = nowMs() + 5000;
    bool ok = writeAll(fd, "PING\n", 3000);
    while (ok && readLineFd(fd, buf, reply, deadline))
        if (reply == "PONG") { ::close(fd); result = path; return true; }
    ::close(fd);
    result = path + ": no PONG";
    return false;
}

}  // namespace upsi
