// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class CommandClass;
namespace YR::Input {
template<class Command> class HotkeyDraft;
bool Save_Hotkey_Config(const HotkeyDraft<CommandClass>& model);
bool Show_Hotkey_Dialog();
}
