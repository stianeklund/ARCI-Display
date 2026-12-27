#!/usr/bin/env python3
"""Apply our patches to managed components.

Run after `idf.py set-target` or a fresh clone. ESP32-P4 does not compile without
these patches; ESP32-S3 does not need them. Checked against ESP-IDF 6.1.1.

Usage:
    python patches/apply_patches.py
"""

import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
MANAGED = PROJECT_ROOT / "managed_components"


def apply_replacements(component_dir: Path, replacements: list) -> bool:
    """Apply a list of (file, old_str, new_str) replacements."""
    all_ok = True
    for rel_path, old_str, new_str in replacements:
        target = component_dir / rel_path
        if not target.exists():
            print(f"  SKIP: {rel_path} not found")
            all_ok = False
            continue

        content = target.read_text(encoding="utf-8")

        if old_str not in content:
            if new_str in content:
                print(f"  OK:   {rel_path} (already patched)")
                continue
            print(f"  FAIL: {rel_path} (original text not found)")
            all_ok = False
            continue

        content = content.replace(old_str, new_str, 1)
        target.write_text(content, encoding="utf-8")
        print(f"  OK:   {rel_path}")

    return all_ok


# ── waveshare/esp_lcd_hx8394 v1.0.3 ────────────────────────────────────────
# IDF 6.0: esp_lcd_panel_dev_config_t.color_space renamed to .rgb_ele_order
HX8394_REPLACEMENTS = [
    (
        "esp_lcd_hx8394.c",
        "switch (panel_dev_config->color_space)",
        "switch (panel_dev_config->rgb_ele_order)",
    ),
]

# ── espressif/esp_hosted v3.1.0 ─────────────────────────────────────────────
# The factory firmware of the board's ESP32-C6 does not report its SDIO mode. The driver then expects one packet per
# read, but that firmware sends several at once, and the first burst stops all reception for good. Unknown counts as
# streaming with an unknown size, for which the driver has buffers that grow.
ESP_HOSTED_REPLACEMENTS = [
    (
        "host/mcu/eh_host_mcu_transport/src/eh_host_mcu_transport_init_event.c",
        "if (s_slave_sdio_streaming_mode && !slave_tx_q_size &&",
        "if ((s_slave_sdio_streaming_mode || !saw_sdio_mode_tlv) && !slave_tx_q_size &&",
    ),
]

PATCHES = [
    (
        "waveshare__esp_lcd_hx8394",
        HX8394_REPLACEMENTS,
        "IDF 6.0: color_space -> rgb_ele_order",
    ),
    (
        "espressif__esp_hosted",
        ESP_HOSTED_REPLACEMENTS,
        "receive bursts from co-processor firmware that does not report its SDIO mode",
    ),
]


def main():
    all_ok = True
    print("Applying ESP-IDF 6.x compatibility patches...")
    print(f"Project root: {PROJECT_ROOT}\n")

    for component_name, replacements, description in PATCHES:
        component_dir = MANAGED / component_name
        print(f"[{component_name}] {description}")

        if not component_dir.exists():
            print("  SKIP: component not found (not needed for this target?)\n")
            continue

        if not apply_replacements(component_dir, replacements):
            all_ok = False
        print()

    if all_ok:
        print("All patches applied successfully.")
    else:
        print("Some patches failed - check output above.", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
