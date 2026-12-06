// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "updater.h"
#include "display/securedesktop.h"
#include "log.h"
#include "settings.h"
#include "sha256.h"
#include "text.h"
#include "web.h"

#include <aclapi.h>
#include <sddl.h>
#include <optional>
#include <utility>

namespace pd
{
    namespace
    {
        constexpr uint64_t kMaxFeedBytes = 1 << 20; // GitHub's answer for a release is a few kB; its notes make up most of it

        // A progress window and no questions. /UPDATE=1 tells PadDisplay.iss to start PadDisplay again, which a silent install
        // by an administrator's script does not do.
        constexpr wchar_t kSilentUpdateArguments[] = L"/SILENT /SUPPRESSMSGBOXES /NORESTART /UPDATE=1";

        // Owned by administrators; SYSTEM and administrators only, nothing inherited from Windows' Temp, which lets users add
        // files to the folders made in it.
        constexpr wchar_t kAdminsOnly[] = L"O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";

        // Users may make folders in Windows' Temp too: one already there under this name is taken only if it is no junction and
        // an administrator or Windows made it.
        bool IsAdminsOwnFolder(HANDLE folder)
        {
            BY_HANDLE_FILE_INFORMATION info;
            if (!GetFileInformationByHandle(folder, &info) || !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                return false;
            PSID owner = nullptr;
            PSECURITY_DESCRIPTOR security = nullptr;
            if (GetSecurityInfo(folder, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &security) != ERROR_SUCCESS)
                return false;
            const bool admins = IsWellKnownSid(owner, WinBuiltinAdministratorsSid) || IsWellKnownSid(owner, WinLocalSystemSid);
            LocalFree(security);
            return admins;
        }

        // Set anew every time: a folder an administrator made by hand would let users add files to it.
        bool LimitToAdmins(HANDLE folder, PSECURITY_DESCRIPTOR adminsOnly)
        {
            BOOL present = FALSE, defaulted = FALSE;
            PACL dacl = nullptr;
            return GetSecurityDescriptorDacl(adminsOnly, &present, &dacl, &defaulted) &&
                   SetSecurityInfo(folder, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr,
                                   nullptr, dacl, nullptr) == ERROR_SUCCESS;
        }

        bool MakeAdminsOnlyFolder(const std::wstring &dir, std::wstring &error)
        {
            PSECURITY_DESCRIPTOR adminsOnly = nullptr;
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kAdminsOnly, SDDL_REVISION_1, &adminsOnly, nullptr))
            {
                error = L"cannot describe a folder only administrators can change (" + std::to_wstring(GetLastError()) + L")";
                return false;
            }
            SECURITY_ATTRIBUTES attributes{sizeof(attributes), adminsOnly, FALSE};
            CreateDirectoryW(dir.c_str(), &attributes); // or it is there already: checked below
            const HANDLE folder = CreateFileW(dir.c_str(), READ_CONTROL | WRITE_DAC, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                              FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            const bool made = folder != INVALID_HANDLE_VALUE && IsAdminsOwnFolder(folder) && LimitToAdmins(folder, adminsOnly);
            if (folder != INVALID_HANDLE_VALUE)
                CloseHandle(folder);
            LocalFree(adminsOnly);
            if (!made)
                error = dir + L" is not a folder only administrators can change: delete it, then update again";
            return made;
        }

        // PadDisplay deletes, writes and runs .exe files here. Elevated, it would do that with administrator rights, and in the
        // user's profile any program of the user could put a junction here that points it at any folder. So an elevated
        // PadDisplay uses a folder only administrators can change.
        std::optional<std::wstring> UpdatesDir(std::wstring &error)
        {
            if (!HostIsElevated())
            {
                const std::wstring dir = AppDataDir() + L"\\updates";
                CreateDirectoryW(dir.c_str(), nullptr);
                return dir;
            }
            wchar_t windows[MAX_PATH];
            if (!GetSystemWindowsDirectoryW(windows, MAX_PATH))
            {
                error = L"cannot find the Windows folder (" + std::to_wstring(GetLastError()) + L")";
                return std::nullopt;
            }
            const std::wstring dir = std::wstring(windows) + L"\\Temp\\PadDisplay-updates";
            if (!MakeAdminsOnlyFolder(dir, error))
                return std::nullopt;
            return dir;
        }

        // Only the Setup being installed is worth its disk space.
        void DeleteOldDownloads(const std::wstring &dir)
        {
            WIN32_FIND_DATAW found;
            const HANDLE search = FindFirstFileW((dir + L"\\*.exe").c_str(), &found);
            if (search == INVALID_HANDLE_VALUE)
                return;
            do
                DeleteFileW((dir + L"\\" + found.cFileName).c_str());
            while (FindNextFileW(search, &found));
            FindClose(search);
        }

        std::wstring FileError(const wchar_t *what, const std::wstring &path)
        {
            return std::wstring(what) + L" " + path + L" (" + std::to_wstring(GetLastError()) + L")";
        }

        bool DownloadTo(const std::wstring &path, const Release &release, std::wstring &error)
        {
            // Not shared: nothing reads a half-written Setup.
            const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
            {
                error = FileError(L"cannot write", path);
                return false;
            }
            const bool downloaded = DownloadToFile(release.setupUrl, release.setupSize, file, error);
            CloseHandle(file);
            return downloaded;
        }

        // Read access, shared for reading only: from here on nobody can write, replace or delete the file. The checks below read
        // through this handle, so what they see is what the installer will run.
        HANDLE OpenLocked(const std::wstring &path)
        {
            return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        }

        bool MatchesRelease(HANDLE file, const Release &release, std::wstring &error)
        {
            LARGE_INTEGER size{};
            if (!GetFileSizeEx(file, &size) || uint64_t(size.QuadPart) != release.setupSize)
            {
                error = L"the download has " + std::to_wstring(size.QuadPart) + L" bytes, the release " + std::to_wstring(release.setupSize);
                return false;
            }
            std::string sha256;
            if (!Sha256Hex(file, sha256))
            {
                error = L"the download could not be hashed";
                return false;
            }
            if (sha256 != release.setupSha256)
            {
                error = L"the download's SHA-256 is " + Widen(sha256) + L", the release's " + Widen(release.setupSha256);
                return false;
            }
            return true;
        }

        HANDLE DownloadAndLock(const std::wstring &path, const Release &release, std::wstring &error)
        {
            if (!DownloadTo(path, release, error))
                return INVALID_HANDLE_VALUE;
            const HANDLE file = OpenLocked(path);
            if (file == INVALID_HANDLE_VALUE)
                error = FileError(L"cannot open", path);
            else if (!MatchesRelease(file, release, error))
            {
                CloseHandle(file);
                return INVALID_HANDLE_VALUE;
            }
            return file;
        }

        void LogRelease(const Release &release)
        {
            const Version current = CurrentVersion();
            LOGI("update: latest %ls \"%ls\" (this is %d.%d.%d: %s)", release.tag.c_str(), release.title.c_str(), current.major, current.minor,
                 current.patch, release.version > current ? "newer" : "not newer");
            LOGI("update: page %ls", release.pageUrl.c_str());
            LOGI("update: Setup %ls, %llu bytes, sha256 %s -> %s", release.setupUrl.empty() ? L"(none)" : release.setupUrl.c_str(),
                 release.setupSize, release.setupSha256.empty() ? "(none)" : release.setupSha256.c_str(),
                 release.CanInstall() ? "can install" : "cannot install (only the page is offered)");
        }
    } // namespace

    Version CurrentVersion() { return {PD_VERSION_MAJOR, PD_VERSION_MINOR, PD_VERSION_PATCH}; }

    std::optional<Release> FetchLatestRelease(const std::wstring &feedUrl, std::wstring &error)
    {
        std::string body;
        if (!FetchApiText(feedUrl, kMaxFeedBytes, body, error))
            return std::nullopt;
        auto release = ParseLatestRelease(Widen(body));
        if (!release)
            error = L"the answer is no release PadDisplay understands";
        return release;
    }

    std::optional<VerifiedSetup> VerifiedSetup::Download(const Release &release, std::wstring &error)
    {
        if (!release.CanInstall())
        {
            error = L"the release has no Setup whose download can be checked";
            return std::nullopt;
        }
        const auto dir = UpdatesDir(error);
        if (!dir)
            return std::nullopt;
        DeleteOldDownloads(*dir);
        const std::wstring path = *dir + L"\\" + SetupFileName(release.version);
        const HANDLE file = DownloadAndLock(path, release, error);
        if (file == INVALID_HANDLE_VALUE)
        {
            DeleteFileW(path.c_str()); // a part or a wrong file: never left where it could be taken for the Setup
            return std::nullopt;
        }
        return VerifiedSetup(path, file);
    }

    VerifiedSetup::VerifiedSetup(VerifiedSetup &&other) noexcept
        : path_(std::move(other.path_)), file_(std::exchange(other.file_, INVALID_HANDLE_VALUE))
    {
    }

    VerifiedSetup::~VerifiedSetup()
    {
        if (file_ != INVALID_HANDLE_VALUE)
            CloseHandle(file_);
    }

    bool VerifiedSetup::Run(DWORD &exitCode, std::wstring &error) const
    {
        // Not elevated: the Setup's stub runs as its caller (asInvoker) and asks for administrator rights itself, so it knows who
        // started it and its [Run] entry starts the new PadDisplay as that user (runasoriginaluser), not as administrator. An
        // elevated PadDisplay starts it elevated, without a prompt. No handles are inherited: an open socket would keep the
        // port bound while the Setup closes PadDisplay. No zone mark on the file (WinHTTP adds none), so no "open this
        // download?" prompt: the hash was the check.
        std::wstring commandLine = L"\"" + path_ + L"\" " + kSilentUpdateArguments;
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(path_.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        {
            error = L"the Setup could not be started (" + std::to_wstring(GetLastError()) + L")";
            return false;
        }
        CloseHandle(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        exitCode = 1;
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hProcess);
        return true;
    }

    int RunUpdateTest(const wchar_t *feedUrl, UpdateTestStep lastStep)
    {
        const std::wstring feed = feedUrl && wcsncmp(feedUrl, L"--", 2) != 0 ? feedUrl : kLatestReleaseUrl;
        std::wstring error;
        const auto release = FetchLatestRelease(feed, error);
        if (!release)
        {
            LOGI("update: %ls: %ls", feed.c_str(), error.c_str());
            return 1;
        }
        LogRelease(*release);
        if (lastStep == UpdateTestStep::Check)
            return 0;
        const auto setup = VerifiedSetup::Download(*release, error);
        if (!setup)
        {
            LOGI("update: download refused: %ls", error.c_str());
            return 1;
        }
        LOGI("update: downloaded and verified %ls", setup->Path().c_str());
        if (lastStep == UpdateTestStep::Download)
            return 0;
        LOGI("update: running the Setup (%ls)", kSilentUpdateArguments);
        DWORD exitCode = 1;
        if (!setup->Run(exitCode, error))
        {
            LOGI("update: %ls", error.c_str());
            return 1;
        }
        LOGI("update: the Setup ended with %lu", exitCode);
        return exitCode == 0 ? 0 : 1;
    }

} // namespace pd
