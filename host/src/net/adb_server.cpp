// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include <winsock2.h>

#include "adb_server.h"
#include "log.h"

#include <iphlpapi.h>

#include <cwchar>
#include <vector>

namespace pd
{
    namespace
    {

        constexpr u_short kAdbServerPort = 5037;

        DWORD ProcessListeningOn(u_short port)
        {
            DWORD bytes = 0;
            GetExtendedTcpTable(nullptr, &bytes, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
            std::vector<unsigned char> buffer(bytes + 1024); // a few more may have started to listen since
            bytes = DWORD(buffer.size());
            if (GetExtendedTcpTable(buffer.data(), &bytes, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR)
                return 0;
            const auto *table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID *>(buffer.data());
            for (DWORD i = 0; i < table->dwNumEntries; ++i)
                if (ntohs(u_short(table->table[i].dwLocalPort)) == port)
                    return table->table[i].dwOwningPid;
            return 0;
        }

        bool IsAdb(HANDLE process)
        {
            wchar_t path[MAX_PATH];
            DWORD length = MAX_PATH;
            if (!QueryFullProcessImageNameW(process, 0, path, &length))
                return false;
            const wchar_t *name = std::wcsrchr(path, L'\\');
            return name && _wcsicmp(name + 1, L"adb.exe") == 0;
        }

    } // namespace

    void AdbServer::Hurry()
    {
        if (process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT)
            return;
        Forget();
        const DWORD pid = ProcessListeningOn(kAdbServerPort);
        // Fails for a server somebody started with more rights than PadDisplay has: it stays as it is then.
        process_ = pid ? OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid) : nullptr;
        if (!process_ || !IsAdb(process_))
        {
            Forget();
            return;
        }
        PROCESS_POWER_THROTTLING_STATE fullSpeed{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0};
        SetProcessInformation(process_, ProcessPowerThrottling, &fullSpeed, sizeof(fullSpeed));
        LOGI("adb: server %lu goes before a game -> %s", pid, SetPriorityClass(process_, HIGH_PRIORITY_CLASS) ? "ok" : "refused");
    }

    void AdbServer::Forget()
    {
        if (process_)
            CloseHandle(process_);
        process_ = nullptr;
    }

} // namespace pd
