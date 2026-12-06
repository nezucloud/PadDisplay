// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "sha256.h"
#include "update/release_feed.h"

#include <cstdio>
#include <fstream>
#include <string>

using namespace pd;

namespace
{

    int failures = 0;

    void Expect(const char *test, bool passed)
    {
        if (passed)
            return;
        std::printf("FAILED %s\n", test);
        ++failures;
    }

    // GitHub's answer for v0.4.2 (2026-12-05), cut down to the fields PadDisplay reads plus a few it ignores.
    const std::wstring kV042 = LR"json({
  "html_url": "https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.2",
  "id": 263312345,
  "tag_name": "v0.4.2",
  "target_commitish": "main",
  "name": "Automatic reconnect, upscaling on the tablet, and a stability pass",
  "draft": false,
  "prerelease": false,
  "assets": [
    {"name": "PadDisplay-0.4.2-portable.zip", "content_type": "application/x-zip-compressed", "size": 6788406,
     "digest": "sha256:c4335e7658432746e7af4f458ea0fd70f80046a4659dd2c8d29a85d291c4ecca",
     "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay-0.4.2-portable.zip"},
    {"name": "PadDisplay-Setup-0.4.2.exe", "content_type": "application/x-msdownload", "size": 7274254,
     "digest": "sha256:B7FB908D45CCA900CD19DED8E9498A2CBC2B0E00D0B54B3DBEFB62E7987F4880",
     "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay-Setup-0.4.2.exe"},
    {"name": "PadDisplay.apk", "content_type": "application/vnd.android.package-archive", "size": 2269202,
     "digest": "sha256:3cb8e64f3e0b371d0b36f61a60820b93517950c523bd5bcf3e883dd2247c44b8",
     "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay.apk"}
  ],
  "body": "## What's new\n..."
})json";

    std::wstring Replaced(std::wstring text, const std::wstring &from, const std::wstring &to)
    {
        const size_t at = text.find(from);
        if (at != std::wstring::npos)
            text.replace(at, from.size(), to);
        return text;
    }

    void TheV042ReleaseIsReadWithItsSetup()
    {
        const auto release = ParseLatestRelease(kV042);
        Expect("parsed", release.has_value());
        if (!release)
            return;
        Expect("version", release->version == Version{0, 4, 2});
        Expect("tag", release->tag == L"v0.4.2");
        Expect("title", release->title == L"Automatic reconnect, upscaling on the tablet, and a stability pass");
        Expect("page", release->pageUrl == L"https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.2");
        Expect("the Setup exe, not the zip or the APK",
               release->setupUrl == L"https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay-Setup-0.4.2.exe");
        Expect("digest in lower case", release->setupSha256 == "b7fb908d45cca900cd19ded8e9498a2cbc2b0e00d0b54b3dbefb62e7987f4880");
        Expect("size", release->setupSize == 7274254);
        Expect("can be installed", release->CanInstall());
        Expect("saved under the asset's name", SetupFileName(release->version) == L"PadDisplay-Setup-0.4.2.exe");
    }

    void VersionsCompareNumerically()
    {
        const Version current{0, 4, 2};
        Expect("next patch is newer", *ParseVersionTag(L"v0.4.3") > current);
        Expect("0.10.0 is newer than 0.4.2", *ParseVersionTag(L"v0.10.0") > current);
        Expect("1.0.0 is newer", *ParseVersionTag(L"1.0.0") > current);
        Expect("the same is not newer", !(*ParseVersionTag(L"v0.4.2") > current));
        Expect("older is not newer", !(*ParseVersionTag(L"v0.3.9") > current));
    }

    void TagsThatAreNoVersionAreRefused()
    {
        for (const wchar_t *tag : {L"", L"v", L"latest", L"v0.4", L"v0.4.3-beta", L"v0.4.3 ", L"v0..3", L"v-1.0.0", L"v0.4.3.1", L"v1234567.0.0"})
            Expect("not a version", !ParseVersionTag(tag).has_value());
    }

    void AReleaseWithoutADigestCannotBeInstalled()
    {
        const auto noDigest = ParseLatestRelease(Replaced(kV042, L"\"digest\": \"sha256:B7FB", L"\"other\": \"sha256:B7FB"));
        Expect("still a release", noDigest.has_value());
        Expect("no digest: no install", noDigest && !noDigest->CanInstall());
        const auto badDigest = ParseLatestRelease(Replaced(kV042, L"sha256:B7FB", L"md5:B7FB"));
        Expect("another algorithm: no install", badDigest && !badDigest->CanInstall());
        const auto shortDigest = ParseLatestRelease(Replaced(kV042, L"sha256:B7FB", L"sha256:B7F"));
        Expect("a short digest: no install", shortDigest && !shortDigest->CanInstall());
    }

    void NullFieldsAreReadAsMissing()
    {
        const auto untitled = ParseLatestRelease(Replaced(kV042, L"\"name\": \"Automatic reconnect, upscaling on the tablet, and a stability pass\"", L"\"name\": null"));
        Expect("a release without a title is still a release", untitled && untitled->title.empty() && untitled->CanInstall());
        const auto noDigest = ParseLatestRelease(Replaced(kV042, L"\"digest\": \"sha256:B7FB908D45CCA900CD19DED8E9498A2CBC2B0E00D0B54B3DBEFB62E7987F4880\"", L"\"digest\": null"));
        Expect("a null digest: still a release", noDigest.has_value());
        Expect("a null digest: no install", noDigest && !noDigest->CanInstall());
    }

    void AnOversizedSetupCannotBeInstalled()
    {
        const auto big = ParseLatestRelease(Replaced(kV042, L"\"size\": 7274254", L"\"size\": 999999999"));
        Expect("too large: no install", big && !big->CanInstall());
    }

    void AReleaseWithoutItsOwnSetupCannotBeInstalled()
    {
        const auto other = ParseLatestRelease(Replaced(kV042, L"PadDisplay-Setup-0.4.2.exe\"", L"PadDisplay-Setup-0.4.1.exe\""));
        Expect("an older Setup is not taken for this one", other && other->setupUrl.empty() && !other->CanInstall());
    }

    void DraftsPreReleasesAndJunkAreNoRelease()
    {
        Expect("pre-release", !ParseLatestRelease(Replaced(kV042, L"\"prerelease\": false", L"\"prerelease\": true")));
        Expect("draft", !ParseLatestRelease(Replaced(kV042, L"\"draft\": false", L"\"draft\": true")));
        Expect("tag that is no version", !ParseLatestRelease(Replaced(kV042, L"\"tag_name\": \"v0.4.2\"", L"\"tag_name\": \"nightly\"")));
        Expect("not JSON", !ParseLatestRelease(L"<html>rate limited</html>"));
        Expect("an error answer", !ParseLatestRelease(L"{\"message\": \"Not Found\"}"));
        Expect("a field of the wrong type", !ParseLatestRelease(Replaced(kV042, L"\"tag_name\": \"v0.4.2\"", L"\"tag_name\": 42")));
    }

    std::wstring TestFilePath()
    {
        wchar_t directory[MAX_PATH];
        GetTempPathW(MAX_PATH, directory);
        return std::wstring(directory) + L"paddisplay_update_test.bin";
    }

    // FIPS 180-2 test vectors.
    constexpr char kSha256OfAbc[] = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    constexpr char kSha256OfNothing[] = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

    void AFileIsHashedByPathAndByHandle()
    {
        std::ofstream(TestFilePath(), std::ios::binary) << "abc";
        std::string hex;
        Expect("by path", Sha256Hex(TestFilePath(), hex) && hex == kSha256OfAbc);
        HANDLE file = CreateFileW(TestFilePath().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        char skipped = 0;
        DWORD got = 0;
        ReadFile(file, &skipped, 1, &got, nullptr); // a handle read from before is still hashed from its start
        Expect("by handle, from the start", Sha256Hex(file, hex) && hex == kSha256OfAbc);
        Expect("the same handle twice", Sha256Hex(file, hex) && hex == kSha256OfAbc);
        CloseHandle(file);
        std::ofstream(TestFilePath(), std::ios::binary | std::ios::trunc);
        Expect("an empty file", Sha256Hex(TestFilePath(), hex) && hex == kSha256OfNothing);
        DeleteFileW(TestFilePath().c_str());
        Expect("a missing file", !Sha256Hex(TestFilePath(), hex));
    }

} // namespace

int main()
{
    AFileIsHashedByPathAndByHandle();
    TheV042ReleaseIsReadWithItsSetup();
    VersionsCompareNumerically();
    TagsThatAreNoVersionAreRefused();
    AReleaseWithoutADigestCannotBeInstalled();
    NullFieldsAreReadAsMissing();
    AnOversizedSetupCannotBeInstalled();
    AReleaseWithoutItsOwnSetupCannotBeInstalled();
    DraftsPreReleasesAndJunkAreNoRelease();
    if (failures == 0)
        std::puts("update: all tests passed");
    return failures == 0 ? 0 : 1;
}
