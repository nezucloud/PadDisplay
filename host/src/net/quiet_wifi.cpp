// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "quiet_wifi.h"
#include "log.h"

#include <windows.h>
#include <wlanapi.h>
#include <thread>

namespace pd
{
    namespace
    {

        // Loaded by hand: Windows Server without the Wi-Fi feature has no wlanapi.dll, and the program must start there too.
        class WlanApi
        {
        public:
            ~WlanApi()
            {
                if (handle_)
                    close_(handle_, nullptr);
                if (dll_)
                    FreeLibrary(dll_);
            }

            bool Open()
            {
                dll_ = LoadLibraryExW(L"wlanapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                DWORD version = 0;
                return dll_ && Find(open_, "WlanOpenHandle") && Find(close_, "WlanCloseHandle") && Find(list_, "WlanEnumInterfaces") &&
                       Find(set_, "WlanSetInterface") && Find(free_, "WlanFreeMemory") && open_(2, nullptr, &version, &handle_) == ERROR_SUCCESS;
            }

            void QuietConnectedInterfaces()
            {
                WLAN_INTERFACE_INFO_LIST *list = nullptr;
                if (list_(handle_, nullptr, &list) != ERROR_SUCCESS)
                    return;
                for (DWORD i = 0; i < list->dwNumberOfItems; ++i)
                {
                    const WLAN_INTERFACE_INFO &wifi = list->InterfaceInfo[i];
                    if (wifi.isState != wlan_interface_state_connected)
                        continue;
                    const DWORD scan = Set(wifi.InterfaceGuid, wlan_intf_opcode_background_scan_enabled, FALSE);
                    const DWORD streaming = Set(wifi.InterfaceGuid, wlan_intf_opcode_media_streaming_mode, TRUE);
                    LOGI("wifi: no background scans %s, media streaming mode %s", scan ? "refused" : "on", streaming ? "refused" : "on");
                }
                free_(list);
            }

        private:
            template <class Function>
            bool Find(Function &function, const char *name)
            {
                function = reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(dll_, name)));
                return function != nullptr;
            }
            DWORD Set(const GUID &wifi, WLAN_INTF_OPCODE what, BOOL value) { return set_(handle_, &wifi, what, sizeof(value), &value, nullptr); }

            HMODULE dll_ = nullptr;
            HANDLE handle_ = nullptr;
            decltype(&WlanOpenHandle) open_ = nullptr;
            decltype(&WlanCloseHandle) close_ = nullptr;
            decltype(&WlanEnumInterfaces) list_ = nullptr;
            decltype(&WlanSetInterface) set_ = nullptr;
            decltype(&WlanFreeMemory) free_ = nullptr;
        };

    } // namespace

    // On its own thread, because the calls wait for the driver, about a second with some. Nobody waits for that thread either: a driver
    // that hangs must not keep the session, or Exit, from ending.
    QuietWifi::QuietWifi() : ended_(std::make_shared<StopEvent>())
    {
        std::thread([ended = ended_]
                    {
                        WlanApi wlan;
                        if (!wlan.Open())
                            return;
                        wlan.QuietConnectedInterfaces();
                        ended->WaitFor(INFINITE); // closing the handle ends it
                    })
            .detach();
    }

} // namespace pd
