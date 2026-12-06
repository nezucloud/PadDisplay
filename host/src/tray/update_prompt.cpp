// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "update_prompt.h"

#include "display/securedesktop.h"
#include "update/updater.h"

#include <commctrl.h>
#include <shellapi.h>
#include <iterator>
#include <string>
#include <string_view>

// TaskDialog exists only in version 6 of the common controls, which a program gets by asking for it in its manifest. It also
// gives the program's message boxes the current look.
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' " \
                        "processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace pd
{
    namespace
    {
        constexpr int kInstallButton = 100;
        constexpr int kSkipButton = 101;

        bool IsGitHubPage(const wchar_t *url) { return std::wstring_view(url).starts_with(L"https://github.com/"); }

        void OpenGitHubPage(const wchar_t *url)
        {
            if (IsGitHubPage(url))
                ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
        }

        HRESULT CALLBACK OnDialogEvent(HWND, UINT notification, WPARAM, LPARAM lp, LONG_PTR)
        {
            if (notification == TDN_HYPERLINK_CLICKED)
                OpenGitHubPage(reinterpret_cast<const wchar_t *>(lp));
            return S_OK;
        }

        std::wstring Explanation(const Release &release, bool tabletConnected)
        {
            std::wstring text = release.title.empty() ? std::wstring() : release.title + L"\n\n";
            text += L"This PC has PadDisplay " + VersionText(CurrentVersion()) + L". ";
            if (!release.CanInstall())
                return text + L"This release can only be downloaded from its page.";
            text += L"Update now downloads the new version and installs it" + AdministratorPromptNote() + L", then PadDisplay starts again.";
            if (tabletConnected)
                text += L"\n\nThe tablet disconnects during the update and connects again afterwards.";
            return text;
        }

        UpdateChoice ChoiceOf(int button)
        {
            if (button == kInstallButton)
                return UpdateChoice::Install;
            return button == kSkipButton ? UpdateChoice::Skip : UpdateChoice::Later;
        }
    } // namespace

    UpdateChoice AskToUpdate(HWND owner, const Release &release, bool tabletConnected)
    {
        const std::wstring version = VersionText(release.version);
        const std::wstring heading = L"PadDisplay " + version + L" is available";
        const std::wstring content = Explanation(release, tabletConnected);
        const std::wstring footer = L"<a href=\"" + release.pageUrl + L"\">What's new in " + version + L"</a>";
        const TASKDIALOG_BUTTON buttons[] = {
            {kInstallButton, release.CanInstall() ? L"Update now" : L"Open the release page"},
            {kSkipButton, L"Skip this version"},
            {IDCANCEL, L"Later"},
        };
        TASKDIALOGCONFIG config{sizeof(config)};
        config.hwndParent = owner;
        config.hInstance = GetModuleHandleW(nullptr);
        config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
        config.pszWindowTitle = L"PadDisplay";
        config.pszMainIcon = MAKEINTRESOURCEW(1); // the application icon (app.rc)
        config.pszMainInstruction = heading.c_str();
        config.pszContent = content.c_str();
        config.cButtons = UINT(std::size(buttons));
        config.pButtons = buttons;
        config.nDefaultButton = kInstallButton;
        if (IsGitHubPage(release.pageUrl.c_str()))
        {
            config.dwFlags |= TDF_ENABLE_HYPERLINKS;
            config.pszFooter = footer.c_str();
            config.pfCallback = OnDialogEvent;
        }
        int pressed = IDCANCEL;
        if (FAILED(TaskDialogIndirect(&config, &pressed, nullptr, nullptr)))
            return UpdateChoice::Later;
        return ChoiceOf(pressed);
    }

    void OpenReleasePage(const Release &release) { OpenGitHubPage(release.pageUrl.c_str()); }

    std::wstring AdministratorPromptNote() { return HostIsElevated() ? std::wstring() : L" after one administrator prompt"; }

} // namespace pd
