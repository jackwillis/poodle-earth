// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Reads the globe back from the window for a replay's window check. Only timing builds compile it.
#pragma once
#include "window_check.hpp"
#include <Windows.h>
namespace globe {

// Copies the window's top left `width` x `height` pixels, a strip of rows at a time, into a
// 16-bit GWorld and sums each row. The strip is allocated for the call and freed. The pointer is
// hidden while it reads. False if there was no memory for the strip or it could not be locked.
bool read_window(WindowPtr window, int width, int height, WindowRows& out);

} // namespace globe
