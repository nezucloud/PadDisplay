// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "adb.h"
#include "adb_devices.h"
#include "adb_server.h"
#include "log.h"
#include "childprocess.h"
#include "protocol.h"
#include "text.h"

#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace pd
{
    namespace
    {

        constexpr DWORD kAdbTimeoutMs = 10000;
        constexpr DWORD kDevicePollMs = 2000;
        constexpr ULONGLONG kReapplyMs = 30000; // another adb client (e.g. scrcpy) may have restarted the server
        constexpr ULONGLONG kLongestRetryMs = 30000;

        struct Reverse
        {
            ULONGLONG nextTryMs = 0;
            ULONGLONG retryMs = kDevicePollMs; // doubles while it keeps failing: each try starts a process
            bool reported = false, ok = false;
        };

        std::set<std::string> ReadyDevices(const std::wstring &adb)
        {
            const AdbDevices devices = CabledDevices(RunCapture(adb + L" devices", kAdbTimeoutMs));
            for (const std::string &serial : devices.unauthorized)
                LOGI("adb: %s is unauthorized - accept the USB debugging prompt on the tablet", serial.c_str());
            return devices.ready;
        }

    } // namespace

    std::wstring AdbReverser::FindAdb(const std::wstring &configured)
    {
        std::vector<std::wstring> candidates;
        if (!configured.empty())
            candidates.push_back(configured);
        candidates.push_back(L"C:\\android-platform-tools\\adb.exe");
        wchar_t local[MAX_PATH];
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH))
            candidates.push_back(std::wstring(local) + L"\\Android\\Sdk\\platform-tools\\adb.exe");
        wchar_t found[MAX_PATH];
        if (SearchPathW(nullptr, L"adb.exe", nullptr, MAX_PATH, found, nullptr))
            candidates.push_back(found);
        for (auto &c : candidates)
            if (GetFileAttributesW(c.c_str()) != INVALID_FILE_ATTRIBUTES)
                return c;
        return {};
    }

    void AdbReverser::Start(const std::wstring &adbPath)
    {
        adb_ = FindAdb(adbPath);
        if (adb_.empty())
        {
            LOGI("adb: not found; USB mode disabled (set adbPath in settings.ini)");
            return;
        }
        LOGI("adb: using %ls", adb_.c_str());
        stop_.Reset();
        thread_ = std::thread([this]
                              { Run(); });
    }

    void AdbReverser::Stop()
    {
        stop_.Request();
        if (thread_.joinable())
            thread_.join();
    }

    void AdbReverser::Run()
    {
        const std::wstring quoted = L"\"" + adb_ + L"\"";
        const std::wstring spec = L"tcp:" + std::to_wstring(kTcpPort);
        std::map<std::string, Reverse> reverses; // by serial
        AdbServer server;
        do
        {
            const std::set<std::string> ready = ReadyDevices(quoted);
            std::erase_if(reverses, [&](const auto &entry)
                          { return ready.count(entry.first) == 0; });
            const ULONGLONG now = GetTickCount64();
            for (const std::string &serial : ready)
            {
                Reverse &reverse = reverses[serial];
                if (now < reverse.nextTryMs)
                    continue;
                DWORD code = 1;
                RunCapture(quoted + L" -s \"" + Widen(serial) + L"\" reverse " + spec + L" " + spec, kAdbTimeoutMs, &code);
                const bool ok = code == 0;
                if (!reverse.reported || reverse.ok != ok)
                    LOGI("adb: reverse %s %s", serial.c_str(), ok ? "ok" : "failed (trying again quietly)");
                reverse.reported = true;
                reverse.ok = ok;
                reverse.nextTryMs = now + (ok ? kReapplyMs : reverse.retryMs);
                reverse.retryMs = ok ? kDevicePollMs : std::min(reverse.retryMs * 2, kLongestRetryMs);
            }
            if (!ready.empty())
                server.Hurry();
            devices_ = int(ready.size());
        } while (!stop_.WaitFor(kDevicePollMs));
    }

} // namespace pd
