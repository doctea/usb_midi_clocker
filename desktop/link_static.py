# Link the MinGW runtime (libgcc, libstdc++, winpthread) into the exe, so it runs
# without C:\msys64\ucrt64\bin on PATH. A plain -static in build_flags only reaches
# the compiler, not the linker, so it has to be added here.
Import("env")
env.Append(LINKFLAGS=["-static"])
