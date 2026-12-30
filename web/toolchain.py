# Browser build setup (an extra_script of [env:web]): compile with Emscripten instead of gcc.
# Needs Emscripten's em++ on PATH (run emsdk_env first).
import shutil

Import("env", "projenv")

if shutil.which("em++", path=env["ENV"]["PATH"]) is None:
    print("web build: em++ isn't on PATH. Install Emscripten and run its emsdk_env script first (see web/README.md).")
    env.Exit(1)

# The native platform picks gcc itself, and by the time this runs it has already copied its
# settings for the project's sources (projenv) and for each library. So swap the tools in all of
# them.
TOOLS = dict(
    CC="emcc",
    CXX="em++",
    AS="emcc",
    AR="emar",
    RANLIB="emranlib",
    LINK="em++",
)
for build_env in [env, projenv] + [builder.env for builder in env.GetLibBuilders()]:
    build_env.Replace(**TOOLS)

# The desktop sim's Windows libraries aren't wanted here.
env.Replace(LIBS=[lib for lib in env.get("LIBS", []) if str(lib) not in ("ws2_32", "winmm")])

env.Append(LINKFLAGS=[
    "-O2",
    "-sMODULARIZE=1",
    "-sEXPORT_NAME=createKipple",          # the name kipple-replicant's page expects
    "-sALLOW_MEMORY_GROWTH=1",
    "-sINITIAL_MEMORY=64MB",
    "-sSTACK_SIZE=2MB",                    # Emscripten's default is 64 KB; Penfield's menus go deeper
    "-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU16,UTF8ToString,FS,lengthBytesUTF8,stringToUTF8",
    "-sEXPORTED_FUNCTIONS=_main,_malloc,_free",   # the page's console passes it strings
    "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$$stringToNewUTF8",  # web_main.cpp: the SD card's folder ($$: SCons reads $ as a variable)
    "-sENVIRONMENT=web",
    "-lidbfs.js",                          # the SD card is kept in the browser's storage
    "--pre-js", env.subst("$PROJECT_DIR/web/idbfs.js"),
])
