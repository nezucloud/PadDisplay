// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What the tray asks when a newer PadDisplay is out. UI thread: the dialog waits for the user.
#pragma once
#include "update/release_feed.h"

#include <windows.h>
#include <string>

namespace pd
{

    enum class UpdateChoice
    {
        Install, // or, for a release without a Setup PadDisplay can check, open its page
        Later,
        Skip,
    };

    UpdateChoice AskToUpdate(HWND owner, const Release &release, bool tabletConnected);

    // Only a page on github.com is opened: the address comes from the network.
    void OpenReleasePage(const Release &release);

    // " after one administrator prompt", or nothing when PadDisplay is elevated (the Setup then starts without one): how the
    // update begins, said the same way in the alert and in the balloon.
    std::wstring AdministratorPromptNote();

} // namespace pd
