// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "window_reader.hpp"
#include <Quickdraw.h>
#include <algorithm>
namespace globe {

bool read_window(WindowPtr window, int width, int height, WindowRows& out) {
    constexpr int kStrip = 32;
    out.clear();
    if (width < 1 || height < 1)
        return false;
    CGrafPtr port = nullptr;
    GDHandle device = nullptr;
    GetGWorld(&port, &device);
    GWorldPtr strip = nullptr;
    const Rect bounds{0, 0, kStrip, static_cast<short>(width)};
    if (NewGWorld(&strip, 16, &bounds, nullptr, nullptr, 0) != noErr || strip == nullptr)
        return false;
    HideCursor();
    const auto pix = GetGWorldPixMap(strip);
    bool ok = true;
    for (int top = 0; ok && top < height; top += kStrip) {
        const int rows = std::min(kStrip, height - top);
        ok = LockPixels(pix);
        if (!ok)
            break;
        SetGWorld(strip, nullptr);
        Rect from{static_cast<short>(top), 0, static_cast<short>(top + rows),
                  static_cast<short>(width)};
        Rect to{0, 0, static_cast<short>(rows), static_cast<short>(width)};
        CopyBits(&window->portBits, reinterpret_cast<BitMap*>(*pix), &from, &to, srcCopy, nullptr);
        const auto stride = static_cast<std::uint16_t>((**pix).rowBytes) & 0x3fffU;
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(GetPixBaseAddr(pix));
        for (int row = 0; ok && row < rows; ++row)
            ok = out.add(bytes + static_cast<std::size_t>(row) * stride,
                         static_cast<std::size_t>(width) * 2);
        UnlockPixels(pix);
        SetGWorld(port, device);
    }
    ShowCursor();
    DisposeGWorld(strip);
    return ok;
}

} // namespace globe
