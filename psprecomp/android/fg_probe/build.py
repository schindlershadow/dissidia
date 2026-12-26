#!/usr/bin/env python3
"""Build the frame generation test app (probe.cpp): its own package (org.psprecomp.fgprobe), nothing of the game.

  build.py --sdk ANDROID_SDK --deps AND_DEPS --work DIR -o fgprobe.apk

AND_DEPS is a build_deps.py folder (toolchain.cmake, deps/, src-sdl2)."""
import argparse, glob, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ANDROID = os.path.dirname(HERE)


def run(cmd):
    print("+", " ".join(cmd), flush=True)
    subprocess.check_call(cmd)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--sdk", required=True); ap.add_argument("--deps", required=True)
    ap.add_argument("--work", required=True); ap.add_argument("-o", "--output", required=True)
    a = ap.parse_args()
    deps, work = os.path.abspath(a.deps), os.path.abspath(a.work)
    run(["cmake", "-S", HERE, "-B", work, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_TOOLCHAIN_FILE=" + os.path.join(deps, "toolchain.cmake")])
    run(["cmake", "--build", work])
    skeleton = os.path.join(work, "skeleton.apk")
    run([sys.executable, os.path.join(ANDROID, "make_skeleton.py"), "--sdk", a.sdk, "--sdl-src", os.path.join(deps, "src-sdl2"),
         "--package", "org.psprecomp.fgprobe", "--label", "FG probe", "--manifest", os.path.join(HERE, "AndroidManifest.xml"), "-o", skeleton])
    stl = glob.glob(os.path.join(a.sdk, "ndk", "*", "toolchains", "llvm", "prebuilt", "*", "sysroot", "usr", "lib", "aarch64-linux-android", "libc++_shared.so"))[0]
    libs = {"libmain.so": os.path.join(work, "libmain.so"), "libc++_shared.so": stl}
    for n in ("libSDL2.so", "libhook_impl.so", "libmain_hook.so", "libfile_redirect_hook.so", "libgsl_alloc_hook.so"):
        libs[n] = os.path.join(deps, "deps", "lib", n)
    for n in ("libpsprecomp-fg-mako.so", "libpsprecomp-fg-lsfg.so"):
        libs[n] = os.path.join(work, "fg_helper", n)
    cmd = [sys.executable, os.path.join(ANDROID, "apk_pack.py"), "--skeleton", skeleton, "--key", os.path.join(ANDROID, "debug_key.json"), "-o", a.output]
    for n, p in libs.items():
        cmd += ["--lib", "lib/arm64-v8a/%s=%s" % (n, p)]
    run(cmd)


if __name__ == "__main__":
    main()
