#!/usr/bin/env python3
"""Verify the intentionally small Android settings contract.

This is a source-level guard, not a UI screenshot test. It proves that the
phone card surface contains only the reviewed player choices, that graphics has
one LOW/MEDIUM/HIGH selector, and that controls hidden from the phone were
retained in the desktop bodies rather than deleted.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path


PHONE_CVARS = {
    1: set(),
    2: {
        "audio_enable_creak",
        "audio_enable_efx",
        "audio_master_volume",
        "audio_menu_music",
    },
    3: {
        "sim_gearbox_mode",
        "sim_quickload_dialog",
        "sim_races_enabled",
        "sim_realistic_commands",
        "sim_replay_enabled",
        "sim_spawn_running",
        "sim_tuning_enabled",
    },
    4: {
        "gfx_speedo_imperial",
        "gfx_surveymap_icons",
        "ui_mobile_ui_scale",
        "ui_show_live_repair_controls",
        "ui_show_vehicle_buttons",
    },
    5: {
        "app_disable_online_api",
        "app_screenshot_format",
        "app_skip_main_menu",
    },
}

SECTION_NAMES = {
    1: "Graphics",
    2: "Audio",
    3: "Gameplay",
    4: "Interface",
    5: "General",
}

RETAINED_DESKTOP_CONTROLS = {
    "DrawGraphicsSettings": {
        "gfx_shadow_type",
        "gfx_shadow_quality",
        "gfx_texture_filter",
        "gfx_anisotropy",
        "gfx_vegetation_mode",
        "gfx_envmap_rate",
        "gfx_fov_external_default",
    },
    "DrawAudioSettings": {
        "audio_device_name",
        "audio_doppler_factor",
        "audio_efx_reverb_engine",
        "audio_enable_obstruction",
        "audio_enable_occlusion",
        "audio_enable_directed_sounds",
    },
    "DrawGameplaySettings": {
        "sim_replay_length",
        "sim_replay_stepping",
        "sim_no_self_collisions",
        "sim_no_collisions",
    },
    "DrawUiSettings": {
        "ui_dashboard_cinecam",
        "ui_always_show_fullsize",
        "gfx_declutter_map",
    },
    "DrawUiPresetCombo": {
        "ui_preset",
    },
    "DrawGeneralSettings": {
        "app_language",
        "app_country",
        "app_extra_mod_path",
        "app_async_physics",
    },
}


def extract_braced(text: str, marker: str) -> str:
    marker_pos = text.find(marker)
    if marker_pos < 0:
        raise ValueError(f"marker not found: {marker}")
    open_pos = text.find("{", marker_pos + len(marker))
    if open_pos < 0:
        raise ValueError(f"opening brace not found after: {marker}")

    depth = 0
    for pos in range(open_pos, len(text)):
        if text[pos] == "{":
            depth += 1
        elif text[pos] == "}":
            depth -= 1
            if depth == 0:
                return text[open_pos + 1 : pos]
    raise ValueError(f"closing brace not found after: {marker}")


def cvars(text: str) -> set[str]:
    return set(re.findall(r"App::((?:app|audio|sim|gfx|ui|io|diag)_[A-Za-z0-9_]+)", text))


def fail(errors: list[str], message: str) -> None:
    errors.append(message)


def verify(root: Path) -> list[str]:
    errors: list[str] = []
    settings_path = root / "source/main/gui/panels/GUI_GameSettings.cpp"
    menu_path = root / "source/main/gui/panels/GUI_MobileMenu.cpp"
    quality_path = root / "source/main/gfx/GfxQuality.cpp"

    settings = settings_path.read_text(encoding="utf-8")
    menu = menu_path.read_text(encoding="utf-8")
    quality = quality_path.read_text(encoding="utf-8")

    try:
        phone_cards = extract_braced(settings, "bool GameSettings::DrawSectionCards")
    except ValueError as exc:
        return [str(exc)]

    for section, expected in PHONE_CVARS.items():
        try:
            body = extract_braced(phone_cards, f"if (section == {section})")
        except ValueError as exc:
            fail(errors, str(exc))
            continue
        actual = cvars(body)
        missing = sorted(expected - actual)
        unexpected = sorted(actual - expected)
        if missing or unexpected:
            fail(
                errors,
                f"{SECTION_NAMES[section]} phone controls drifted: "
                f"missing={missing or 'none'}, unexpected={unexpected or 'none'}",
            )

    if 'const char* NAMES[3] = { "LOW", "MEDIUM", "HIGH" };' not in quality:
        fail(errors, "central graphics preset names are not exactly LOW/MEDIUM/HIGH")
    if "GfxQualityNames(), 3" not in phone_cards:
        fail(errors, "phone Graphics does not render exactly the three central presets")

    selector_count = 0
    for path in (root / "source/main/gui").rglob("*.cpp"):
        selector_count += path.read_text(encoding="utf-8").count("ApplyGfxQualityPreset(")
    if selector_count != 1:
        fail(errors, f"expected one phone-facing graphics quality selector; found {selector_count}")

    for function_name, required in RETAINED_DESKTOP_CONTROLS.items():
        try:
            body = extract_braced(settings, f"void GameSettings::{function_name}")
        except ValueError as exc:
            fail(errors, str(exc))
            continue
        missing = sorted(required - cvars(body))
        if missing:
            fail(errors, f"{function_name} no longer retains hidden controls: {missing}")

    try:
        rail = extract_braced(menu, "const RailItem RAIL[]")
        entries = re.findall(r'\{(nullptr|"[^"]+"),\s*"([^"]+)"\}', rail)
        current_group = ""
        game_labels: list[str] = []
        for group_token, label in entries:
            if group_token != "nullptr":
                current_group = group_token.strip('"')
            if current_group == "GAME":
                game_labels.append(label)
        expected_labels = ["Controls", "Graphics", "Audio", "Gameplay", "Interface", "General"]
        if game_labels != expected_labels:
            fail(errors, f"phone GAME rail drifted: expected {expected_labels}, found {game_labels}")
    except ValueError as exc:
        fail(errors, str(exc))

    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="repository root (defaults to the script's repository)",
    )
    args = parser.parse_args()
    errors = verify(args.root.resolve())
    if errors:
        print("Mobile settings contract: FAIL", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1

    counts = ", ".join(
        f"{SECTION_NAMES[section]}={len(PHONE_CVARS[section])}"
        for section in sorted(PHONE_CVARS)
    )
    print(f"Mobile settings contract: PASS ({counts}; one LOW/MEDIUM/HIGH selector)")
    print("Advanced controls remain in desktop/configuration paths.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
