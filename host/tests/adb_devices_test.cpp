// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "net/adb_devices.h"

#include <cstdio>

using namespace pd;

namespace
{

    using Serials = std::set<std::string>;

    int failures = 0;

    void Expect(const char *test, bool ok)
    {
        if (ok)
            return;
        std::printf("FAILED %s\n", test);
        ++failures;
    }

    void ATabletOnACableIsReady()
    {
        Expect("cable", CabledDevices("List of devices attached\r\nABC123\tdevice\r\n\r\n").ready == Serials{"ABC123"});
    }

    void TheSameTabletOverWifiIsLeftOut()
    {
        const AdbDevices found = CabledDevices("List of devices attached\n"
                                               "ABC123\tdevice\n"
                                               "adb-ABC123-xY12Zq._adb-tls-connect._tcp\tdevice\n"
                                               "adb-ABC123-xY12Zq (2)._adb-tls-connect._tcp\tdevice\n"
                                               "192.168.1.6:5555\tdevice\n");
        Expect("only the cable", found.ready == Serials{"ABC123"});
    }

    void ATabletThatHasNotAgreedIsReportedApart()
    {
        const AdbDevices found = CabledDevices("ABC123\tunauthorized\nDEF456\toffline\n");
        Expect("not ready", found.ready.empty());
        Expect("unauthorized", found.unauthorized == Serials{"ABC123"});
    }

    void ASerialCannotLeaveItsQuotes()
    {
        Expect("quote", CabledDevices("A\" & calc \"\tdevice\n").ready.empty());
    }

} // namespace

int main()
{
    ATabletOnACableIsReady();
    TheSameTabletOverWifiIsLeftOut();
    ATabletThatHasNotAgreedIsReportedApart();
    ASerialCannotLeaveItsQuotes();
    if (failures == 0)
        std::printf("adb_devices: all tests passed\n");
    return failures;
}
