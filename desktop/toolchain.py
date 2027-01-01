# Desktop sim build setup (an extra_script of [env:desktop]).
import os
import shutil

Import("env")

# Find MinGW gcc without needing it on PATH, so the build works from any terminal
# and from VS Code's PlatformIO buttons. Set MINGW_BIN to use another install.
mingw_bin = os.environ.get("MINGW_BIN", r"C:\msys64\ucrt64\bin")
if shutil.which("g++", path=env["ENV"]["PATH"]) is None:
    if not os.path.isfile(os.path.join(mingw_bin, "g++.exe")):
        print(f"desktop sim: g++ isn't on PATH or in {mingw_bin}. Install MSYS2's UCRT64 gcc (see README-DESKTOP.md).")
        env.Exit(1)
    env.PrependENVPath("PATH", mingw_bin)

# Link the MinGW runtime (libgcc, libstdc++, winpthread) into the exe, so it runs
# without MinGW on PATH. A plain -static in build_flags only reaches the compiler,
# not the linker, so it has to be added here.
env.Append(LINKFLAGS=["-static"])

# The libraries call each other (seqlib uses parameters, parameters uses mymenu, ...),
# and GNU ld reads static libraries once, in order. Group them so the order PlatformIO
# picks doesn't matter.
env.Replace(_LIBFLAGS="-Wl,--start-group " + env["_LIBFLAGS"] + " -Wl,--end-group")
