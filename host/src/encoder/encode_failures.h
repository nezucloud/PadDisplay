// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What to do about an encoder that starts and then does not encode.
#pragma once

namespace pd
{

    // Starting the same one again helps once, after a driver hiccup. Again and again it only keeps the tablet without a picture.
    // Session thread only.
    class EncodeFailures
    {
    public:
        void Worked() { inRow_ = 0; }
        void Failed()
        {
            ++inRow_;
            if (!onlyMediaFoundation_ && inRow_ >= kBeforeMediaFoundation)
            {
                onlyMediaFoundation_ = true;
                inRow_ = 0; // that one gets its own chances
            }
        }
        bool OnlyMediaFoundation() const { return onlyMediaFoundation_; } // for the rest of the session
        bool NothingWorks() const { return onlyMediaFoundation_ && inRow_ >= kBeforeGivingUp; }

    private:
        static constexpr int kBeforeMediaFoundation = 3;
        static constexpr int kBeforeGivingUp = 10;

        int inRow_ = 0;
        bool onlyMediaFoundation_ = false;
    };

} // namespace pd
