// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// With the software Direct3D that every Windows has.
#include "capture/early_changes.h"

#include <cstdio>
#include <d3d11.h>
#include <wrl/client.h>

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

    using Microsoft::WRL::ComPtr;

    constexpr int kWidth = 1000, kHeight = 600;
    constexpr RECT kAll{0, 0, kWidth, kHeight};
    constexpr size_t kPlenty = 64 * 1024, kTight = 64;

    // A page of text that can be scrolled.
    class Page
    {
    public:
        Page()
        {
            D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device_, nullptr, &context_);
            const D3D11_TEXTURE2D_DESC desc{UINT(kWidth), UINT(kHeight), 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
            device_->CreateTexture2D(&desc, nullptr, &picture_);
        }

        ID3D11Texture2D *At(int scrolled)
        {
            std::vector<uint32_t> pixels(size_t(kWidth) * kHeight);
            for (int y = 0; y < kHeight; ++y)
                for (int x = 0; x < kWidth; ++x)
                    pixels[size_t(y) * kWidth + size_t(x)] = Ink(x, y + scrolled) ? 0xFF202020 : 0xFFFFFFFF;
            context_->UpdateSubresource(picture_.Get(), 0, nullptr, pixels.data(), kWidth * 4, 0);
            return picture_.Get();
        }

    private:
        static bool Ink(int x, int y)
        {
            const uint32_t noise = uint32_t(y / 24 * 7919 + y % 24 * 104729 + x / 3 * 1299709) * 2654435761u;
            return y % 24 > 5 && y % 24 < 20 && noise >> 28 < 5;
        }

        ComPtr<ID3D11Device> device_;
        ComPtr<ID3D11DeviceContext> context_;
        ComPtr<ID3D11Texture2D> picture_;
    };

    bool IsMove(const std::vector<EarlyChange> &changes) { return !changes.empty() && changes[0].type == Msg::Move; }
    uint64_t Needs(const std::vector<EarlyChange> &changes) { return rd64(changes[0].payload.data() + 21); }

    void AMoveNamesThePictureItNeeds()
    {
        Page page;
        EarlyChanges early(true);
        Expect("the first picture is the video's", early.For(page.At(0), {kAll}, 100, kPlenty).empty());
        const auto first = early.For(page.At(12), {kAll}, 200, kPlenty);
        Expect("a scroll is a move", IsMove(first));
        Expect("on the first picture", IsMove(first) && Needs(first) == 100);
        const auto second = early.For(page.At(24), {kAll}, 300, kPlenty);
        Expect("moves build on each other", IsMove(second) && Needs(second) == 100);
        Expect("too much for this link", early.For(page.At(120), {kAll}, 400, kTight).empty());
        const auto third = early.For(page.At(132), {kAll}, 500, kPlenty);
        Expect("the next move needs what only the video has", IsMove(third) && Needs(third) == 400);
    }

    void AfterAGapItStartsAgain()
    {
        Page page;
        EarlyChanges early(true);
        early.For(page.At(0), {kAll}, 100, kPlenty);
        early.Skip();
        Expect("nothing to compare with", early.For(page.At(12), {kAll}, 200, kPlenty).empty());
        const auto next = early.For(page.At(24), {kAll}, 300, kPlenty);
        Expect("needs the picture after the gap", IsMove(next) && Needs(next) == 200);
    }

} // namespace

int main()
{
    AMoveNamesThePictureItNeeds();
    AfterAGapItStartsAgain();
    if (failures == 0)
        std::puts("early_changes: all tests passed");
    return failures;
}
