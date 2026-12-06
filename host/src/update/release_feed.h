// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The newest published PadDisplay release, read from GitHub's "latest release" answer
// (api.github.com/repos/nezucloud/PadDisplay/releases/latest). Parsing and comparing only: no network here.
#pragma once
#include <compare>
#include <cstdint>
#include <optional>
#include <string>

namespace pd
{

    struct Version
    {
        int major = 0, minor = 0, patch = 0;
        auto operator<=>(const Version &) const = default;
    };

    // "v0.4.3" or "0.4.3". Anything else (a pre-release suffix, missing parts) is no version.
    std::optional<Version> ParseVersionTag(const std::wstring &tag);

    std::wstring VersionText(const Version &version); // 0.4.3

    // PadDisplay-Setup-0.4.3.exe: the release asset the PC installs, and the name its download is saved under.
    std::wstring SetupFileName(const Version &version);

    // A Setup exe larger than this is refused: the real one is about 7 MB, and the download goes to the user's disk.
    constexpr uint64_t kMaxSetupBytes = 64ull << 20;

    struct Release
    {
        Version version;
        std::wstring tag;     // as published, e.g. v0.4.3
        std::wstring title;   // the release's name, shown in the alert
        std::wstring pageUrl; // the release page on github.com
        std::wstring setupUrl;
        std::string setupSha256; // lower-case hex, from GitHub's own digest of the uploaded file
        uint64_t setupSize = 0;

        // Only a Setup exe whose digest GitHub reported is installed: the download is checked against it.
        bool CanInstall() const { return !setupUrl.empty() && setupSha256.size() == 64 && setupSize > 0 && setupSize <= kMaxSetupBytes; }
    };

    // nullopt: not JSON, a draft or pre-release, or a tag that is no version.
    std::optional<Release> ParseLatestRelease(const std::wstring &json);

} // namespace pd
