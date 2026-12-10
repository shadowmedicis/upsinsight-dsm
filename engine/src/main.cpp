// upsi — UPS Insight for Synology DSM.
//   upsi daemon --var DIR [--once]          monitoring service (systemd unit pkg-upsinsight-monitor.service)
//   upsi dump [--host H] [--port P] [--ups NAME]   everything NUT and the kernel know about the UPS
//   upsi cgi                                web API (called by DSM's web server as api.cgi)
//   upsi version
#include "app.h"


#include <cstdio>
#include <cstring>

using namespace upsi;

static int usage() {
    fprintf(stderr,
            "UPS Insight for DSM %s\n"
            "usage: upsi daemon --var DIR [--once]\n"
            "       upsi dump [--host HOST] [--port PORT] [--ups NAME]\n"
            "       upsi cgi\n"
            "       upsi cmd INSTCMD|SET|probe|dsmups ...   (diagnostic)\n"
            "       upsi root                                  (as root: DSM Task Scheduler task)\n"
            "       upsi version\n",
            UPSI_PACKAGE_VERSION);
    return 2;
}

int main(int argc, char** argv) {
    // DSM runs api.cgi (a copy of this binary) with CGI variables set.
    std::string self = argv[0] ? argv[0] : "";
    if (self.size() >= 4 && self.compare(self.size() - 4, 4, ".cgi") == 0) return runCgi();
    if (argc < 2) return usage();
    if (std::string(argv[1]) == "cmd") return runCmdTool(argc - 1, argv + 1);
    if (std::string(argv[1]) == "root") return runRootCmd(argc - 1, argv + 1);
    std::string cmd = argv[1], var, host = "127.0.0.1", ups;
    int port = 3493;
    bool once = false;
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--var" && i + 1 < argc) var = argv[++i];
        else if (a == "--host" && i + 1 < argc) host = argv[++i];
        else if (a == "--port" && i + 1 < argc) port = atoi(argv[++i]);
        else if (a == "--ups" && i + 1 < argc) ups = argv[++i];
        else if (a == "--once") once = true;
        else return usage();
    }
    if (cmd == "version") { printf("%s\n", UPSI_PACKAGE_VERSION); return 0; }
    if (cmd == "cgi") return runCgi();
    if (cmd == "daemon") return var.empty() ? usage() : runDaemon(var, once);
    if (cmd == "dump") return runDump(host, port, ups);
    return usage();
}
