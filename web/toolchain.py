# Browser build setup (an extra_script of [env:web]): compile with Emscripten instead of gcc.
# Needs Emscripten's em++ on PATH (run emsdk_env first).
import shutil

Import("env")

if shutil.which("em++", path=env["ENV"]["PATH"]) is None:
    print("web build: em++ isn't on PATH. Install Emscripten and run its emsdk_env script first (see web/README.md).")
    env.Exit(1)

env.Replace(
    CC="emcc",
    CXX="em++",
    AS="emcc",
    AR="emar",
    RANLIB="emranlib",
    LINK="em++",
    PROGNAME="penfield",
    PROGSUFFIX=".js",
)

# The desktop sim's Windows libraries aren't wanted here.
env.Replace(LIBS=[lib for lib in env.get("LIBS", []) if str(lib) not in ("ws2_32", "winmm")])

env.Append(LINKFLAGS=[
    "-O2",
    "-sMODULARIZE=1",
    "-sEXPORT_NAME=createKipple",          # the name kipple-replicant's page expects
    "-sALLOW_MEMORY_GROWTH=1",
    "-sINITIAL_MEMORY=64MB",
    "-sSTACK_SIZE=2MB",                    # Emscripten's default is 64 KB; Penfield's menus go deeper
    "-sEXPORTED_RUNTIME_METHODS=HEAPU16,UTF8ToString,FS",
    "-sENVIRONMENT=web",
])
