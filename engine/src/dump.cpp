// upsi dump: everything that can be learnt about the UPS, as text, for bug reports and test fixtures.
//
// DSM's NUT driver (usbhid-ups) holds the USB interface, so the UPS is read through NUT,
// whose subdrivers (apc-hid, cps-hid, mge-hid, ...) carry the reverse-engineered HID usage
// tables of each vendor. On top of the values, NUT gives each variable's description,
// type, enum and range, and each command's description. The kernel adds the USB identity
// and, when the kernel's HID driver still has the device, the raw HID report descriptor.
#include "app.h"

#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace upsi {

namespace {

std::string sysRead(const std::string& p) {
    std::string s = readTextFile(p);
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
    return s;
}

std::string hex(const std::string& bin) {
    std::string out;
    char b[4];
    for (size_t i = 0; i < bin.size(); i++) {
        snprintf(b, sizeof b, "%02x", (unsigned char)bin[i]);
        out += b;
        out += (i % 32 == 31) ? "\n    " : " ";
    }
    return out;
}

// USB devices that look like a UPS: HID power device class, or a known UPS vendor.
void usbSection() {
    static const char* vendors[] = {"051d" /*APC*/, "0764" /*CyberPower*/, "0463" /*Eaton/MGE*/, "09ae" /*Tripp Lite*/,
                                    "06da" /*Phoenixtec*/, "0665" /*Cypress-based*/, "0001" /*Fiskars/Powercom*/, "0d9f" /*Powercom*/,
                                    "10af" /*Liebert*/, "2b2d", "ffff", "047c" /*Dell*/, "03f0" /*HP*/, "050d" /*Belkin*/};
    printf("\n== USB (sysfs)\n");
    DIR* d = opendir("/sys/bus/usb/devices");
    if (!d) { printf("  (no /sys/bus/usb)\n"); return; }
    while (dirent* e = readdir(d)) {
        std::string base = std::string("/sys/bus/usb/devices/") + e->d_name;
        std::string vid = sysRead(base + "/idVendor");
        if (vid.empty()) continue;
        bool ups = false;
        for (const char* v : vendors) if (vid == v) ups = true;
        // interface class 03 (HID) on a device whose product mentions UPS
        std::string prod = sysRead(base + "/product");
        if (prod.find("UPS") != std::string::npos || prod.find("ups") != std::string::npos) ups = true;
        if (!ups) continue;
        printf("  %s  %s:%s  \"%s\" \"%s\"  serial \"%s\"  bcdDevice %s  speed %s Mb/s\n", e->d_name, vid.c_str(),
               sysRead(base + "/idProduct").c_str(), sysRead(base + "/manufacturer").c_str(), prod.c_str(),
               sysRead(base + "/serial").c_str(), sysRead(base + "/bcdDevice").c_str(), sysRead(base + "/speed").c_str());
        std::string desc = readTextFile(base + "/descriptors");
        if (!desc.empty()) printf("    descriptors (device + configuration):\n    %s\n", hex(desc).c_str());
    }
    closedir(d);
    // Raw HID report descriptors: present only for devices bound to the kernel's HID driver.
    DIR* h = opendir("/sys/bus/hid/devices");
    if (h) {
        while (dirent* e = readdir(h)) {
            if (e->d_name[0] == '.') continue;
            std::string rd = readTextFile(std::string("/sys/bus/hid/devices/") + e->d_name + "/report_descriptor");
            if (!rd.empty()) printf("  HID %s report descriptor (%zu bytes):\n    %s\n", e->d_name, rd.size(), hex(rd).c_str());
        }
        closedir(h);
    }
}

}  // namespace

int runDump(const std::string& host, int port, const std::string& wanted) {
    printf("UPS Insight %s — UPS dump, %s\n", UPSI_PACKAGE_VERSION, isoLocal(time(nullptr)).c_str());
    NutClient c;
    if (!c.connect(host, port)) {
        printf("cannot reach upsd at %s:%d: %s\n", host.c_str(), port, c.error().c_str());
    } else {
        printf("server: %s\n", c.serverVersion().c_str());
        auto all = c.listUps();
        printf("UPS on this server:");
        for (auto& u : all) printf(" %s", u.c_str());
        printf("\n");
        for (auto& ups : all) {
            if (!wanted.empty() && ups != wanted) continue;
            VarMap v, rw;
            c.listVar(ups, v);
            c.listRw(ups, rw);
            printf("\n== %s: variables (%zu)\n", ups.c_str(), v.size());
            for (auto& kv : v) printf("  %-32s %-28s %s\n", kv.first.c_str(), ("\"" + kv.second + "\"").c_str(), c.getDesc(ups, kv.first).c_str());
            printf("\n== %s: writable (%zu)\n", ups.c_str(), rw.size());
            for (auto& kv : rw) {
                printf("  %-32s %-28s type %s", kv.first.c_str(), ("\"" + kv.second + "\"").c_str(), c.getType(ups, kv.first).c_str());
                std::vector<std::string> en;
                std::vector<std::pair<std::string, std::string>> rg;
                if (c.listEnum(ups, kv.first, en) && !en.empty()) { printf("  enum"); for (auto& x : en) printf(" \"%s\"", x.c_str()); }
                if (c.listRange(ups, kv.first, rg) && !rg.empty()) { printf("  range"); for (auto& x : rg) printf(" %s..%s", x.first.c_str(), x.second.c_str()); }
                printf("\n");
            }
            std::vector<std::string> cmds, cl;
            c.listCmd(ups, cmds);
            printf("\n== %s: commands (%zu)\n", ups.c_str(), cmds.size());
            for (auto& x : cmds) printf("  %-32s %s%s\n", x.c_str(), c.getCmdDesc(ups, x).c_str(), commandAllowed(x) ? "   [used by UPS Insight]" : "");
            if (c.listClients(ups, cl)) {
                printf("\n== %s: clients (%zu)\n", ups.c_str(), cl.size());
                for (auto& x : cl) printf("  %s\n", x.c_str());
            }
        }
    }
    usbSection();
    printf("\n== driver sockets\n");
    for (auto& d : defaultDriverDirs()) {
        DIR* dp = opendir(d.c_str());
        if (!dp) continue;
        while (dirent* e = readdir(dp)) {
            struct stat st;
            std::string p = d + "/" + e->d_name;
            if (lstat(p.c_str(), &st) == 0 && S_ISSOCK(st.st_mode))
                printf("  %s  uid %u gid %u mode %o\n", p.c_str(), st.st_uid, st.st_gid, st.st_mode & 07777);
        }
        closedir(dp);
    }
    printf("\n== DSM UPS settings (/etc/synoinfo.conf, ups*)\n");
    std::ifstream f("/etc/synoinfo.conf");
    for (std::string l; std::getline(f, l);) if (l.compare(0, 3, "ups") == 0) printf("  %s\n", l.c_str());
    for (const char* p : {"/usr/syno/etc/ups/ups.conf", "/usr/syno/etc/ups/upsd.conf", "/usr/syno/etc/ups/upsmon.conf"}) {
        std::ifstream g(p);
        if (!g) continue;
        printf("\n== %s (passwords removed)\n", p);
        for (std::string l; std::getline(g, l);) {
            if (l.empty() || l[0] == '#') continue;
            std::string low = l;
            for (auto& ch : low) ch = (char)tolower((unsigned char)ch);
            if (low.find("password") != std::string::npos || low.find("monitor") != std::string::npos) l = l.substr(0, l.find_first_of(" =\t")) + " ***";
            printf("  %s\n", l.c_str());
        }
    }
    return 0;
}

}  // namespace upsi
