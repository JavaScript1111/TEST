#!/usr/bin/env python3
"""Headless PC build, rendering, input, combat, and network integration tests."""

from __future__ import annotations

import argparse
import json
import re
import shutil
import socket
import struct
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build" / "pc"
BINARY = BUILD / "cb4_headless"
SCRATCH = BUILD / "test_pc"
FAKE_PORT = 18779
FAILED: list[str] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    print(f"  {'ok  ' if ok else 'FAIL'} {name}" + (f" - {detail}" if detail and not ok else ""))
    if not ok:
        FAILED.append(name)


def run(command: list[str], cwd: Path = ROOT, timeout: int = 600) -> subprocess.CompletedProcess:
    return subprocess.run(command, cwd=cwd, capture_output=True, text=True, timeout=timeout)


def free_port() -> int:
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def build(fake_url: str) -> None:
    print("== 1. Сборка ==")
    result = run(
        [
            sys.executable,
            "tools/build_pc.py",
            "--linux",
            "--no-assets",
            "--firebase",
            fake_url,
            "--data-path",
            str(SCRATCH / "home"),
        ]
    )
    check("tools/build_pc.py собрал харнесс", result.returncode == 0, result.stderr[-2000:])
    check("бинарник на месте и непустой", BINARY.is_file() and BINARY.stat().st_size > 200_000)


def stage_assets() -> Path:
    """The APK staging layout (textures/, fonts/, sounds/) is what the game
    reads on both platforms; the harness gets its own copy."""
    assets = SCRATCH / "assets"
    if not (assets / "grass.png").is_file():
        shutil.rmtree(assets, ignore_errors=True)
        result = run([sys.executable, "stage_assets.py", "assets", str(assets)])
        check("ресурсы подготовлены stage_assets.py", result.returncode == 0, result.stderr[-1500:])
    return assets


def harness(assets: Path, data: Path, args: list[str]) -> subprocess.CompletedProcess:
    shutil.rmtree(data, ignore_errors=True)
    data.mkdir(parents=True, exist_ok=True)
    return run([str(BINARY), "--headless", "--verbose", "--size", "540x960", "--assets", str(assets),
                "--data", str(data), *args])


def parse_reports(stdout: str) -> dict[int, dict[str, str]]:
    reports: dict[int, dict[str, str]] = {}
    for line in stdout.splitlines():
        match = re.match(r"frame (\d+): (.*)", line)
        if not match:
            continue
        fields = dict(part.split("=", 1) for part in match.group(2).split() if "=" in part)
        reports[int(match.group(1))] = fields
    return reports


def read_bmp(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    width, height = struct.unpack_from("<ii", data, 18)
    offset = struct.unpack_from("<I", data, 10)[0]
    stride = (width * 3 + 3) // 4 * 4
    return width, height, data[offset : offset + stride * height]


def bmp_colors(pixels: bytes, width: int, height: int, step: int = 3) -> dict[bytes, int]:
    stride = (width * 3 + 3) // 4 * 4
    colors: dict[bytes, int] = {}
    for y in range(0, height, step):
        row = pixels[y * stride : (y + 1) * stride]
        for x in range(0, width, step):
            color = row[x * 3 : x * 3 + 3]
            colors[color] = colors.get(color, 0) + 1
    return colors


def test_pixels(assets: Path) -> None:
    print("\n== 2. Растеризатор: известные фигуры ==")
    shot = SCRATCH / "gfx.bmp"
    result = harness(assets, SCRATCH / "gfx_home", ["--gfx-test", "--dump", f"0:{shot}"])
    check("тестовая сцена нарисована", result.returncode == 0 and shot.is_file(), result.stderr[-1500:])
    if not shot.is_file():
        return
    width, height, pixels = read_bmp(shot)
    stride = (width * 3 + 3) // 4 * 4

    def pixel(x: int, y: int) -> str:
        row = pixels[(height - 1 - y) * stride : (height - y) * stride]  # BMP is bottom-up
        blue, green, red = row[x * 3], row[x * 3 + 1], row[x * 3 + 2]  # and stores B,G,R
        return f"{red:02x}{green:02x}{blue:02x}"

    check("фон залит цветом bg_screen", pixel(5, 5) == "1a1a2e", pixel(5, 5))
    check("прямоугольник нужного цвета", pixel(60, 40) == "e94560", pixel(60, 40))
    check("круг (треугольники) залит", pixel(240, 90) == "00ff00", pixel(240, 90))
    check("скруглённый прямоугольник залит", pixel(60, 330) == "3366ff", pixel(60, 330))
    check("текст отрисован глифами", any(c not in (b"\x1a\x1a\x2e", b"\x00\x00\x00") for c in
                                         bmp_colors(pixels[420 * stride : 470 * stride], width, 108)))


def local_account_taps(nick: str = "LocalCube") -> list[str]:
    """Dismiss the startup warning and create a local profile on ST_LOGIN."""
    return [
        "--touch", "220:360:686:0", "--touch", "223:360:686:1",   # accept warning -> ST_LOGIN
        "--touch", "345:380:898:0", "--touch", "348:380:898:1",   # switch to local account mode
        "--touch", "352:270:355:0", "--touch", "355:270:355:1",   # focus nick field
        "--type", f"357:{nick}",
        "--touch", "365:270:431:0", "--touch", "368:270:431:1",   # create local profile -> ST_LOBBY
    ]


def test_menu_and_battle(assets: Path) -> None:
    print("\n== 3. Меню и бой ==")
    shot = SCRATCH / "battle.bmp"
    result = harness(
        assets,
        SCRATCH / "play",
        [
            "--frames", "1050",
            *local_account_taps(),
            "--touch", "400:270:336:0", "--touch", "403:270:336:1",   # Play
            "--touch", "460:270:407:0", "--touch", "463:270:407:1",   # Solo (countdown runs ~485..665)
            "--report", "236",
            "--report", "396",
            "--report", "430",
            "--report", "675",
            "--stick", "680:0:-1", "--stick", "740:0:0",              # walk up after countdown
            "--report", "745",
            # Sweep 4 directions when the bot closes into melee range (spawn_enemy angle is random)
            "--stick", "830:0:-1", "--atk", "832:1", "--atk", "836:0",
            "--stick", "865:1:0",  "--atk", "867:1", "--atk", "871:0",
            "--stick", "900:0:1",  "--atk", "902:1", "--atk", "906:0",
            "--stick", "935:-1:0", "--atk", "937:1", "--atk", "941:0",
            "--stick", "945:0:0",
            "--dump", f"960:{shot}",
            "--report", "980",
            "--report", "1030",
        ],
    )
    check("игра дошла до конца без ошибок", result.returncode == 0, result.stderr[-2000:])
    reports = parse_reports(result.stdout)
    after_consent = reports.get(236, {})
    lobby = reports.get(396, {})
    check("согласие принято, открыт выбор аккаунта и вход в лобби",
          after_consent.get("state") == "7" and lobby.get("state") == "0",
          f"236={after_consent}, 396={lobby}")
    modes = reports.get(430, {})
    check("«Играть» открывает выбор режима", modes.get("state") == "2", str(modes))
    walked = reports.get(745, {})
    battle = reports.get(980, {})
    before_punch = reports.get(675, {})
    check("бой начался (ST_SOLO)", battle.get("state") == "1" and battle.get("battle") == "1", str(battle))
    check("игрок жив и двигается стиком",
          float(walked.get("y", "999") or 999) < float(before_punch.get("y", "0") or 0) - 20,
          f"до {before_punch.get('y')}, после {walked.get('y')}")
    check(
        "удар дошёл до врага",
        float(battle.get("foe", "inf")) < float(before_punch.get("foe", "-inf")),
        f"до удара {before_punch.get('foe')}, после {battle.get('foe')}",
    )
    check("в бою не было ошибок JS-хуков", battle.get("error") == "0", str(battle))
    end = reports.get(1030, {})
    check(
        "враг отвечает (игрок получает урон)",
        float(end.get("hp", "inf")) < float(before_punch.get("hp", "inf")),
        f"до боя {before_punch.get('hp')}, к кадру 1030 {end.get('hp')}",
    )
    check("кадр боя сохранён", shot.is_file() and shot.stat().st_size > 100_000)
    if shot.is_file():
        width, height, pixels = read_bmp(shot)
        colors = bmp_colors(pixels, width, height, 5)
        check("кадр боя не пустой (много цветов)", len(colors) > 50, f"{len(colors)} цветов")


def test_controls(assets: Path) -> None:
    """PC keys: E activates the quick dash, Q does not touch the screen for a
    class with no super.

    The ladder of taps leads into a solo fight with the ordinary cube (it has no
    super). Q used to press empty screen, the game read that as the stick and
    teleported the player into the corner of the arena.
    """
    print("\n== 3b. PC controls (mouse / dash / super) ==")
    start = [
        *local_account_taps(),
        "--touch", "400:270:336:0", "--touch", "403:270:336:1",   # Play
        "--touch", "460:270:407:0", "--touch", "463:270:407:1",   # Solo
        "--stick", "590:0:-1", "--stick", "595:0:0",              # face enemy so shield covers front
    ]

    def play(name: str, extra: list[str]) -> dict[int, dict[str, str]]:
        result = harness(
            assets,
            SCRATCH / name,
            ["--frames", "900", *start, "--report", "600", "--report", "800", *extra],
        )
        return parse_reports(result.stdout)

    plain = play("ctl_plain", [])
    dashed = play("ctl_dash", ["--dash", "680:1", "--dash", "681:0"])
    check(
        "E activates the quick dash instead of a held block",
        float(dashed.get(800, {}).get("x", "-inf")) != float(plain.get(800, {}).get("x", "inf"))
        or float(dashed.get(800, {}).get("y", "-inf")) != float(plain.get(800, {}).get("y", "inf")),
        f"without E ({plain.get(800, {}).get('x')},{plain.get(800, {}).get('y')}), "
        f"with dash ({dashed.get(800, {}).get('x')},{dashed.get(800, {}).get('y')})",
    )
    check("E never raises the old guard", dashed.get(800, {}).get("block") == "0", str(dashed.get(800, {})))
    super_run = play("ctl_super", ["--super", "700:1", "--super", "720:0"])
    check(
        "Q does not move a player whose class has no super",
        super_run.get(800, {}).get("x") == plain.get(800, {}).get("x")
        and super_run.get(800, {}).get("y") == plain.get(800, {}).get("y"),
        f"without Q {plain.get(800, {}).get('x')},{plain.get(800, {}).get('y')}; "
        f"with Q {super_run.get(800, {}).get('x')},{super_run.get(800, {}).get('y')}",
    )


def test_walk_feel(assets: Path) -> None:
    """The cube ramps up and stops in about 0.08 s instead of tearing off.

    A released stick used to stop the cube in the same frame; now the speed fades
    over walk_stop_time and the ramp takes walk_accel_time, both 0.08 s. Checked
    from the per-frame reports: the first frame after the press moves much less
    than a steady walk, and after the release the cube still moves for a few
    frames and then stands.
    """
    print("\n== 3c. Cube ramp up and brake ==")
    start = [
        *local_account_taps(),
        "--touch", "400:270:336:0", "--touch", "403:270:336:1",
        "--touch", "460:270:407:0", "--touch", "463:270:407:1",
    ]
    events = ["--frames", "860", *start, "--stick", "700:1:0"]
    events += [item for frame in range(700, 741) for item in ("--report", str(frame))]
    events += ["--stick", "740:0:0"]
    events += [item for frame in range(741, 761) for item in ("--report", str(frame))]
    reports = parse_reports(harness(assets, SCRATCH / "walk", events).stdout)

    def x(frame: int) -> float:
        return float(reports.get(frame, {}).get("x", "nan"))

    steady = x(739) - x(738)                  # steady walk, px per frame
    first = x(701) - x(700)                   # the first frame after the press
    check("the cube starts softly instead of jumping to full speed",
          0 < first < steady * 0.5, f"first frame {first:.2f} px, steady {steady:.2f} px")
    ramp = next((f for f in range(700, 740) if x(f) - x(f - 1) > steady * 0.9), None)
    check("the ramp takes about 0.08-0.15 s",
          ramp is not None and 4 <= ramp - 700 <= 10,
          f"full speed on frame {ramp} ({(ramp - 700) / 60 if ramp else -1:.3f} s)")

    moved = [f for f in range(741, 761) if x(f) > x(f - 1) + 0.01]
    stop = max(moved) if moved else 740
    check("after the release the cube stops in about 0.08 s",
          3 <= stop - 740 <= 8, f"stopped after {(stop - 740 + 1) / 60:.3f} s")
    check("after stopping the cube stands still",
          abs(x(760) - x(stop)) < 0.01, f"{x(stop):.2f} -> {x(760):.2f}")


def fake_request(path: str, body: bytes | None = None, method: str = "GET") -> bytes:
    url = f"http://127.0.0.1:{FAKE_PORT}{path}"
    request = urllib.request.Request(url, body, {"Content-Type": "application/json"}, method=method)
    with urllib.request.urlopen(request, timeout=5) as response:
        return response.read()


def harness_async(assets: Path, data: Path, args: list[str], progress: str = "") -> subprocess.Popen:
    """Same command as harness(), but left running so two clients can meet."""
    shutil.rmtree(data, ignore_errors=True)
    data.mkdir(parents=True, exist_ok=True)
    if progress:
        (data / "progress.dat").write_text(progress, encoding="utf-8")
    return subprocess.Popen(
        [str(BINARY), "--headless", "--verbose", "--pace-ms", "16", "--size", "540x960",
         "--assets", str(assets), "--data", str(data), *args],
        cwd=ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )


def test_brick_online(assets: Path) -> None:
    """Online fight: ebuC's projectile syncs and damages the opponent."""
    print("\n== 3j. ebuC's brick in an online fight ==")
    room = f"brk{int(time.time()) % 100000}"
    nick = f"brk{int(time.time()) % 100000}"
    taps = [
        "--touch", "220:360:686:0", "--touch", "223:360:686:1",
        "--touch", "400:270:558:0", "--touch", "403:270:558:1",
    ]
    with fake_server():
        thrower = harness_async(
            assets,
            SCRATCH / "brick_net_a",
            ["--frames", "2400", *taps, "--login", "500:Dimasi4ek229:admin",
             "--class", "600:3", "--room", f"900:{room}:1",
             "--report", "1500",
             # turn diagonally and press ebuC's second super pad (292,690): fires immediately
             "--stick", "1580:-0.7:-0.7", "--stick", "1592:0:0",
             "--touch", "1600:292:690:0:7", "--touch", "1608:292:690:1:7",
             "--report", "1615", "--report", "1750", "--report", "2000", "--report", "2300"],
        )
        time.sleep(0.5)
        victim = harness_async(
            assets,
            SCRATCH / "brick_net_b",
            ["--frames", "2400", *taps, "--login", "500:" + nick + ":pass1234",
             "--room", f"960:{room}:0",
             "--report", "1500", "--report", "1630", "--report", "1720", "--report", "1850", "--report", "2300"],
        )
        out_a, err_a = thrower.communicate(timeout=500)
        out_b, err_b = victim.communicate(timeout=500)
    rep_a = parse_reports(out_a)
    rep_b = parse_reports(out_b)
    a1500, a1615 = rep_a.get(1500, {}), rep_a.get(1615, {})
    b1500, b2300 = rep_b.get(1500, {}), rep_b.get(2300, {})
    seen = [rep_b.get(f, {}).get("rbricks") for f in (1630, 1720, 1850, 2300)]
    bounces_max = max(float(rep_a.get(f, {}).get("bounces", "0")) for f in (1615, 1750, 2000))
    check("метатель в онлайне", a1500.get("state") == "5" and a1500.get("battle") == "1", str(a1500))
    check("второй игрок в том же бою", b1500.get("state") == "5" and b1500.get("battle") == "1", str(b1500))
    check("вторая кнопка ульты сразу запускает снаряд в онлайне", a1615.get("ball") == "1", str(a1615))
    check("кирпич улетел в онлайне",
          ("magic projectile thrown" in err_a or "brick thrown" in err_a) and bounces_max > 0,
          f"bounces={bounces_max} / {err_a[-400:]}")
    check("другой игрок видит кирпич", "1" in seen, f"rbricks по кадрам: {seen}")
    check(
        "кирпич снял здоровье второму игроку",
        float(b2300.get("hp", "nan")) < float(b1500.get("hp", "nan")),
        f"до {b1500.get('hp')}, после {b2300.get('hp')} / {err_b[-300:]}",
    )


def test_codecracker_online(assets: Path) -> None:
    """Non-admin buys CodeCracker for 550 cups and fights with it in an online room."""
    print("\n== 3k. CodeCracker for everyone in an online fight ==")
    stamp = int(time.time()) % 100000
    room = f"ccr{stamp}"
    buyer_nick = f"ccb{stamp}"
    victim_nick = f"ccv{stamp}"
    taps = [
        "--touch", "220:360:686:0", "--touch", "223:360:686:1",
        "--touch", "400:270:558:0", "--touch", "403:270:558:1",
    ]
    with fake_server():
        buyer = harness_async(
            assets,
            SCRATCH / "cc_net_a",
            ["--frames", "2200", *taps, f"--login", f"500:{buyer_nick}:pass1234",
             "--class", "720:6", "--room", f"900:{room}:1",
             "--report", "1500",
             "--stick", "1520:1:0",
             "--super", "1650:1", "--super", "1655:0",
             "--report", "1700", "--report", "2050"],
            progress="575 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n",
        )
        time.sleep(0.5)
        victim = harness_async(
            assets,
            SCRATCH / "cc_net_b",
            ["--frames", "2200", *taps, f"--login", f"500:{victim_nick}:pass1234",
             "--room", f"960:{room}:0",
             "--report", "1500",
             "--stick", "1520:1:0",
             "--report", "1640", "--report", "2050"],
        )
        out_a, err_a = buyer.communicate(timeout=500)
        out_b, err_b = victim.communicate(timeout=500)
        login = json.dumps({"email": "dimasi4ek229@cb4.game", "password": "admin|cb4v1"}).encode()
        token = json.loads(fake_request("/v1/accounts:signInWithPassword?key=K", login, "POST"))["idToken"]
        cloud_user = json.loads(fake_request(f"/users/{buyer_nick}.json?auth={token}").decode())
    rep_a = parse_reports(out_a)
    rep_b = parse_reports(out_b)
    a1500, a2050 = rep_a.get(1500, {}), rep_a.get(2050, {})
    b1500, b1640, b2050 = rep_b.get(1500, {}), rep_b.get(1640, {}), rep_b.get(2050, {})
    check(
        "обычный игрок купил CodeCracker за 550 кубков и сохранил в облако",
        isinstance(cloud_user, dict)
        and cloud_user.get("codecracker") == 1
        and cloud_user.get("cls") == 6
        and cloud_user.get("cups") in (25, 30),
        str(cloud_user),
    )
    check(
        "обычный игрок вошёл в онлайн-бой за CodeCracker (cls=6, hp=16)",
        a1500.get("state") == "5" and a1500.get("battle") == "1"
        and a1500.get("cls") == "6" and abs(float(a1500.get("hp", "0")) - 16.0) < 0.01,
        f"{a1500} / {err_a[-300:]}",
    )
    check(
        "второй игрок в той же комнате",
        b1500.get("state") == "5" and b1500.get("battle") == "1",
        f"{b1500} / {err_b[-300:]}",
    )
    check(
        "ульта CodeCracker в онлайне наносит урон сопернику при касании",
        float(b2050.get("hp", "nan")) < float(b1640.get("hp", "nan")),
        f"до ульты {b1640.get('hp')}, после {b2050.get('hp')} / {err_b[-300:]}",
    )
    check("в онлайне за CodeCracker нет ошибок", a2050.get("error") == "0" and b2050.get("error") == "0", f"{a2050} / {b2050}")


def fake_signs_in() -> bool:
    """The fake remembers every account it handed out, so a server left over
    from an older run can hold a password the game no longer sends. A sign-up
    with a throwaway address tells a live server from a stale one."""
    body = json.dumps({"email": f"probe{time.time()}@cb4.game", "password": "probe"}).encode()
    request = urllib.request.Request(
        f"http://127.0.0.1:{FAKE_PORT}/v1/accounts:signUp?key=K",
        data=body,
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(request, timeout=5) as response:
            return response.status == 200
    except Exception:
        return False


class fake_server:
    """The fake database on FAKE_PORT: started here unless a test already has
    one running, and stopped again when the block ends."""

    def __enter__(self) -> "fake_server":
        self.process = None
        if wait_port(FAKE_PORT, timeout=0.3) and fake_signs_in():
            return self
        if wait_port(FAKE_PORT, timeout=0.1):
            raise RuntimeError(
                f"на порту {FAKE_PORT} висит чужая подставная база со старыми паролями - перезапусти "
                "test/fake_firebase.py"
            )
        self.process = subprocess.Popen(
            [sys.executable, "test/fake_firebase.py", str(FAKE_PORT)],
            cwd=ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if not wait_port(FAKE_PORT):
            raise RuntimeError("подставная база не поднялась")
        return self

    def __exit__(self, *_exc) -> None:
        if self.process:
            self.process.terminate()
            self.process.wait(timeout=5)


def login_taps() -> list[str]:
    """Consent, the account screen and the admin sign-in, in one line."""
    return [
        "--touch", "220:360:686:0", "--touch", "223:360:686:1",
        "--touch", "400:270:558:0", "--touch", "403:270:558:1",
        "--login", "450:Dimasi4ek229:admin",
    ]


def test_multitouch(assets: Path) -> None:
    """Four fingers at once: stick, dash, punch and an instant ball ult.

    Every control keeps its own pointer, so a finger that holds the stick does
    not take the pads away from the others. The run walks with the stick,
    taps the replacement dash pad, then punches and fires the ball with other
    fingers while the stick is still held. The old guard must never appear.
    """
    print("\n== 3e. Multi-touch: four fingers at once ==")
    with fake_server():
        result = harness(
            assets,
            SCRATCH / "multitouch",
            [
                "--frames", "1850",
                *login_taps(),
                "--class", "750:3",
                "--goto", "800:1",
                "--report", "990",
                # finger 0: the stick, walked up and tilted diagonally right-up, then centered
                "--touch", "1000:130:810:0:0", "--touch", "1010:130:745:2:0",
                "--touch", "1024:182:775:2:0", "--touch", "1030:130:810:2:0",
                # finger 1: quick dash pad at (270, 822)
                "--touch", "1040:270:822:0:1", "--touch", "1041:270:822:1:1", "--report", "1060",
                # finger 2: punch after the dash; no hidden guard may be raised
                "--touch", "1070:408:822:0:2", "--touch", "1095:408:822:1:2",
                "--report", "1100",
                # finger 3: ebuC's second super pad (292, 690) while the stick is still held
                "--touch", "1180:292:690:0:3", "--touch", "1190:292:690:1:3",
                "--report", "1181", "--report", "1400", "--report", "1750",
            ],
        )
        check("мультитач-бой без ошибок", result.returncode == 0, result.stderr[-1500:])
        reports = parse_reports(result.stdout)
        before, dashed = reports.get(990, {}), reports.get(1060, {})
        punched, fired = reports.get(1100, {}), reports.get(1181, {})
        after = reports.get(1750, {})
        check(
            "палец на стике и рывок двигают кубика вместе",
            float(dashed.get("y", "999")) < float(before.get("y", "0")),
            f"было {before.get('y')}, стало {dashed.get('y')}",
        )
        check("тап рывка не возвращает старый блок", dashed.get("block") == "0", str(dashed))
        check("удар после рывка не включает блок", punched.get("block") == "0", str(punched))
        check("шар сразу вылетает, пока стик занят", fired.get("ball") == "1", str(fired))
        check(
            "стик не сбит ультой",
            float(fired.get("y", "999")) < float(before.get("y", "0")),
            f"было {before.get('y')}, стало {fired.get('y')}",
        )
        check("кирпич улетел и погас", after.get("ball") == "0", str(after))
        check(
            "кирпич снял здоровье врагу",
            float(after.get("foe", "nan")) < float(before.get("foe", "nan")),
            f"враг {before.get('foe')} -> {after.get('foe')}",
        )


def test_ball(assets: Path) -> None:
    """ebuC's second super pad launches the ball immediately along the facing direction."""
    print("\n== 3f. Instant ebuC's ball ult ==")
    with fake_server():
        def fight(name: str, events: list[str]) -> dict[int, dict[str, str]]:
            result = harness(
                assets,
                SCRATCH / name,
                ["--frames", "1800", *login_taps(), "--class", "640:3", "--goto", "680:1",
                 "--report", "880", "--report", "900", *events],
            )
            return parse_reports(result.stdout)

        hit_foe = fight("brick_hit", [
            "--stick", "910:0.6:-0.8", "--stick", "920:0:0",  # face diagonally toward walls + foe
            "--touch", "930:292:690:0:7", "--report", "935",
            "--touch", "940:292:690:1:7",
            "--report", "1450",
        ])
        wall = fight("brick_wall", [
            "--stick", "910:0.8:0.6", "--stick", "920:0:0",   # face diagonally right-down at walls
            "--touch", "930:292:690:0:7", "--report", "935",
            "--touch", "940:292:690:1:7",
            "--report", "1120", "--report", "1700",
        ])
    base = hit_foe.get(880, {})
    instant = hit_foe.get(935, {})
    landed = hit_foe.get(1450, {})
    bounced = wall.get(1120, {})
    spent = wall.get(1700, {})
    check("без отсчёта: нажатие не включает прицел", instant.get("charge") == "0", str(instant))
    check("нажатие сразу выпускает шар", instant.get("ball") == "1", str(instant))
    check(
        "шар попал во врага",
        float(landed.get("foe", "nan")) < float(base.get("foe", "nan")),
        f"до {base.get('foe')}, после {landed.get('foe')}",
    )
    check("шар отскакивает от стен", float(bounced.get("bounces", "0")) >= 2, str(bounced))
    check("шар исчезает сам", spent.get("ball") == "0", str(spent))


def test_ult_mode_switch(assets: Path) -> None:
    """ebuC's dual super pads: primary dispenser at (408,690) and secondary ball at (292,690)."""
    print("\n== 3g. ebuC's dual super pads ==\n")
    with fake_server():
        result = harness(
            assets,
            SCRATCH / "ult_mode",
            [
                "--frames", "1800",
                *login_taps(),
                "--class", "750:3",
                "--goto", "800:1",
                "--report", "880",
                # primary super pad (408,690): deploys dispenser at once, long press charges nothing
                "--touch", "900:408:690:0:6", "--report", "940", "--touch", "960:408:690:1:6",
                "--report", "1000",
                # secondary super pad (292,690): immediately launches the ball on its own cooldown
                "--touch", "1350:292:690:0:7", "--report", "1351", "--touch", "1365:292:690:1:7",
                "--report", "1450",
            ],
        )
        check("двойные кнопки ульты без ошибок", result.returncode == 0, result.stderr[-1500:])
        reports = parse_reports(result.stdout)
        before = reports.get(880, {})
        held = reports.get(940, {})
        later = reports.get(1000, {})
        instant = reports.get(1351, {})
        flying = reports.get(1450, {})
        check("бой буКа начался без заряда", before.get("charge") == "0" and before.get("ball") == "0", str(before))
        check("первая кнопка ульты (турель) не включает заряд", held.get("charge") == "0", str(held))
        check("и через полсекунды удержания не выпускает шар", later.get("charge") == "0" and later.get("ball") == "0", str(later))
        check("вторая кнопка ульты сразу запускает шар без прицела",
              instant.get("charge") == "0" and instant.get("ball") == "1", str(instant))
        check("шар летит", flying.get("ball") == "1" or flying.get("bounces") is not None, str(flying))


def test_longer_fights(assets: Path) -> None:
    """Solo equalizes both fighters to the scaled bot HP pool; pools stay moderate."""
    print("\n== 3h. Fight length ==")
    with fake_server():
        result = harness(
            assets,
            SCRATCH / "long_fight",
            # The first frames of the fight, before anyone has landed a hit.
            ["--frames", "900", *login_taps(), "--class", "750:3", "--goto", "800:1", "--report", "815"],
        )
        frame = parse_reports(result.stdout).get(815, {})
        hp = float(frame.get("hp", "0"))
        foe = float(frame.get("foe", "0"))
        check("в соло пул здоровья умеренный (>= 16)", hp >= 16.0, f"hp={hp}")
        check("в соло пул игрока равен пулу бота (21.0)", abs(hp - foe) < 0.01 and abs(hp - 21.0) < 0.01,
              f"hp={hp}, foe={foe}")
        check("и не больше прежних раздутых пулов", hp <= 25, f"hp={hp}")
        check("у врага свой пул, тоже умеренный", 6 <= foe <= 30, f"foe={foe}")


def wait_port(port: int, timeout: float = 5.0) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return True
        except OSError:
            time.sleep(0.05)
    return False


def test_admin_commands_and_disco(assets: Path) -> None:
    """Admin banner writing, horizontal event browsing, and event zero all-off."""
    print("\n== 3m. CCP writing + scrollable event picker ==")
    with fake_server():
        result = harness(
            assets, SCRATCH / "admin_disco",
            [
                "--frames", "1150", *login_taps(),
                "--touch", "800:500:53:0", "--touch", "803:500:53:1",
                "--touch", "850:423:412:0", "--touch", "853:423:412:1",
                # Enter and publish a short admin banner from the restored write field.
                "--touch", "920:200:492:0", "--touch", "923:200:492:1",
                "--type", "925:HelloBanner",
                "--touch", "950:444:492:0", "--touch", "953:444:492:1",
                "--dump", f"970:{SCRATCH / 'ccp_admin_start.bmp'}",
                # Event 1 is the second button in the horizontal strip.
                "--touch", "980:148:598:0", "--touch", "983:148:598:1",
                # Drag to the far end and select the last event (7).
                "--touch", "1020:400:598:0", "--touch", "1023:100:598:2", "--touch", "1026:100:598:1",
                "--touch", "1040:466:598:0", "--touch", "1043:466:598:1",
                # Return to the start and use event zero as the all-events-off control.
                "--touch", "1080:100:598:0", "--touch", "1083:400:598:2", "--touch", "1086:400:598:1",
                "--report", "1090",
                "--touch", "1100:74:598:0", "--touch", "1103:74:598:1",
                "--dump", f"1120:{SCRATCH / 'ccp_admin_end.bmp'}",
                "--report", "1150",
            ],
        )
    check("CCP event-picker harness ran", result.returncode == 0, result.stderr[-1500:])
    log = result.stdout + result.stderr
    check("write field sends an admin banner", "admin banner sent:" in log and "HelloBanner" in log)
    check("event 1 launches from the horizontal strip", "admin: event 1 disco" in log and "event 1 scheduled" in log)
    check("scroll reaches the last event button", "admin: event 7 hacker raid" in log and "event 7 scheduled" in log)
    check("event zero switches all events off", "admin: all events switched off" in log and "event 0 scheduled" in log)
    end = SCRATCH / "ccp_admin_end.bmp"
    start = SCRATCH / "ccp_admin_start.bmp"
    check("admin event-picker screenshots rendered", end.is_file() and start.is_file())
    if start.is_file():
        width, height, pixels = read_bmp(start)
        stride = (width * 3 + 3) // 4 * 4
        strip = b"".join(pixels[y * stride:(y + 1) * stride] for y in range(475, min(630, height)))
        colors = bmp_colors(strip, width, min(155, height - 475), step=1)
        check("dark event buttons keep their white-outline CCP palette", colors.get(b"\x00\x00\x00", 0) > 3000,
              str(colors.get(b"\x00\x00\x00", 0)))

def test_hacker_raid_cinematic(assets: Path) -> None:
    """Event 7: ordered dummy props, delayed second console, long frozen blackout."""
    print("\n== 3n. H4c4k0r raid cinematic ==")
    with fake_server():
        result = harness(
            assets, SCRATCH / "hacker_raid",
            [
                "--frames", "12100", "--pace-ms", "1", *login_taps(),
                "--touch", "800:500:53:0", "--touch", "803:500:53:1",
                # God mode keeps the idle test pilot alive through the long scene.
                "--touch", "820:95:446:0", "--touch", "823:95:446:1",
                "--touch", "850:423:412:0", "--touch", "853:423:412:1",
                # Scroll the horizontal event strip to the end and tap event 7.
                "--wheel", "870:-5",
                "--touch", "900:466:598:0", "--touch", "903:466:598:1",
                "--touch", "950:10:10:0", "--touch", "953:10:10:1",
                "--touch", "1000:270:336:0", "--touch", "1003:270:336:1",
                "--touch", "1060:270:407:0", "--touch", "1063:270:407:1",
                # The live event is intentionally scheduled 2.5 seconds ahead;
                # pace the deterministic harness so that shared UTC deadline can pass.
                "--report", "3700",
                "--dump", f"6300:{SCRATCH / 'raid_props.bmp'}",
                "--dump", f"6600:{SCRATCH / 'raid_second_console.bmp'}",
                "--report", "10500", "--report", "10800",
                "--dump", f"10600:{SCRATCH / 'raid_blackout.bmp'}",
                "--dump", f"11300:{SCRATCH / 'raid_ban_terminal.bmp'}",
                "--report", "12000",
            ],
        )
    check("raid harness ran", result.returncode == 0, result.stderr[-1500:])
    reports = parse_reports(result.stdout)
    start = reports.get(3700, {})
    black_a, black_b = reports.get(10500, {}), reports.get(10800, {})
    end = reports.get(12000, {})
    check("event 7 is active", start.get("event") == "7", str(start))
    check("dummy disco stays silent", start.get("disco") == "0", str(start))
    check("blackout freezes the fight (no hidden damage)",
          black_a.get("finished") == "0" and black_b.get("finished") == "0" and
          black_a.get("hp") == black_b.get("hp") and black_a.get("foe") == black_b.get("foe"),
          f"{black_a} / {black_b}")
    check("raid reaches compensation without errors", end.get("error") == "0" and end.get("event") == "7", str(end))
    black = SCRATCH / "raid_blackout.bmp"
    verdict = SCRATCH / "raid_ban_terminal.bmp"
    props = SCRATCH / "raid_props.bmp"
    check("raid screenshots rendered", black.is_file() and verdict.is_file() and props.is_file())
    if black.is_file():
        width, height, pixels = read_bmp(black)
        colors = bmp_colors(pixels, width, height, step=4)
        total = sum(colors.values())
        check("long blackout is really black", colors.get(b"\x00\x00\x00", 0) > total * 0.98,
              str(colors.get(b"\x00\x00\x00", 0) / max(total, 1)))
    if verdict.is_file():
        width, height, pixels = read_bmp(verdict)
        colors = bmp_colors(pixels, width, height, step=4)
        check("ban terminal appears inside the dark screen", colors.get(b"\x00\x00\x00", 0) < sum(colors.values()) * 0.98)


def test_login(assets: Path) -> None:
    """Full network path: login screen -> form -> Firebase Auth -> profile.

    The fake database listens on the port baked into the harness at build
    time (FAKE_PORT), so the address matches the real call site.
    """
    print("\n== 4. Вход в аккаунт через настоящий HTTP ==")
    if not wait_port(FAKE_PORT, timeout=0.3):
        fake = subprocess.Popen(
            [sys.executable, "test/fake_firebase.py", str(FAKE_PORT)],
            cwd=ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        own_fake = True
    else:
        fake = None
        own_fake = False
    try:
        if not wait_port(FAKE_PORT):
            check("подставная база поднялась", False)
            return
        result = harness(
            assets,
            SCRATCH / "login",
            [
                "--frames", "900",
                "--touch", "220:360:686:0", "--touch", "223:360:686:1",  # warning
                "--touch", "400:270:558:0", "--touch", "403:270:558:1",  # "Account"
                "--logininfo", "430",
                # The password goes in without the suffix: the game adds it,
                # as on a phone. The fake knows the admin password.
                "--login", "450:Dimasi4ek229:admin",
                "--report", "700",
                "--report", "890",
            ],
        )
        reports = parse_reports(result.stdout)
        info = next((ln for ln in result.stdout.splitlines() if ln.startswith("logininfo:")), "")
        field_line = next((ln for ln in result.stdout.splitlines() if "nick=(" in ln), "")
        check("экран входа найден (координаты полей известны)", "button=(" in field_line, field_line)
        frame = reports.get(700, {})
        check("вход выполнен (NET_LOGIN_OK)", frame.get("login") == "0" and frame.get("nick") == "Dimasi4ek229", str(frame))
        check("лобби после входа (экран переключился)", frame.get("state") == "0", str(frame))
        check(
            "профиль прочитан из базы (кубки админа 4200)",
            "cups=4200" in result.stderr or "cups=4200" in result.stdout,
            result.stderr[-1200:],
        )
        check("после входа не было ошибок", frame.get("error") == "0", str(frame))
        late = reports.get(890, {})
        check("сессия держится", late.get("login") == "0", str(late))
        if info:
            print("  " + info)
    finally:
        if own_fake and fake:
            fake.terminate()
            fake.wait(timeout=5)


def test_online_rooms_loading(assets: Path) -> None:
    """End-to-end online loading: Play -> Online -> room directory -> create/join -> SSE sync + Meme skin 3."""
    print("\n== 5. Загрузка онлайна, списка комнат и синхронизация SSE ==")
    stamp = int(time.time()) % 100000
    room_name = f"rm{stamp}"
    guest_nick = f"onl{stamp}"
    with fake_server():
        # Set Dimasi4ek229 to Azum (cls=1) with Meme skin selected (azum_skin=1026 -> skin=3)
        # so slot claiming exercises skin=3 against Firebase slot validation and SSE push.
        login = json.dumps({"email": "dimasi4ek229@cb4.game", "password": "admin|cb4v1"}).encode()
        token = json.loads(fake_request("/v1/accounts:signInWithPassword?key=K", login, "POST"))["idToken"]
        fake_request(
            f"/users/Dimasi4ek229.json?auth={token}",
            json.dumps({"cls": 1, "azum": 1, "azum_skin": 1026}).encode(),
            "PATCH",
        )
        try:
            host_client = harness_async(
                assets,
                SCRATCH / "rooms_host",
                [
                    "--frames", "2000",
                    "--touch", "220:360:686:0", "--touch", "223:360:686:1",
                    "--login", "450:Dimasi4ek229:admin",
                    # Lobby -> Play (270,336) -> Online (270,480) -> ST_ROOMS (state=15)
                    "--touch", "640:270:336:0", "--touch", "643:270:336:1",
                    "--touch", "700:270:480:0", "--touch", "703:270:480:1",
                    "--report", "780",
                    # Tap Create (152,839), type room name, and submit (270,427)
                    "--touch", "800:152:839:0", "--touch", "803:152:839:1",
                    "--type", f"810:{room_name}",
                    "--touch", "830:270:427:0", "--touch", "833:270:427:1",
                    "--report", "1250", "--report", "1850",
                ],
            )
            time.sleep(0.4)
            peer_client = harness_async(
                assets,
                SCRATCH / "rooms_peer",
                [
                    "--frames", "2000",
                    "--touch", "220:360:686:0", "--touch", "223:360:686:1",
                    "--login", f"450:{guest_nick}:pass1234",
                    "--touch", "640:270:336:0", "--touch", "643:270:336:1",
                    "--touch", "700:270:480:0", "--touch", "703:270:480:1",
                    "--report", "780",
                    # Refresh room list (388,839), filter by room_name (270,160), tap row 0 (270,218)
                    "--touch", "940:388:839:0", "--touch", "943:388:839:1",
                    "--touch", "1040:270:160:0", "--touch", "1043:270:160:1",
                    "--type", f"1048:{room_name}",
                    "--touch", "1070:270:218:0", "--touch", "1073:270:218:1",
                    "--report", "1450", "--report", "1850",
                ],
            )
            room_players = None
            deadline = time.time() + 28.0
            while time.time() < deadline and host_client.poll() is None and peer_client.poll() is None:
                snap = json.loads(fake_request(f"/rooms/{room_name}/players.json?auth={token}").decode())
                if isinstance(snap, dict):
                    active = [p for p in snap.values() if isinstance(p, dict) and p.get("alive") == 1]
                    if len(active) == 2:
                        room_players = snap
                        break
                time.sleep(0.25)
            out_a, err_a = host_client.communicate(timeout=500)
            out_b, err_b = peer_client.communicate(timeout=500)
        finally:
            fake_request(
                f"/users/Dimasi4ek229.json?auth={token}",
                json.dumps({"cls": 0, "azum_skin": 2}).encode(),
                "PATCH",
            )
    rep_a = parse_reports(out_a)
    rep_b = parse_reports(out_b)
    a780, a1250, a1850 = rep_a.get(780, {}), rep_a.get(1250, {}), rep_a.get(1850, {})
    b780, b1450, b1850 = rep_b.get(780, {}), rep_b.get(1450, {}), rep_b.get(1850, {})
    live_slots = [p for p in (room_players or {}).values() if isinstance(p, dict) and p.get("alive") == 1]
    check("кнопка «Онлайн» открывает браузер комнат (ST_ROOMS=15)",
          a780.get("state") == "15" and b780.get("state") == "15", f"a={a780}, b={b780}")
    check("создание комнаты через UI пустило игрока со скином 3 (Meme Azum) в ST_ONLINE",
          a1250.get("state") == "5" and a1250.get("battle") == "1",
          f"{a1250} / {err_a[-400:]}")
    check("второй игрок загрузил список комнат и вошёл в ту же комнату через UI",
          b1450.get("state") == "5" and b1450.get("battle") == "1",
          f"{b1450} / {err_b[-400:]}")
    check("оба игрока синхронизированы по SSE в одной комнате (включая skin=3) без ошибок",
          len(live_slots) == 2 and any(p.get("skin") == 3 for p in live_slots)
          and a1850.get("error") == "0" and b1850.get("error") == "0",
          f"a={a1850}, b={b1850} / room={room_players}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Проверка ПК-версии")
    parser.add_argument("--no-build", action="store_true", help="не пересобирать харнесс")
    parser.add_argument("--only", default="", help="прогнать только тесты, в названии которых есть это слово")
    args = parser.parse_args()

    SCRATCH.mkdir(parents=True, exist_ok=True)
    fake_url = f"http://127.0.0.1:{FAKE_PORT}"  # fixed port baked into harness build
    if not args.no_build or not BINARY.is_file():
        build(fake_url)
    assets = stage_assets()
    tests = [
        test_pixels,
        test_menu_and_battle,
        test_controls,
        test_walk_feel,
        test_multitouch,
        test_ball,
        test_ult_mode_switch,
        test_longer_fights,
        test_brick_online,
        test_codecracker_online,
        test_admin_commands_and_disco,
        test_hacker_raid_cinematic,
        test_login,
        test_online_rooms_loading,
    ]
    for test in tests:
        if args.only and args.only not in test.__name__:
            continue
        test(assets)

    print()
    if FAILED:
        print(f"ПРОВАЛЕНО ({len(FAILED)}): " + ", ".join(FAILED))
        return 1
    print("ПК-версия в порядке: игра собирается, меню нажимается, бой идёт, кадр рисуется.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
