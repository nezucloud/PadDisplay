// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The tray's update check and update install, each on a short-lived worker thread: the UI thread never waits on the network.
// Results arrive as messages to the tray window. Exit does not wait for a worker either: Stop only keeps it from posting, and
// the process ending takes it away (a half-written download is never trusted, and the next download deletes it).
#pragma once
#include "updater.h"

#include <windows.h>
#include <memory>
#include <optional>
#include <string>

namespace pd
{

    enum class UpdateCheck
    {
        Newer,   // NewerRelease() has it
        Current, // this is the newest version
        Failed,  // LastError() says why
    };

    class UpdateWorker
    {
    public:
        // checkedMessage: a check is over. wParam = UpdateCheck, lParam = 1 when the user asked for it.
        // notInstalledMessage: an install is over and this PadDisplay still runs (an update closes it first). wParam = 1 when the
        // Setup ran (lParam = its exit code), 0 when it could not be downloaded or started (LastError() says why).
        UpdateWorker(HWND notify, UINT checkedMessage, UINT notInstalledMessage);
        ~UpdateWorker() { Stop(); }
        UpdateWorker(const UpdateWorker &) = delete;
        UpdateWorker &operator=(const UpdateWorker &) = delete;

        void Check(bool userAsked); // ignored while a check runs
        void Install();             // the release the last check found newer; ignored while an install runs
        void Stop();                // at Exit: nothing is posted any more

        bool Checking() const;
        bool Installing() const;
        std::optional<Release> NewerRelease() const;
        std::wstring LastError() const;

    private:
        struct Shared; // what a worker uses: it may outlive this object
        std::shared_ptr<Shared> shared_;
    };

} // namespace pd
