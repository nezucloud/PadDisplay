// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Is there a newer PadDisplay on GitHub? The check behind the tray's update alert. Blocking network calls: worker threads only.
#pragma once
#include "release_feed.h"

#include <windows.h>
#include <optional>
#include <string>

namespace pd
{

    // GitHub's newest published release: drafts and pre-releases never show up here.
    constexpr wchar_t kLatestReleaseUrl[] = L"https://api.github.com/repos/nezucloud/PadDisplay/releases/latest";

    Version CurrentVersion();

    // nullopt: the feed could not be read or understood; error says why.
    std::optional<Release> FetchLatestRelease(const std::wstring &feedUrl, std::wstring &error);

    // A downloaded Setup whose size and SHA-256 are the release's. It stays open, shared for reading only, for as long as this
    // object lives: nothing may swap the file between the check and the installer's start.
    class VerifiedSetup
    {
    public:
        // Into %LOCALAPPDATA%\PadDisplay\updates, or, elevated, into a folder only administrators can change
        // (%WINDIR%\Temp\PadDisplay-updates), after deleting older downloads there. nullopt: error says why.
        static std::optional<VerifiedSetup> Download(const Release &release, std::wstring &error);

        VerifiedSetup(VerifiedSetup &&other) noexcept;
        VerifiedSetup &operator=(VerifiedSetup &&) = delete;
        ~VerifiedSetup();

        const std::wstring &Path() const { return path_; }

        // Runs the Setup as a silent update (a progress window, and a UAC prompt unless PadDisplay is elevated) and waits until it ends. An update closes the
        // running PadDisplay first (PrepareToInstall in PadDisplay.iss) and starts the new one at its end, so a return while this
        // PadDisplay still runs means it was cancelled (the UAC prompt) or failed: exitCode is the Setup's. false = it could not
        // be started; error says why.
        bool Run(DWORD &exitCode, std::wstring &error) const;

    private:
        VerifiedSetup(std::wstring path, HANDLE file) : path_(std::move(path)), file_(file) {}

        std::wstring path_;
        HANDLE file_;
    };

    enum class UpdateTestStep
    {
        Check,    // read the feed
        Download, // and download and verify the Setup
        Install,  // and start it
    };

    // PadDisplay.exe --update-test [feed] [--download | --install]: the update against the feed (GitHub when none is given), up to
    // lastStep, written to the console. 0 = every step worked.
    int RunUpdateTest(const wchar_t *feedUrl, UpdateTestStep lastStep);

} // namespace pd
