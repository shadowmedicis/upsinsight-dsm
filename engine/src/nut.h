// NUT clients.
//   NutClient     network protocol of upsd (TCP 3493). Read-only use: LIST/GET need no login.
//   driverCommand the driver's own Unix socket (<statepath>/<driver>-<ups>), which accepts
//                 INSTCMD and SET without a upsd account. Used only by the privileged helper.
// Protocol references: NUT docs/net-protocol.txt and drivers/dstate.c (NUT 2.8.2).
#pragma once
#include <map>
#include <string>
#include <vector>

namespace upsi {

using VarMap = std::map<std::string, std::string>;

class NutClient {
public:
    NutClient() = default;
    ~NutClient();
    NutClient(const NutClient&) = delete;
    NutClient& operator=(const NutClient&) = delete;

    bool connect(const std::string& host, int port, int timeoutMs = 3000);
    void close();
    bool connected() const { return fd_ >= 0; }
    const std::string& error() const { return err_; }

    std::vector<std::string> listUps();                        // names
    bool listVar(const std::string& ups, VarMap& out);
    bool listRw(const std::string& ups, VarMap& out);
    bool listCmd(const std::string& ups, std::vector<std::string>& out);
    bool listClients(const std::string& ups, std::vector<std::string>& out);
    bool listEnum(const std::string& ups, const std::string& var, std::vector<std::string>& out);
    bool listRange(const std::string& ups, const std::string& var, std::vector<std::pair<std::string, std::string>>& out);
    std::string getDesc(const std::string& ups, const std::string& var);
    std::string getCmdDesc(const std::string& ups, const std::string& cmd);
    std::string getType(const std::string& ups, const std::string& var);
    std::string serverVersion();

    // Splits a protocol line into words, honouring "quoted \"strings\"".
    static std::vector<std::string> words(const std::string& line);

private:
    bool sendLine(const std::string& line);
    bool readLine(std::string& line);
    bool list(const std::string& what, std::vector<std::vector<std::string>>& rows);
    bool single(const std::string& query, std::vector<std::string>& reply);

    int fd_ = -1;
    std::string buf_, err_;
};

// Commands the package may ever send to the UPS. Nothing that can cut the power of the NAS
// (load.off, shutdown.*) is in this list, and the helper refuses anything else.
bool commandAllowed(const std::string& cmd);
bool setAllowed(const std::string& var, const std::string& value);

// Finds the driver socket of <ups> in the usual state directories and sends one line
// ("INSTCMD x" or "SET var value"). Returns true when the driver accepted it.
bool driverCommand(const std::vector<std::string>& dirs, const std::string& ups, const std::string& line,
                   std::string& result);
std::vector<std::string> defaultDriverDirs();
// The driver's listening socket from /proc/net/unix ("@name" when abstract), or "".
std::string procNetUnixSocket(const std::string& ups);
bool driverPing(const std::vector<std::string>& dirs, const std::string& ups, std::string& result);

}  // namespace upsi
