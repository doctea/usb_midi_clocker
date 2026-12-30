# Browser build (a pre: extra_script of [env:web]): name the output penfield.js (and
# penfield.wasm). It has to be set before the platform creates the build target.
Import("env")

env.Replace(
    PROGNAME="penfield",
    PROGSUFFIX=".js",
)
