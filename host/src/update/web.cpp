// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "web.h"

#include <windows.h>
#include <winhttp.h>
#include <functional>
#include <vector>

namespace pd
{
    namespace
    {
        constexpr wchar_t kUserAgent[] = L"PadDisplay/" PD_VERSION_STR; // the version and nothing about the user
        constexpr wchar_t kGitHubApiHeaders[] = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";

        class Handle
        {
        public:
            explicit Handle(HINTERNET h) : h_(h) {}
            ~Handle()
            {
                if (h_)
                    WinHttpCloseHandle(h_);
            }
            Handle(const Handle &) = delete;
            Handle &operator=(const Handle &) = delete;
            operator HINTERNET() const { return h_; }

        private:
            HINTERNET h_;
        };

        using Sink = std::function<bool(const char *data, DWORD size)>; // false = stop: the data could not be kept

        std::wstring Failed(const std::wstring &what) { return what + L" failed (" + std::to_wstring(GetLastError()) + L")"; }

        bool IsThisPc(const std::wstring &host) { return host == L"127.0.0.1" || _wcsicmp(host.c_str(), L"localhost") == 0; }

        bool ReadBody(HINTERNET request, uint64_t maxBytes, const Sink &sink, std::wstring &error)
        {
            std::vector<char> buffer(64 * 1024);
            uint64_t total = 0;
            for (;;)
            {
                DWORD got = 0;
                if (!WinHttpReadData(request, buffer.data(), DWORD(buffer.size()), &got))
                {
                    error = Failed(L"reading the answer");
                    return false;
                }
                if (got == 0)
                    return true;
                total += got;
                if (total > maxBytes)
                {
                    error = L"the answer is larger than " + std::to_wstring(maxBytes) + L" bytes";
                    return false;
                }
                if (!sink(buffer.data(), got))
                {
                    error = L"could not keep the downloaded data";
                    return false;
                }
            }
        }

        bool Get(const std::wstring &url, const wchar_t *headers, uint64_t maxBytes, const Sink &sink, std::wstring &error)
        {
            URL_COMPONENTS parts{sizeof(parts)};
            parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
            if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts))
            {
                error = L"not an address: " + url;
                return false;
            }
            const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
            const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
            if (!secure && !(parts.nScheme == INTERNET_SCHEME_HTTP && IsThisPc(host)))
            {
                error = L"only https is allowed: " + url;
                return false;
            }
            const std::wstring path = std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) + std::wstring(parts.lpszExtraInfo, parts.dwExtraInfoLength);
            Handle session(WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
            if (!session)
            {
                error = Failed(L"WinHttpOpen");
                return false;
            }
            // Resolve, connect and send 10 s each, then 30 s between two pieces of the answer: a dead network ends the check soon.
            WinHttpSetTimeouts(session, 10000, 10000, 10000, 30000);
            Handle connection(WinHttpConnect(session, host.c_str(), parts.nPort, 0));
            Handle request(connection ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                           WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0)
                                      : nullptr);
            if (!request || !WinHttpSendRequest(request, headers, headers ? DWORD(-1L) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(request, nullptr))
            {
                error = Failed(L"asking " + host);
                return false;
            }
            DWORD status = 0, size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                                WINHTTP_NO_HEADER_INDEX);
            if (status != 200)
            {
                error = host + L" answered " + std::to_wstring(status);
                return false;
            }
            return ReadBody(request, maxBytes, sink, error);
        }
    } // namespace

    bool FetchApiText(const std::wstring &url, uint64_t maxBytes, std::string &body, std::wstring &error)
    {
        body.clear();
        return Get(url, kGitHubApiHeaders, maxBytes, [&](const char *data, DWORD size)
                   { body.append(data, size); return true; }, error);
    }

    bool DownloadToFile(const std::wstring &url, uint64_t maxBytes, HANDLE file, std::wstring &error)
    {
        return Get(url, nullptr, maxBytes, [&](const char *data, DWORD size)
                   { DWORD written = 0; return WriteFile(file, data, size, &written, nullptr) && written == size; }, error);
    }

} // namespace pd
