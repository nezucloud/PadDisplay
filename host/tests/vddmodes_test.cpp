// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "setup/vddmodes.h"

#include <cstdio>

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

    const std::vector<VddSize> kDefaults = {{1280, 800}, {1920, 1080}};

    std::string File(const std::vector<VddSize> &sizes, const std::vector<int> &rates)
    {
        std::string xml = "<vdd_settings>\n  <global>\n";
        for (int rate : rates)
            xml += "    <g_refresh_rate>" + std::to_string(rate) + "</g_refresh_rate>\n";
        xml += "  </global>\n  <resolutions>\n";
        for (VddSize size : sizes)
            xml += "    <resolution>\n      <width>" + std::to_string(size.width) + "</width>\n      <height>" + std::to_string(size.height) + "</height>\n      <refresh_rate>60</refresh_rate>\n    </resolution>\n";
        return xml + "  </resolutions>\n</vdd_settings>\n";
    }

    bool Lists(const std::string &xml, VddSize size)
    {
        std::string copy = xml;
        return AddVddMode(copy, size, 0, {}, {}) == VddModeEdit::AlreadyThere;
    }

    // Defaults plus sizes nobody uses any more: 20 sizes at 4 rates, which is the most that fits.
    std::vector<VddSize> TwentySizes()
    {
        std::vector<VddSize> sizes = kDefaults;
        for (int i = 0; i < 18; ++i)
            sizes.push_back({3000 + i, 2000});
        return sizes;
    }

    void AModeThatIsListedChangesNothing()
    {
        std::string xml = File(kDefaults, {60, 120});
        const std::string before = xml;
        Expect("already there", AddVddMode(xml, {1920, 1080}, 120, kDefaults, {}) == VddModeEdit::AlreadyThere);
        Expect("text untouched", xml == before);
    }

    void ANewSizeAndRateAreAdded()
    {
        std::string xml = File(kDefaults, {60});
        Expect("added", AddVddMode(xml, {2712, 1220}, 120, kDefaults, {}) == VddModeEdit::Added);
        Expect("the mode is there now", AddVddMode(xml, {2712, 1220}, 120, kDefaults, {}) == VddModeEdit::AlreadyThere);
        Expect("three sizes, two rates and the size's own", CountVddModes(xml) == 9);
    }

    void AFullFileLosesItsOldestUnusedSize()
    {
        std::string xml = File(TwentySizes(), {60, 90, 120, 144});
        Expect("full to the limit", CountVddModes(xml) == kMaxVddModes);
        Expect("added", AddVddMode(xml, {2712, 1220}, 120, kDefaults, {{3000, 2000}}) == VddModeEdit::Added);
        Expect("still within the limit", CountVddModes(xml) <= kMaxVddModes);
        Expect("the new size", Lists(xml, {2712, 1220}));
        Expect("a saved size stays", Lists(xml, {3000, 2000}));
        Expect("the oldest unused size goes", !Lists(xml, {3001, 2000}));
        Expect("only that one", Lists(xml, {3002, 2000}));
        Expect("defaults stay while others can go", Lists(xml, {1280, 800}));
    }

    void ANewRateMakesRoomToo()
    {
        std::string xml = File(TwentySizes(), {60, 90, 120, 144});
        Expect("added", AddVddMode(xml, {1920, 1080}, 240, kDefaults, {}) == VddModeEdit::Added);
        Expect("within the limit", CountVddModes(xml) <= kMaxVddModes && CountVddModes(xml) > 80);
        Expect("the wanted size stays", Lists(xml, {1920, 1080}));
    }

    void DefaultsGoBeforeSavedSizes()
    {
        std::vector<VddSize> sizes = TwentySizes();
        const std::vector<VddSize> saved(sizes.begin() + 2, sizes.end());
        std::string xml = File(sizes, {60, 90, 120, 144});
        Expect("added", AddVddMode(xml, {2712, 1220}, 120, kDefaults, saved) == VddModeEdit::Added);
        Expect("a default made room", !Lists(xml, {1280, 800}));
        Expect("no saved size did", Lists(xml, saved.front()) && Lists(xml, saved.back()));
    }

    void NoRoomLeavesTheFileAlone()
    {
        const std::vector<VddSize> sizes = TwentySizes();
        std::string xml = File(sizes, {60, 90, 120, 144});
        const std::string before = xml;
        Expect("refused", AddVddMode(xml, {2712, 1220}, 120, kDefaults, sizes) == VddModeEdit::Failed);
        Expect("text untouched", xml == before);
    }

    void AnUnknownFileIsRefused()
    {
        std::string xml = "<something/>";
        Expect("refused", AddVddMode(xml, {2712, 1220}, 120, kDefaults, {}) == VddModeEdit::Failed);
        Expect("text untouched", xml == "<something/>");
    }

} // namespace

int main()
{
    AModeThatIsListedChangesNothing();
    ANewSizeAndRateAreAdded();
    AFullFileLosesItsOldestUnusedSize();
    ANewRateMakesRoomToo();
    DefaultsGoBeforeSavedSizes();
    NoRoomLeavesTheFileAlone();
    AnUnknownFileIsRefused();
    if (failures == 0)
        std::puts("vddmodes: all tests passed");
    return failures == 0 ? 0 : 1;
}
