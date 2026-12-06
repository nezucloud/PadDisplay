// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "release_feed.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <cwctype>

namespace pd
{
    namespace
    {
        namespace json = winrt::Windows::Data::Json;

        // One dot-separated number: digits only, no sign, no leading "+".
        bool ReadNumber(const std::wstring &text, size_t &at, int &value)
        {
            const size_t start = at;
            value = 0;
            while (at < text.size() && iswdigit(text[at]) && at - start < 6)
                value = value * 10 + (text[at++] - L'0');
            return at > start;
        }

        // GitHub writes null for a value a release does not have (a release published without a title), and GetNamedString
        // throws on that.
        std::wstring StringOrEmpty(const json::JsonObject &object, const wchar_t *key)
        {
            const json::IJsonValue value = object.TryLookup(key);
            return value && value.ValueType() == json::JsonValueType::String ? std::wstring(value.GetString()) : std::wstring();
        }

        // GitHub writes "sha256:<64 hex digits>". Anything else leaves the asset unverifiable.
        std::string Sha256FromDigest(const std::wstring &digest)
        {
            const std::wstring prefix = L"sha256:";
            if (digest.size() != prefix.size() + 64 || digest.compare(0, prefix.size(), prefix) != 0)
                return {};
            std::string hex;
            for (size_t i = prefix.size(); i < digest.size(); ++i)
            {
                if (!iswxdigit(digest[i]))
                    return {};
                hex += char(towlower(digest[i]));
            }
            return hex;
        }

        // The Setup exe of exactly this version, so an older file left on a release is never taken for it.
        void FindSetup(const json::JsonArray &assets, Release &release)
        {
            const std::wstring wanted = SetupFileName(release.version);
            for (const auto &item : assets)
            {
                const json::JsonObject asset = item.GetObject();
                if (_wcsicmp(StringOrEmpty(asset, L"name").c_str(), wanted.c_str()) != 0)
                    continue;
                release.setupUrl = StringOrEmpty(asset, L"browser_download_url");
                release.setupSha256 = Sha256FromDigest(StringOrEmpty(asset, L"digest"));
                release.setupSize = uint64_t(asset.GetNamedNumber(L"size", 0));
                return;
            }
        }
    } // namespace

    std::wstring VersionText(const Version &v) { return std::to_wstring(v.major) + L"." + std::to_wstring(v.minor) + L"." + std::to_wstring(v.patch); }

    std::wstring SetupFileName(const Version &version) { return L"PadDisplay-Setup-" + VersionText(version) + L".exe"; }

    std::optional<Version> ParseVersionTag(const std::wstring &tag)
    {
        size_t at = !tag.empty() && (tag[0] == L'v' || tag[0] == L'V') ? 1 : 0;
        Version v;
        if (!ReadNumber(tag, at, v.major) || at >= tag.size() || tag[at++] != L'.' || !ReadNumber(tag, at, v.minor) || at >= tag.size() ||
            tag[at++] != L'.' || !ReadNumber(tag, at, v.patch) || at != tag.size())
            return std::nullopt;
        return v;
    }

    std::optional<Release> ParseLatestRelease(const std::wstring &text)
    {
        try
        {
            json::JsonObject root{nullptr};
            if (!json::JsonObject::TryParse(text, root) || root.GetNamedBoolean(L"draft", false) || root.GetNamedBoolean(L"prerelease", false))
                return std::nullopt;
            Release release;
            release.tag = StringOrEmpty(root, L"tag_name");
            const auto version = ParseVersionTag(release.tag);
            if (!version)
                return std::nullopt;
            release.version = *version;
            release.title = StringOrEmpty(root, L"name");
            release.pageUrl = StringOrEmpty(root, L"html_url");
            FindSetup(root.GetNamedArray(L"assets", json::JsonArray()), release);
            return release;
        }
        catch (const winrt::hresult_error &)
        {
            return std::nullopt; // a field of an unexpected type
        }
    }

} // namespace pd
