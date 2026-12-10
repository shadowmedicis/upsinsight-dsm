// UPS Insight for DSM: settings, battery model, monitoring daemon, web API.
#pragma once
#include "json.h"
#include "nut.h"

#include <ctime>
#include <string>
#include <vector>

#ifndef UPSI_PACKAGE_VERSION
#define UPSI_PACKAGE_VERSION "0.1.0"
#endif
// Beta builds add the diagnostic file and the detailed debug log; stable builds have neither.
#ifndef UPSI_BETA
#define UPSI_BETA 1
#endif

namespace upsi {

// util.cpp
bool writeFileAtomic(const std::string& file, const std::string& content, int mode = 0644);
std::string readTextFile(const std::string& file, bool* ok = nullptr);
Json readJsonFile(const std::string& file);
// Service log, <var>/upsi.log (rotated to upsi.log.1 at 512 KB). Never receives passwords.
void setLogFile(const std::string& file);
void logLine(const char* who, const std::string& message);
// Detailed debug log for the beta, <var>/debug.log, rotated at 2 MB into debug.log.1–.3.
// Off when the file name is empty (setting history.debug).
void setDebugFile(const std::string& file);
bool debugOn();
void debugLine(const char* who, const std::string& message);
std::vector<std::string> listDir(const std::string& dir);   // names, without . entries
long long fileSize(const std::string& file);                // -1 if missing
// Runtime folder (state, requests). /run/upsinsight when the service runs as DSM's systemd unit
// (started as root); <var>/run when the package started it under its own account, which
// cannot create folders in /run. The web API follows the one whose daemon is alive.
std::string daemonRunDir(const std::string& var);
std::string apiRunDir(const std::string& var);
bool daemonAlive(const std::string& run);
std::string envStr(const char* k);
double toNum(const std::string& s, double def = -1);   // NUT values are text
std::string isoLocal(time_t t);

// settings.cpp
Json defaultSettings();
Json loadSettings(const std::string& file);      // defaults merged with the file
Json sanitizeSettings(const Json& candidate);    // keep known keys, clamp values

// model.cpp: estimates. Everything here is computed by UPS Insight, never reported by the UPS.
struct Chemistry {
    const char* key;
    double lifeMin, lifeMax;   // years at 20–25 °C
    double peukert;            // Peukert exponent
    double usable;             // fraction of the C20 energy a UPS delivers before cut-off
    double blockCutoff;        // volts per 12 V block under load at cut-off
};
const Chemistry& chemistry(const std::string& key);
double packWh(const Json& profile);
double packVolts(const Json& profile);
// Runtime (minutes) a new pack would give at loadW, from Peukert's law at the C20 rating.
double modelRuntimeMin(const Json& profile, double loadW);
// Runtime scaled to a 100 W load (minutes), to compare days with different loads.
double runtimeAt100W(const Json& profile, double runtimeMin, double loadW);
// Expected service life (years) at the room temperature of the profile (halves per 8 °C above 25 °C).
double lifeAtTemp(const Json& profile);
// Months since a date given as "YYYY-MM", "YYYY/MM/DD", "MM/DD/YY" or "YYYY-MM-DD"; -1 if unknown.
long monthsSince(const std::string& date, time_t now);
time_t parseDate(const std::string& date);
// Least-squares line through (t, v); returns false with fewer than 2 points.
bool fitLine(const std::vector<std::pair<double, double>>& pts, double& slope, double& intercept);
// Health block and advice of the state file.
Json computeHealth(const Json& profile, const Json& derived, const Json& battery, const Json& tests,
                   const std::vector<std::pair<double, double>>& dailyRuntime100, const Json& synology, time_t now);
Json computeAdvice(const Json& profile, const Json& derived, const Json& health, const Json& synology);

// history.cpp: per-minute history (one file per day) and power incidents, kept for the
// number of days chosen in the settings (history.days, 1–365).
//   <var>/history/minutes/YYYY-MM-DD.csv   one row per minute, see kMinuteColumns
//   <var>/history/incidents.jsonl          one closed incident per line
//   <var>/history/daily.csv                one row per day, kept for good (battery trends)
extern const char* const kMinuteColumns[];
extern const int kMinuteColumnCount;
std::string minuteFile(const std::string& var, long long t);
// Minute rows between from and to, merged into at most maxPoints buckets; recent is the
// daemon's recent.json (rows not yet written to disk).
Json readMinutes(const std::string& var, long long from, long long to, int maxPoints, const Json& recent = Json());
Json readIncidents(const std::string& var, long long from, long long to);
// Deletes minute files and incidents older than days; returns the number of files removed.
int pruneHistory(const std::string& var, int days, time_t now);
long long dirBytes(const std::string& dir);

// util.cpp: runs a program without a shell (10 s at most) and returns its output.
std::string capture(const std::vector<std::string>& argv, bool withExit = true, int* exitCode = nullptr);

// daemon.cpp
int runDaemon(const std::string& varDir, bool once);
bool packageActive();
// upsi cmd: diagnostic probe and manual commands (see daemon.cpp).
int runCmdTool(int argc, char** argv);
int runRootCmd(int argc, char** argv);   // rootcmd.cpp: upsi root [--watch], run by the DSM Task Scheduler task

// cgi.cpp
int runCgi();

// dump.cpp
int runDump(const std::string& host, int port, const std::string& ups);

}  // namespace upsi
