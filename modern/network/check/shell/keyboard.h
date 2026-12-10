// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
struct FixtureKeyboard { void Check() {} };
inline FixtureKeyboard NetworkFixtureKeyboard;
#define Keyboard (&NetworkFixtureKeyboard)
