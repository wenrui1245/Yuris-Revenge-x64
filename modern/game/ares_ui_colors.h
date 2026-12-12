// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include <cstdlib>
#include <cctype>

namespace AresUI {
// These are Windows COLORREF values. Pixel format conversion stays in OwnerDraw.
struct ControlColors {
    int Text = 0xffff, Disabled = 0x9f, Selection = 0xff;
    int Border1 = 0xc5bea7, Border2 = 0x807a68, Caret = 0xffffff;
    int Button = Text, Label = Text, List = Text, Checkbox = Text, Radio = Text;
    int Combobox = Text, Groupbox = Text, Slider = Text, Edit = Text;
    int ListSelection = Selection, ComboSelection = Selection;
    int LabelDisabled = Disabled, ListDisabled = Disabled, CheckboxDisabled = Disabled;
    int ComboDisabled = Disabled, SliderDisabled = Disabled;
    int Observer = 0xeeeeee, ObserverSelection = 0x626262, ObserverDisabled = 0x8f8f8f;
    // Missing override keeps native faction-dependent button art and shading.
    int ButtonDisabled = -1;

    static int Parse(char const *text, int fallback)
    {
        if (!text) return fallback;
        auto component = [&text](char separator) {
            char *end;
            const long value = std::strtol(text, &end, 10);
            if (end == text || value < 0 || value > 255) return -1;
            while (std::isspace(static_cast<unsigned char>(*end))) ++end;
            if (*end != separator) return -1;
            text = end + (separator != 0);
            return static_cast<int>(value);
        };
        const int r = component(',');
        if (r < 0) return fallback;
        const int g = component(',');
        if (g < 0) return fallback;
        const int b = component(0);
        return b < 0 ? fallback : r | (g << 8) | (b << 16);
    }

    template<class Ini>
    void Read(Ini const &ini)
    {
        *this = ControlColors{};
        if (!ini.Is_Present("UISettings")) return;
        auto get = [&ini](char const *key, int fallback) {
            auto *entry = ini.Find_Entry("UISettings", key);
            return entry ? Parse(entry->Value, fallback) : fallback;
        };
        Text = get("Color.Text", Text);
        Disabled = get("Color.Disabled", Disabled);
        Selection = get("Color.Selection", Selection);
        Border1 = get("Color.Border1", Border1);
        Border2 = get("Color.Border2", Border2);
        Caret = get("Color.Caret", Caret);
        Button = get("Color.Button.Text", Text);
        Label = get("Color.Label.Text", Text);
        List = get("Color.List.Text", Text);
        Checkbox = get("Color.Checkbox.Text", Text);
        Radio = get("Color.Radio.Text", Text);
        Combobox = get("Color.Combobox.Text", Text);
        Groupbox = get("Color.Groupbox.Text", Text);
        Slider = get("Color.Slider.Text", Text);
        Edit = get("Color.Edit.Text", Text);
        ListSelection = get("Color.List.Selection", Selection);
        ComboSelection = get("Color.Combobox.Selection", Selection);
        LabelDisabled = get("Color.Label.Disabled", Disabled);
        ListDisabled = get("Color.List.Disabled", Disabled);
        CheckboxDisabled = get("Color.Checkbox.Disabled", Disabled);
        ComboDisabled = get("Color.Combobox.Disabled", Disabled);
        SliderDisabled = get("Color.Slider.Disabled", Disabled);
        ButtonDisabled = get("Color.Button.Disabled", ButtonDisabled);
        Observer = get("Color.Observer.Text", Observer);
        ObserverSelection = get("Color.Observer.Selection", ObserverSelection);
        ObserverDisabled = get("Color.Observer.Disabled", ObserverDisabled);
    }
};

inline ControlColors DialogColors;
}
