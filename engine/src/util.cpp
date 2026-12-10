// File, log and number helpers (same as CrystalDiskInfo for DSM).
#include "app.h"

#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <csignal>
#include <sys/wait.h>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace upsi {

std::string envStr(const char* k) { const char* v = getenv(k); return v ? v : ""; }

double toNum(const std::string& s, double def) {
    if (s.empty()) return def;
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    return end == s.c_str() ? def : v;
}

std::string isoLocal(time_t t) {
    struct tm tm;
    localtime_r(&t, &tm);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tm);
    return b;
}

std::string readTextFile(const std::string& file, bool* ok) {
    std::ifstream f(file, std::ios::binary);
    if (ok) *ok = (bool)f;
    if (!f) return "";
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

Json readJsonFile(const std::string& file) {
    bool ok = false;
    std::string text = readTextFile(file, &ok);
    if (!ok || text.size() > 8 * 1024 * 1024) return Json();
    bool parsed = false;
    Json j = Json::parse(text, &parsed);
    return parsed ? j : Json();
}

bool writeFileAtomic(const std::string& file, const std::string& content, int mode) {
    std::string tmp = file + ".tmp." + std::to_string((long)getpid());
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, mode);
    if (fd < 0) return false;
    size_t off = 0;
    while (off < content.size()) {
        ssize_t n = ::write(fd, content.data() + off, content.size() - off);
        if (n < 0) { if (errno == EINTR) continue; ::close(fd); ::unlink(tmp.c_str()); return false; }
        off += (size_t)n;
    }
    ::fchmod(fd, (mode_t)mode);
    ::close(fd);
    if (::rename(tmp.c_str(), file.c_str()) != 0) { ::unlink(tmp.c_str()); return false; }
    return true;
}

static std::string g_logFile;

void setLogFile(const std::string& file) { g_logFile = file; }

void logLine(const char* who, const std::string& message) {
    if (g_logFile.empty()) return;
    struct stat st;
    if (stat(g_logFile.c_str(), &st) == 0 && st.st_size > 512 * 1024) rename(g_logFile.c_str(), (g_logFile + ".1").c_str());
    int fd = open(g_logFile.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return;
    std::string line = isoLocal(time(nullptr)) + " [" + who + " " + std::to_string((long)getpid()) + " uid=" + std::to_string((long)geteuid()) + "] ";
    for (char c : message) line += ((unsigned char)c < 0x20 || c == 0x7f) ? ' ' : c;
    if (line.size() > 4000) line.resize(4000);
    line += "\n";
    if (write(fd, line.data(), line.size()) < 0) {}
    close(fd);
}

static std::string g_debugFile;

void setDebugFile(const std::string& file) { g_debugFile = file; }
bool debugOn() { return !g_debugFile.empty(); }

void debugLine(const char* who, const std::string& message) {
    if (g_debugFile.empty()) return;
    struct stat st;
    if (stat(g_debugFile.c_str(), &st) == 0 && st.st_size > 2 * 1024 * 1024) {
        for (int i = 2; i >= 1; i--) rename((g_debugFile + "." + std::to_string(i)).c_str(), (g_debugFile + "." + std::to_string(i + 1)).c_str());
        rename(g_debugFile.c_str(), (g_debugFile + ".1").c_str());
    }
    int fd = open(g_debugFile.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    char ms[24];
    snprintf(ms, sizeof ms, ".%03ld", ts.tv_nsec / 1000000);
    std::string line = isoLocal(ts.tv_sec) + ms + " [" + who + "] ";
    for (char c : message) line += ((unsigned char)c < 0x20 || c == 0x7f) ? ' ' : c;
    if (line.size() > 8000) line.resize(8000);
    line += "\n";
    if (write(fd, line.data(), line.size()) < 0) {}
    close(fd);
}

std::vector<std::string> listDir(const std::string& dir) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name);
    closedir(d);
    return out;
}

std::string daemonRunDir(const std::string& var) {
    const char* sys = "/run/upsinsight";
    if (geteuid() == 0 || access(sys, W_OK | X_OK) == 0) return sys;
    return var + "/run";
}

bool daemonAlive(const std::string& run) {
    long pid = atol(readTextFile(run + "/daemon.pid").c_str());
    if (pid <= 1) return false;
    return kill((pid_t)pid, 0) == 0 || errno == EPERM;
}

std::string apiRunDir(const std::string& var) {
    const std::string sys = "/run/upsinsight", own = var + "/run";
    if (daemonAlive(sys)) return sys;
    if (daemonAlive(own)) return own;
    struct stat st;
    return stat(sys.c_str(), &st) == 0 ? sys : own;
}

long long fileSize(const std::string& file) {
    struct stat st;
    return stat(file.c_str(), &st) == 0 ? (long long)st.st_size : -1;
}

// Runs a program (no shell), returns what it printed; ends it after 10 s.
std::string capture(const std::vector<std::string>& argv, bool withExit, int* exitCode) {
    if (argv.empty() || access(argv[0].c_str(), X_OK) != 0) { if (exitCode) *exitCode = 127; return "(" + (argv.empty() ? std::string("?") : argv[0]) + " not found)\n"; }
    int fds[2];
    if (pipe(fds) != 0) return "(pipe failed)\n";
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return "(fork failed)\n"; }
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) dup2(devnull, 0);
        alarm(10);
        std::vector<char*> c;
        for (auto& a : argv) c.push_back(const_cast<char*>(a.c_str()));
        c.push_back(nullptr);
        execv(c[0], c.data());
        _exit(127);
    }
    close(fds[1]);
    std::string out;
    char buf[4096];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 && out.size() < 65536) out.append(buf, (size_t)n);
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (exitCode) *exitCode = code;
    if (withExit) out += "(exit " + std::to_string(code) + ")\n";
    return out;
}

}  // namespace upsi
