"""Configure the Windows SDL2 simulator with the MSYS2 MinGW64 toolchain.

Copies runtime DLLs beside program.exe. Override the default toolchain root
with MSYS2_MINGW_PREFIX.
"""
import os
from pathlib import Path
import shutil
import sys

Import("env")

if sys.platform != "win32":
    raise RuntimeError("The simulator is currently configured for Windows only; see docs/emulator.md.")

prefix = Path(os.environ.get("MSYS2_MINGW_PREFIX", "C:/msys64/mingw64"))
bin_dir = prefix / "bin"
required = [bin_dir / "gcc.exe", bin_dir / "g++.exe", prefix / "include/SDL2/SDL.h"]
missing = [str(path) for path in required if not path.is_file()]
if missing:
    raise RuntimeError(
        "Simulator dependencies missing: " + ", ".join(missing)
        + ". Install MSYS2 MinGW64 GCC and SDL2, or set MSYS2_MINGW_PREFIX."
    )

# The native builder re-detects gcc/g++ from PATH after this pre-script.
env.PrependENVPath("PATH", str(bin_dir))
env.Append(CPPPATH=[str(prefix / "include")], LIBPATH=[str(prefix / "lib")])
env.Append(LINKFLAGS=["-mwindows"], LIBS=["mingw32", "SDL2main", "SDL2"])

def copy_runtime_dlls(source, target, env):
    destination = Path(env.subst("$BUILD_DIR"))
    destination.mkdir(parents=True, exist_ok=True)
    for name in ("SDL2.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll"):
        source_path = bin_dir / name
        try:
            shutil.copy2(source_path, destination / name)
        except OSError as exc:
            print(f"[native_simulator] warning: could not copy {name}: {exc}")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.exe", copy_runtime_dlls)