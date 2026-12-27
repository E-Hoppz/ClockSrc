#//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
"""
Isolated WORLD_CLOCK Dreamcast Build & Launch Bot
Guarantees per-game isolation so building one track NEVER overwrites another CDI.

Usage:
  python build_worldclock.py LOVEOVERMONEY [--sync-blender] [--run]
"""

import argparse
import os
import shutil
import subprocess
import sys

REPO_ROOT = r"C:\Users\Administrator\dreamcast-dev_froghouse"
GAMES_ROOT = os.path.join(REPO_ROOT, "ENGINES", "WORLD_CLOCK", "GAMES")
SYNC_BAT = os.path.join(REPO_ROOT, "BLENDER_PROJECTS", "SYNC_MODELS_TO_ENGINE.bat")
DOWNLOADS_DIR = r"D:\Downloads"
FLYCAST_EXE = r"C:\Emulators\Flycast\flycast.exe"
PROTECTED_GAMES = {"MusiVisClockTest", "lookatmevisualizer"}


def to_wsl_path(win_path: str) -> str:
    drive, rest = os.path.splitdrive(os.path.abspath(win_path))
    letter = drive.rstrip(":").lower()
    return f"/mnt/{letter}" + rest.replace("\\", "/")


def main():
    parser = argparse.ArgumentParser(description="Isolated Dreamcast WORLD_CLOCK CI Builder")
    parser.add_argument("game", help="Game folder under ENGINES/WORLD_CLOCK/GAMES (e.g. LOVEOVERMONEY)")
    parser.add_argument("--sync-blender", action="store_true", help="Run Blender 5.3 mesh sync first")
    parser.add_argument("--run", action="store_true", help="Launch compiled CDI in Flycast on completion")
    parser.add_argument("--unlock-musivis", action="store_true", help="Required safety flag to touch protected tests")
    args = parser.parse_args()

    if args.game in PROTECTED_GAMES and not args.unlock_musivis:
        print(f"[BLOCKED] '{args.game}' is a protected reference build. Pass --unlock-musivis if intentional.")
        sys.exit(2)

    game_dir = os.path.join(GAMES_ROOT, args.game)
    if not os.path.isdir(game_dir):
        print(f"[FAIL] Game directory not found: {game_dir}")
        sys.exit(1)

    if args.sync_blender and args.game == "LOVEOVERMONEY":
        print("[1/4] Syncing Blender models -> LOVEOVERMONEY/assets_gen/...")
        rc = subprocess.call(["cmd.exe", "/c", SYNC_BAT])
        if rc != 0:
            print("[FAIL] Blender sync failed.")
            sys.exit(rc)

    wsl_game_dir = to_wsl_path(game_dir)
    print(f"[2/4] Cross-compiling {args.game}.cdi in WSL2 Ubuntu KallistiOS...")
    wsl_cmd = f'source /opt/toolchains/dc/kos/environ.sh && cd "{wsl_game_dir}" && make clean && make cdi'
    res = subprocess.run(["wsl", "-d", "Ubuntu", "-u", "administrator", "--", "bash", "-lc", wsl_cmd])
    if res.returncode != 0:
        print(f"[FAIL] Compilation failed for {args.game} (exit code {res.returncode}).")
        sys.exit(res.returncode)

    src_cdi = os.path.join(game_dir, f"{args.game}.cdi")
    if not os.path.isfile(src_cdi):
        print(f"[FAIL] Expected CDI not produced: {src_cdi}")
        sys.exit(1)

    dst_cdi = os.path.join(DOWNLOADS_DIR, f"{args.game}.cdi")
    print(f"[3/4] Staging strictly to isolated target: {dst_cdi}")
    shutil.copy2(src_cdi, dst_cdi)
    size_mb = os.path.getsize(dst_cdi) / (1024.0 * 1024.0)
    print(f"      Staged OK: {dst_cdi} ({size_mb:.2f} MB)")

    if args.run:
        if not os.path.isfile(FLYCAST_EXE):
            print(f"[WARN] Flycast not found at {FLYCAST_EXE}")
            sys.exit(0)
        print(f"[4/4] Launching Flycast -> {dst_cdi}")
        flags = getattr(subprocess, "DETACHED_PROCESS", 0x00000008) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0x00000200)
        subprocess.Popen(
            [FLYCAST_EXE, dst_cdi],
            cwd=os.path.dirname(FLYCAST_EXE),
            creationflags=flags,
            close_fds=True,
        )

    print(f"[PASS] {args.game} pipeline finished cleanly.")


if __name__ == "__main__":
    main()
