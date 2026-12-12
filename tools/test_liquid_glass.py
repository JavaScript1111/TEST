#!/usr/bin/env python3
"""Structural regression checks for ordered, persistent liquid-glass buttons."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


def require(path: str, *needles: str) -> None:
    body = text(path)
    for needle in needles:
        assert needle in body, f"{path}: missing {needle!r}"


def main() -> int:
    require(
        "assets/shaders/glass.frag",
        "textureSize(u_tex, 0)",
        "gl_FragCoord.xy",
        "vec2( 4.0,  0.0)",
        "vec2(-4.0,  0.0)",
        "vec3 purple_pink = vec3(0.86, 0.18, 0.72)",
        "out_color = vec4(glass, 0.86 * v_col.a)",
    )
    require("src/engine/graphics/types.inc", "DS_CMD_GLASS")
    require("src/engine/graphics/lifecycle.inc", "push(DS_CMD_GLASS)")
    require(
        "src/engine/graphics/vulkan_record.inc",
        "ds_spirv_glass_frag",
        "ds_vk_record_glass_snapshot",
        "vkCmdCopyImage(cmd, vk_off_image",
        "vk_renderpass_load",
        "vk_pipe_glass",
        "GeoBatch glass_union",
        "pipe == 3 && !glass_initialized",
    )
    require(
        "src/engine/graphics/vulkan_present.inc",
        "wanted_glass",
        "!vk_liquid_glass_active",
        "optimized liquid glass",
    )
    require(
        "src/platform/pc/pc_record.inc",
        "pc_draw_glass",
        "pc_glass_snapshot",
        "for (int s = 0; s < 9; s++)",
        "pc_blend_pixel(&row[x]",
        "case DS_CMD_GLASS",
    )
    require(
        "src/game/core/ui.inc",
        "if (liquid_glass == 1)",
        "ui_alpha_color(RGB(0,0,0), 0.20 * face_alpha)",
        "ds_gfx_glass",
    )
    require("src/game/state/create/ui/layout.inc", "SETTINGS_ROWS = 7")
    require(
        "src/game/ui/menu_screens.inc",
        "tr_liquid_glass_toggle()",
        "settings_row_y(5)",
        "settings_row_y(6)",
    )
    require(
        "src/game/ui/menu_input.inc",
        "liquid_glass = 1 - liquid_glass",
        "ds_graphics_set_liquid_glass",
        "if (row == 6)",
    )
    require(
        "src/engine/network/settings_storage.inc",
        'sscanf(line, "glass %d"',
        'glass %d\\nlegal %d\\n',
        "net_load_glass_mode",
        "net_save_glass_mode",
    )
    print("liquid glass: vivid purple-pink tint, shared Vulkan snapshot, 9-tap blur, optimized path and persistence present")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
