#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Inventory the game sources and the targets in the configured v145 builds."""

import argparse
from collections import defaultdict
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE_KINDS = {".cpp": "C++", ".asm": "assembly", ".rc": "Windows resource"}

# These are replacements for individual paths, not exclusions from the game.
REPLACEMENTS = {
    "src/conquer.cpp": {
        "modern_sources": ["modern/game_exit.cpp"],
        "scope": "Native x64 exit handling replaces the old saved stack and jump address. Main_Game still uses conquer.cpp.",
    },
    "src/detproc.asm": {
        "modern_sources": ["modern/cpu_clock.cpp", "modern/cpu_probe.cpp"],
        "scope": "The x64 clock, MMX and CMOV entry points, and CPUType. Processor has no game caller.",
    },
    "src/facing.cpp": {
        "modern_sources": ["modern/exception_report.cpp"],
        "scope": "The x64 exception report used by Dump_Exception_Info. The other functions still require facing.cpp.",
    },
    "src/getcpu.cpp": {
        "modern_sources": ["modern/cpu_probe.cpp"],
        "scope": "The x64 CPU identification, profile, and diagnostic name entry points.",
    },
    "src/lcw.cpp": {
        "modern_sources": ["modern/lcw_codec.cpp"],
        "scope": "Modern LCW compression and decompression entry points.",
    },
    "src/isoasm.asm": {
        "modern_sources": ["modern/iso_extra_blit.cpp"],
        "scope": "Extra-image Iso_Blit_Asm2. Other terrain drawing paths require review.",
    },
    "src/mpu.cpp": {
        "modern_sources": ["modern/cpu_clock.cpp"],
        "scope": "The x64 QPC frequency and timestamp rate entry points.",
    },
    "src/ra2asm/cell.asm": {
        "modern_sources": ["modern/game/shroud.cpp", "modern/shroud_blit.cpp"],
        "scope": "The x64 shroud or fog mask entry point and Alpha buffer writes.",
    },
    "src/ra2asm/convert.asm": {
        "modern_sources": ["include/blitblit.h", "src/convert.cpp"],
        "scope": "The C++ 16-bit BlitTransLucent50::BlitForward template instantiated by ConvertClass.",
    },
    "src/ra2asm/detproc.asm": {
        "modern_sources": ["modern/cpu_probe.cpp"],
        "scope": "The x64 MMX detection entry point and CPU identity.",
    },
    "src/ra2asm/winasm.asm": {
        "modern_sources": ["modern/voxel_raster.cpp"],
        "scope": "Six x64 voxel raster entry points used by the game's dispatch table.",
    },
    "src/startup.cpp": {
        "modern_sources": ["modern/game_exit.cpp"],
        "scope": "The x64 game entry exception boundary and synchronous window close. Startup still uses startup.cpp.",
    },
    "src/wwmous.cpp": {
        "modern_sources": ["modern/mouse_worker.cpp"],
        "scope": "The x64 polling thread and its stop event. Cursor and surface operations still use wwmous.cpp.",
    },
    "src/unvq_asm.asm": {
        "modern_sources": ["modern/vqa_full_frame.cpp"],
        "scope": "The ported indexed, half-size, RGB555, and table-backed full-frame decoders.",
    },
    "src/vqa_sos.asm": {
        "modern_sources": ["modern/vqa_sos_codec.cpp"],
        "scope": "VQA SND2 ADPCM decoder and predictor state.",
    },
    "src/vqa_uncomp.asm": {
        "modern_sources": ["modern/vqa_lcw.cpp", "modern/vqa_zap_codec.cpp"],
        "scope": "VQA image chunk LCW and VQA SND1/SNA1 AudioUnzap paths.",
    },
    "src/winasm.asm": {
        "modern_sources": ["modern/palette_tint.cpp", "modern/spotlight_brighten.cpp", "modern/voxel_raster.cpp"],
        "scope": "The Adjust_Color, spotlight brighten, and active voxel raster entry points.",
    },
}


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def game_sources():
    return [path for path in sorted((ROOT / "src").rglob("*"))
            if path.suffix in SOURCE_KINDS and path.is_file()]


def configured_targets(build, source_root, architecture):
    reply_dir = build / ".cmake/api/v1/reply"
    index_path = max(reply_dir.glob("index-*.json"), default=None)
    if index_path is None:
        raise ValueError(f"{build} has no CMake File API reply. Run --prepare and configure it.")

    reply = read_json(index_path)["reply"]
    if not {"cache-v2", "codemodel-v2"} <= reply.keys():
        raise ValueError(f"{build} needs both File API queries. Run --prepare and reconfigure it.")

    cache = read_json(reply_dir / reply["cache-v2"]["jsonFile"])
    settings = {entry["name"]: entry["value"] for entry in cache["entries"]}
    if settings.get("CMAKE_GENERATOR_PLATFORM") != architecture or settings.get("CMAKE_GENERATOR_TOOLSET") != "v145":
        raise ValueError(f"{build} is not a {architecture} build with the v145 toolset.")

    model = read_json(reply_dir / reply["codemodel-v2"]["jsonFile"])
    if Path(model["paths"]["source"]).resolve() != source_root:
        raise ValueError(f"{build} was configured from a different checkout.")
    release = next((config for config in model["configurations"] if config["name"] == "Release"), None)
    if release is None:
        raise ValueError(f"{build} does not have a Release configuration.")

    targets = {}
    for entry in release["targets"]:
        target = read_json(reply_dir / entry["jsonFile"])
        if target["type"] not in {"STATIC_LIBRARY", "SHARED_LIBRARY", "MODULE_LIBRARY", "OBJECT_LIBRARY", "EXECUTABLE"}:
            continue
        sources = []
        for source in target.get("sources", []):
            if "compileGroupIndex" in source:
                path = source_root / source["path"]
                sources.append(path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else path.as_posix())
        targets[target["name"]] = {
            "kind": target["type"],
            "sources": sorted(sources),
            "link_library_fragments": [
                fragment["fragment"]
                for fragment in target.get("link", {}).get("commandFragments", [])
                if fragment["role"] == "libraries"
            ],
        }
    return dict(sorted(targets.items()))


def inventory(builds):
    targets = {
        label: configured_targets(build, source, arch)
        for label, (build, source, arch) in builds.items()
    }
    memberships = defaultdict(dict)
    for label, configured in targets.items():
        for target, details in configured.items():
            for path in details["sources"]:
                memberships[path].setdefault(label, []).append(target)

    game_inputs = []
    for path in game_sources():
        relative = path.relative_to(ROOT).as_posix()
        record = {"path": relative, "kind": SOURCE_KINDS[path.suffix], "targets": memberships[relative]}
        if relative in REPLACEMENTS:
            record["replacement_paths"] = REPLACEMENTS[relative]
        game_inputs.append(record)
    return {"game_inputs": game_inputs, "configured_targets": targets}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--win32", type=Path, default=ROOT / "build/v145-win32")
    parser.add_argument("--x64", type=Path, default=ROOT / "build/v145-x64")
    parser.add_argument("--prepare", action="store_true", help="request the CMake data before configuring")
    parser.add_argument("--output", type=Path, help="write the JSON inventory to this file")
    args = parser.parse_args()
    worker = args.x64 / "yr_bink_worker_x86-prefix/src/yr_bink_worker_x86-build"
    builds = {
        "Win32": (args.win32, ROOT, "Win32"),
        "x64": (args.x64, ROOT, "x64"),
        "Bink worker": (worker, ROOT / "modern/bink", "Win32"),
    }
    try:
        if args.prepare:
            for build, _, _ in builds.values():
                query = build / ".cmake/api/v1/query"
                query.mkdir(parents=True, exist_ok=True)
                for name in ("cache-v2", "codemodel-v2"):
                    (query / name).touch(exist_ok=True)
            return

        report = json.dumps(inventory(builds), indent=2) + "\n"
        if args.output:
            args.output.write_text(report, encoding="utf-8")
        else:
            print(report, end="")
    except (KeyError, OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
