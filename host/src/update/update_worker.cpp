// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "update_worker.h"

#include <atomic>
#include <mutex>
#include <thread>

namespace pd
{

    struct UpdateWorker::Shared
    {
        HWND notify;
        UINT checkedMessage, notInstalledMessage;
        std::atomic<bool> checking{false}, installing{false}, stopped{false};
        mutable std::mutex mutex; // held only to copy what a worker found: the UI thread reads it
        std::optional<Release> newer;
        std::wstring error;

        // A failed check says nothing about the release found before, so that one stays on offer.
        void RememberCheck(UpdateCheck result, std::optional<Release> release, const std::wstring &why)
        {
            std::lock_guard lock(mutex);
            if (result == UpdateCheck::Newer)
                newer = std::move(release);
            else if (result == UpdateCheck::Current)
                newer.reset(); // the one found before was pulled, or is no longer the latest
            error = why;
        }

        void RememberError(const std::wstring &why)
        {
            std::lock_guard lock(mutex);
            error = why;
        }

        // The worker is done: the next check or install may start, and the tray hears of it unless it is exiting.
        void Finish(std::atomic<bool> &busy, UINT message, WPARAM wp, LPARAM lp)
        {
            busy = false;
            if (!stopped)
                PostMessageW(notify, message, wp, lp);
        }
    };

    namespace
    {
        UpdateCheck Classify(const std::optional<Release> &release)
        {
            if (!release)
                return UpdateCheck::Failed;
            return release->version > CurrentVersion() ? UpdateCheck::Newer : UpdateCheck::Current;
        }
    } // namespace

    UpdateWorker::UpdateWorker(HWND notify, UINT checkedMessage, UINT notInstalledMessage) : shared_(std::make_shared<Shared>())
    {
        shared_->notify = notify;
        shared_->checkedMessage = checkedMessage;
        shared_->notInstalledMessage = notInstalledMessage;
    }

    void UpdateWorker::Check(bool userAsked)
    {
        if (shared_->checking.exchange(true))
            return;
        std::thread([s = shared_, userAsked]
                    {
            std::wstring error;
            auto release = FetchLatestRelease(kLatestReleaseUrl, error);
            const UpdateCheck result = Classify(release);
            s->RememberCheck(result, std::move(release), error);
            s->Finish(s->checking, s->checkedMessage, WPARAM(result), userAsked); })
            .detach();
    }

    void UpdateWorker::Install()
    {
        const auto release = NewerRelease();
        if (!release || shared_->installing.exchange(true))
            return;
        std::thread([s = shared_, release = *release]
                    {
            std::wstring error;
            // The verified file stays locked until the Setup has ended, or until the Setup closes this PadDisplay.
            const auto setup = VerifiedSetup::Download(release, error);
            DWORD exitCode = 0;
            const bool ran = setup && setup->Run(exitCode, error);
            s->RememberError(error);
            s->Finish(s->installing, s->notInstalledMessage, ran, LPARAM(exitCode)); })
            .detach();
    }

    void UpdateWorker::Stop() { shared_->stopped = true; }

    bool UpdateWorker::Checking() const { return shared_->checking; }

    bool UpdateWorker::Installing() const { return shared_->installing; }

    std::optional<Release> UpdateWorker::NewerRelease() const
    {
        std::lock_guard lock(shared_->mutex);
        return shared_->newer;
    }

    std::wstring UpdateWorker::LastError() const
    {
        std::lock_guard lock(shared_->mutex);
        return shared_->error;
    }

} // namespace pd
