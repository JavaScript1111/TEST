#!/usr/bin/env python3
"""Static guardrails for the app-owned Android gameplay recorder."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JAVA = ROOT / "platform/android/java/com/cb4/GameActivity.java"
SERVICE = ROOT / "platform/android/java/com/cb4/RecordingService.java"
MANIFEST = ROOT / "platform/android/AndroidManifest.xml"
RECORDING = ROOT / "src/game/ui/recording.inc"
BATTLE = ROOT / "src/game/combat/battle_render.inc"
ONLINE = ROOT / "src/game/combat/battle_events_input.inc"
ENGINE = ROOT / "src/game/core/engine.inc"


def require(text: str, fragment: str, label: str) -> None:
    if fragment not in text:
        raise AssertionError(f"{label}: missing {fragment!r}")


def forbid(text: str, fragment: str, label: str) -> None:
    if fragment in text:
        raise AssertionError(f"{label}: forbidden {fragment!r}")


def main() -> int:
    java = JAVA.read_text(encoding="utf-8")
    manifest = MANIFEST.read_text(encoding="utf-8")
    recording = RECORDING.read_text(encoding="utf-8")
    battle = BATTLE.read_text(encoding="utf-8")
    online = ONLINE.read_text(encoding="utf-8")
    engine = ENGINE.read_text(encoding="utf-8")

    # No Android display-capture consent, mirrored display, or projection service.
    for token in ("MediaProjection", "createScreenCaptureIntent", "VirtualDisplay"):
        forbid(java, token, "GameActivity")
    forbid(manifest, "FOREGROUND_SERVICE_MEDIA_PROJECTION", "AndroidManifest")
    forbid(manifest, "RecordingService", "AndroidManifest")
    if SERVICE.exists():
        raise AssertionError("obsolete RecordingService.java still exists")

    # Frames originate in the app window and receive explicit monotonic encoder PTS.
    require(java, "PixelCopy.request(getWindow()", "GameActivity")
    require(java, "EGLExt.eglPresentationTimeANDROID", "GameActivity")
    require(java, "copyFrameToRecorder(System.nanoTime())", "GameActivity")
    require(java, "RECORDING_FRAME_NS", "GameActivity")

    # Countdown/start do not change the visible game. Only active encoder frames
    # move joystick/action artwork to the player-only secure layer.
    require(
        recording,
        "return recording_phase == RECORDING_ACTIVE || recording_phase == RECORDING_STOPPING;",
        "recording state",
    )
    require(battle, "ds_recording_controls(state, 35, packed);", "control mirror")
    require(battle, "state[27] = (float)ui_battle_controls_alpha();", "control opacity")
    require(battle, "state[28] = (float)ds_gfx_winter_font();", "control font")
    require(battle, "draw_battle_back();", "Back control")

    # Recording must not hide chat or moderation UI from the player.
    forbid(online, "if (recording_clean_view() == 0) draw_chat();", "online chat")
    require(online, "draw_chat();", "online chat")
    forbid(engine, "if (recording_clean_view() == 0) admin_draw();", "admin UI")
    require(engine, "admin_draw();", "admin UI")

    print("Android recorder: app-owned source, monotonic PTS, stable live UI OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
