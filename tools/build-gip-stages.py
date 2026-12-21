"""Build and exercise the Pico 2 W GIP candidates locally. Never flash a board."""
# SPDX-License-Identifier: MIT
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / "build/m4-work"
LOGS = WORK / "logs"
STAGES = ("standard", "m1", "r4", "m3", "m4")
VERSIONS = ("3c43774", "3c43774-gip-m1-r2", "3c43774-gip-m2-r4",
            "3c43774-gip-m2-m3", "3c43774-gip-m2-m4")


def run(name, *args, **extra):
    print(f"Running {name}", flush=True)
    log = LOGS / (name + ".log")
    with log.open("wb") as output:
        rc = subprocess.run(args, cwd=ROOT, env={**os.environ, **extra},
                            stdout=output, stderr=subprocess.STDOUT).returncode
    if rc:
        print("\n".join(log.read_text(encoding="utf8", errors="replace").splitlines()[-24:]))
        raise SystemExit(f"{name} failed ({rc}). See {log}")


def build(stage, jobs):
    name = STAGES[stage]
    folder = WORK / name
    run(name + "-config", "cmake", "-S", ROOT, "-B", folder, "-G", "Ninja",
        "-DCMAKE_BUILD_TYPE=Release", "-DPICO_BOARD=pico2_w", "-DPICO_W_BUILD=OFF",
        "-DWAVESHARE_RP2350B_PLUS_W_BUILD=OFF", "-DDISABLE_SPEAKER_PROC=OFF",
        "-DPICO_SDK_PATH=" + os.environ["PICO_SDK_PATH"], "-DVERSION=" + VERSIONS[stage],
        "-DDS5_GIP_M1=" + ("ON" if stage == 1 else "OFF"),
        "-DDS5_GIP_M2=" + ("ON" if stage >= 2 else "OFF"),
        *([f"-DDS5_GIP_STAGE={stage}"] if stage >= 2 else []))
    run(name + "-build", "cmake", "--build", folder, "--target", "ds5-bridge",
        "--parallel", str(jobs))
    print(f"{name} UF2 {hashlib.sha256((folder/'ds5-bridge.uf2').read_bytes()).hexdigest()}")


def checks():
    py = [sys.executable, "-B"]
    run("images", *py, "tools/check-gip-stages.py", WORK)
    run("firmware", *py, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py", "-v",
        DS5_GIP_STAGE="4", DS5_EXPORT_HOST="0")
    result = (LOGS/"firmware.log").read_text(encoding="utf8", errors="replace")
    if "skipped=" in result or "Ran 0 tests" in result:
        raise SystemExit("Host tests skipped. Check PICO_SDK_PATH and the TinyUSB submodule.")
    for stage in (2, 3, 4):
        run(f"stage{stage}", *py, "tests/test_gip_m2.py", "-v",
            DS5_GIP_STAGE=str(stage), DS5_EXPORT_HOST="1")
        if "PASS compensation:" not in (LOGS/f"stage{stage}.log").read_text(encoding="utf8"):
            raise SystemExit(f"Stage {stage} did not run the USB host fixture")
    project = "tests/profiles/ProfileChecks.csproj"
    # Both projects have no external NuGet dependencies. Use only the local SDK.
    run("cli-restore", "dotnet", "restore", project, "--source", ROOT / "tools/DS5Profiles")
    run("cli-checks", "dotnet", "run", "-c", "Release", "--project", project, "--no-restore")
    run("cli-publish", "dotnet", "publish", "tools/DS5Profiles/DS5Profiles.csproj",
        "-c", "Release", "--no-restore", "--self-contained", "false", "-o", WORK / "cli")
    print("PASS images, host tests, three TinyUSB stages, Windows CLI and rollback checks")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", choices=STAGES, help="Build only this image, without the integration suite")
    parser.add_argument("--jobs", type=int, default=min(10, os.cpu_count() or 1))
    args = parser.parse_args()
    if args.jobs <= 0:
        parser.error("jobs must be positive")
    LOGS.mkdir(parents=True, exist_ok=True)
    deps = ROOT / ".deps"
    paths = [deps/s for s in ("host-tools/cmake/data/bin", "host-tools/ninja-1.13.0.data/scripts",
                               "arm15/bin", "mingw64/bin")]
    os.environ["PATH"] = os.pathsep.join([str(p) for p in paths if p.is_dir()] + [os.environ["PATH"]])
    os.environ.setdefault("PICO_SDK_PATH", (deps/"pico-sdk").as_posix())
    if (deps/"pico-host").is_dir():
        os.environ.setdefault("PICOTOOL_FETCH_FROM_GIT_PATH", (deps/"pico-host").as_posix())
    if not (Path(os.environ["PICO_SDK_PATH"])/"lib/tinyusb/src/device/usbd.c").exists():
        raise SystemExit("Set PICO_SDK_PATH to the SDK with the pinned TinyUSB submodule.")
    os.environ.update(PYTHONUTF8="1", DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1")
    os.environ.setdefault("CC", "gcc")
    os.environ.setdefault("CXX", "g++")
    if args.stage:
        build(STAGES.index(args.stage), args.jobs)
    else:
        for stage in range(len(STAGES)):
            build(stage, args.jobs)
        checks()


if __name__ == "__main__":
    main()
