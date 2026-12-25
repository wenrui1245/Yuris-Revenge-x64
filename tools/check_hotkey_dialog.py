# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the actual player image's extended hotkey dialog resource."""
import argparse
import re
import struct
from pathlib import Path

import pefile


class Dialog:
    def __init__(self, data):
        self.data = data
        self.offset = 0
        version, signature, _, _, self.style, count, x, y, width, height = self.take("HHIIIHhhhh")
        assert (version, signature) == (1, 0xFFFF), "expected DIALOGEX"
        self.rect = (x, y, width, height)
        self.field()
        self.field()
        self.title = self.field()
        self.font = None
        if self.style & 0x40:
            self.take("HHBB")
            self.font = self.field()
        self.controls = {}
        for _ in range(count):
            self.offset = (self.offset + 3) & ~3
            _, extended, style, x, y, width, height, identity = self.take("IIIhhhhI")
            kind, title = self.field(), self.field()
            extra, = self.take("H")
            self.offset += extra
            assert identity not in self.controls, f"duplicate control ID {identity}"
            self.controls[identity] = (kind, style, (x, y, width, height), title)
        assert self.offset <= len(data), "resource parser exceeded its payload"

    def take(self, form):
        result = struct.unpack_from("<" + form, self.data, self.offset)
        self.offset += struct.calcsize("<" + form)
        return result

    def field(self):
        value, = self.take("H")
        if value == 0:
            return ""
        if value == 0xFFFF:
            return self.take("H")[0]
        words = [value]
        while True:
            value, = self.take("H")
            if not value:
                break
            words.append(value)
        return struct.pack("<" + "H" * len(words), *words).decode("utf-16le")


def resource(image, kind, identity):
    for group in image.DIRECTORY_ENTRY_RESOURCE.entries:
        if group.id != kind:
            continue
        for entry in group.directory.entries:
            if entry.id == identity:
                payload = entry.directory.entries[0].data.struct
                return image.get_data(payload.OffsetToData, payload.Size)
    raise AssertionError(f"missing resource {kind}/{identity}")


def validate(path):
    root = Path(__file__).resolve().parent.parent
    definitions = {}
    for header in (root / "src/resources/resource_ids.h", root / "modern/game/hotkey_ids.h"):
        definitions.update((name, int(value)) for name, value in re.findall(r"^#define\s+(\w+)\s+(\d+)\b", header.read_text(encoding="utf-8"), re.M))
    with pefile.PE(str(path)) as image:
        dialog = Dialog(resource(image, 5, definitions["IDD_OPT_KEYBOARD"]))
    assert dialog.rect == (0, 0, 533, 369), dialog.rect
    assert dialog.font == "MS Sans Serif", dialog.font
    assert dialog.style & 0x40000000, "dialog must retain the original child-window frame"
    kinds = {0x80: "button", 0x81: "edit", 0x82: "static", 0x83: "listbox", 0x85: "combobox"}
    expected = {
        "IDC_KEY_CATEGORY": "listbox", "IDC_KEY_COMMANDS": "listbox",
        "IDC_KEY_DESCRIPTION": "static", "IDC_KEY_CURRENT_SHORTCUT": "static",
        "IDC_KEY_HOTKEY": "button", "IDC_KEY_RESET_ALL": "button",
        "IDC_HK_SEARCH": "edit", "IDC_HK_CHANGED": "button", "IDC_HK_SHARED": "button",
        "IDC_HK_APPLY": "button", "IDC_HK_CLEAR": "button", "IDC_HK_RESET_ONE": "button",
        "IDC_HK_DEFAULT": "static", "IDC_HK_TITLE": "static", "IDC_HK_HINT": "static",
        "IDC_HK_STATUS": "static", "IDC_HK_BACK": "button",
    }
    actual = []
    for identity, (kind, style, rect, title) in dialog.controls.items():
        name = kinds.get(kind, kind.lower() if isinstance(kind, str) else str(kind))
        actual.append(name)
        x, y, width, height = rect
        assert min(x, y, width, height) >= 0 and x + width <= 533 and y + height <= 369, (identity, rect)
        if identity not in (1684, definitions["IDC_HK_BACK"]):
            assert x + width <= 405, f"content overlaps the native right sidebar: {identity}"
        if name == "listbox":
            assert style & 0x11 == 0x11, "list must retain owner drawing and selection notifications"
    for name, kind in expected.items():
        identity = definitions[name]
        assert identity in dialog.controls, f"missing {name} ({identity})"
        value = dialog.controls[identity][0]
        assert kinds.get(value, value.lower() if isinstance(value, str) else value) == kind, name
    assert actual.count("listbox") == 2 and actual.count("edit") == 1
    assert "combobox" not in actual and "msctls_hotkey32" not in actual, "old page controls remain"
    assert definitions["IDC_HK_BACK"] == 1670, "return must use the native sidebar control ID"
    assert dialog.controls[1670][2] == (425, 346, 108, 23), "return must occupy the stock bottom-right slot"
    assert 2 not in dialog.controls, "old bottom-row Cancel button remains"
    content_buttons = (1, definitions["IDC_KEY_HOTKEY"], definitions["IDC_KEY_RESET_ALL"],
                       definitions["IDC_HK_APPLY"], definitions["IDC_HK_SEARCH_CLEAR"],
                       definitions["IDC_HK_CLEAR"], definitions["IDC_HK_RESET_ONE"])
    for identity in (*content_buttons, 1670):
        assert dialog.controls[identity][1] & 0xF == 0xB, "actions must retain owner drawing"
    for identity in content_buttons:
        assert dialog.controls[identity][2][2:] == (83, 15), "content action must fit the native YR small-button art"
    print(f"PASS linked hotkey DIALOGEX: {len(dialog.controls)} controls, native small-button sizes, reserved right sidebar and stock return slot; original font and owner drawing")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    validate(parser.parse_args().image)
