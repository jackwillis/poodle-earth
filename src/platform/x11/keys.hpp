// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What a key press means to the X11 front end, before the shared shortcut table sees it. Plain
// functions of the keysyms and the modifier state, so tests need no keyboard layout.
#pragma once
#include <X11/X.h>
#include <X11/keysym.h>
namespace globe {
// Control, and by the usual X convention Alt (Mod1) and Super (Mod4). A key pressed with one of
// these is never a plain shortcut. Shift, Caps Lock, Num Lock (Mod2) and AltGr (Mod5) are not
// here: they choose the character.
inline constexpr unsigned kCommandModifiers = ControlMask | Mod1Mask | Mod4Mask;

constexpr bool has_command_modifier(unsigned state) {
    return (state & kCommandModifiers) != 0;
}
// Control and `letter`, without Alt, Super or Shift. `key` is the unshifted keysym.
constexpr bool is_control_key(KeySym key, unsigned state, KeySym letter) {
    return key == letter && (state & (kCommandModifiers | ShiftMask)) == ControlMask;
}
// The character a plain key press gives the shortcut table, or 0. `typed` is the keysym with
// Shift and the layout applied, so `?` is `?` wherever the layout puts it. `key` is the same
// key's unshifted keysym in the first layout: a press that types a letter of another script is
// read by its key, so shortcuts keep working for a reader who has switched layouts.
constexpr int shortcut_char(KeySym typed, KeySym key, unsigned state) {
    if (has_command_modifier(state))
        return 0;
    if (key == XK_KP_Add)
        return '+';
    if (key == XK_KP_Subtract)
        return '-';
    if (key == XK_Escape)
        return 27;
    if (typed == XK_underscore) // Shift still held from `+`
        return '-';
    const bool other_script = typed > 0xff && (state & Mod5Mask) == 0;
    const KeySym sym = other_script ? key : typed;
    return sym < 0x80 ? static_cast<int>(sym) : 0;
}
} // namespace globe
