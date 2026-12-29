// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The sizes and refresh rates in the virtual monitor driver's vdd_settings.xml, as text: no files and no driver here.
#pragma once
#include <string>
#include <vector>

namespace pd
{

    struct VddSize
    {
        int width = 0, height = 0;
        bool operator==(const VddSize &) const = default;
    };

    // The driver offers every size at its own rate and at every global rate. 105 such modes gave no monitor at all, 100 worked.
    constexpr size_t kMaxVddModes = 100;

    enum class VddModeEdit
    {
        AlreadyThere,
        Added,
        Failed // not a settings file this code knows, or no room for the mode
    };

    // Lists size and hz (0 = any) in xml. To stay within kMaxVddModes it drops other sizes: first the ones in neither defaults
    // nor saved (a tablet that came by once), then the defaults. Never a saved one: a tablet in use would lose its mode.
    VddModeEdit AddVddMode(std::string &xml, VddSize size, int hz, const std::vector<VddSize> &defaults, const std::vector<VddSize> &saved);

    size_t CountVddModes(const std::string &xml);

} // namespace pd
