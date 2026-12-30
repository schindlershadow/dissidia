"""ffmpeg and atracdenc, the two programs the installer converts Dissidia NT's music with (games/dissidia/tools/ntmod/music.py),
as build_bundle.py ships them in the bundle's bin/. Built from the pinned sources with the bundled zig (old glibc on Linux, mingw
for Windows), everything but the C library linked in. Licences: ffmpeg LGPL-2.1+ (no GPL / non-free part), atracdenc and
libsndfile LGPL-2.1+, libgha and kissfft BSD (release/third_party_notices.py).
"""
import os
import shutil
import subprocess

# only what ntmod/music.py's two ffmpeg commands use: Ogg Vorbis -> 44.1 kHz s16le with its loudness (ebur128), s16le -> WAV
FFMPEG_FLAGS = ("--disable-everything --disable-autodetect --disable-doc --disable-debug --disable-network --disable-avdevice "
                "--disable-swscale --disable-x86asm --disable-ffplay --disable-ffprobe --enable-ffmpeg --enable-demuxer=ogg,pcm_s16le "
                "--enable-parser=vorbis --enable-decoder=vorbis,pcm_s16le --enable-encoder=pcm_s16le --enable-muxer=wav,pcm_s16le,null "
                "--enable-filter=aresample,aformat,anull,atrim,ebur128 --enable-protocol=file,pipe,fd --enable-static --disable-shared")
SNDFILE_FLAGS = ("-DBUILD_SHARED_LIBS=OFF -DENABLE_EXTERNAL_LIBS=OFF -DENABLE_MPEG=OFF -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF "
                 "-DBUILD_TESTING=OFF -DENABLE_CPACK=OFF")
ATRACDENC_FLAGS = "-DATRACDENC_PCM_IO_BACKEND=libsndfile -DCMAKE_DISABLE_FIND_PACKAGE_GTest=ON"
LICENSES = (("atracdenc", "LICENSE", "atracdenc-LICENSE"), ("libgha", "LICENSE", "libgha-LICENSE"), ("libsndfile", "COPYING", "libsndfile-COPYING"),
            ("libsndfile", "src/GSM610/COPYRIGHT", "libsndfile-GSM610-COPYRIGHT"))
NOTICE_HEADERS = (("src/lib/fft/kissfft_impl/kiss_fft.c", '#include', "kissfft-LICENSE"),
                  ("src/platform/win/getopt/getopt.h", "#pragma warning", "atracdenc-getopt-LICENSE"))


def build(plat, pinfo, src, run, env, tcf, hb, work, out, jobs):
    """src(name) unpacks a pinned source into work/src-<name>; hb: the zig launchers that run here; out: the bundle"""
    exe, win = pinfo["exe"], plat.startswith("windows")
    inst = os.path.join(work, "music-inst")   # (not the bundle's deps/: nothing here is linked into the game)

    fsrc = src("ffmpeg")
    if win:   # as for the game's libavcodec (build_bundle.py): zig's lld rejects --pic-executable
        cfgp = os.path.join(fsrc, "configure")
        txt = open(cfgp).read()
        open(cfgp, "w").write(txt.replace("-Wl,--pic-executable,", "-Wl,"))
    fbd = os.path.join(work, "build-ffmpeg-programs")
    os.makedirs(fbd)
    run([os.path.join(fsrc, "configure"), "--cc=%s/zig-cc" % hb, "--cxx=%s/zig-c++" % hb, "--ar=%s/zig-ar" % hb,
         "--ranlib=%s/zig-ranlib" % hb, "--enable-cross-compile", "--arch=x86_64", "--target-os=" + pinfo["ffmpeg_target_os"],
         "--enable-w32threads" if win else "--enable-pthreads", "--disable-stripping", "--extra-ldflags=-s",
         "--extra-cflags=-fno-sanitize=undefined -g0"] + FFMPEG_FLAGS.split(), env=env, cwd=fbd)
    cfg = os.path.join(fbd, "config.h")
    txt = open(cfg).read()
    if '#define FFMPEG_LICENSE "LGPL version 2.1 or later"' not in txt:
        raise SystemExit("music_tools: this FFmpeg configuration is not LGPL 2.1")
    open(cfg, "w").write(txt.replace("#define HAVE_SYSCTL 1", "#define HAVE_SYSCTL 0"))   # (no <sys/sysctl.h>: build_bundle.py)
    run(["make", "-j", str(jobs), "ffmpeg" + exe], env=env, cwd=fbd)
    shutil.copy2(os.path.join(fbd, "ffmpeg" + exe), os.path.join(out, "bin", "ffmpeg" + exe))
    if not win:   # self-check of the flags: music.py's pipes ("-") through the loudness filter into a WAV
        wav = os.path.join(fbd, "check.wav")
        pcm = subprocess.run([os.path.join(out, "bin", "ffmpeg"), "-v", "error", "-f", "s16le", "-ar", "44100", "-ac", "2", "-i", "-",
                              "-af", "ebur128=peak=sample", "-f", "s16le", "-"], input=bytes(1 << 16), capture_output=True, check=True).stdout
        subprocess.run([os.path.join(out, "bin", "ffmpeg"), "-v", "error", "-y", "-f", "s16le", "-ar", "44100", "-ac", "2", "-i", "-", wav],
                       input=pcm, check=True)

    def cmake(name, srcdir, opts, target):
        bd = os.path.join(work, "build-" + name)
        run(["cmake", "-S", srcdir, "-B", bd, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_TOOLCHAIN_FILE=" + tcf,
             "-DCMAKE_INSTALL_PREFIX=" + inst, "-DCMAKE_INSTALL_LIBDIR=lib", "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"] + opts, env=env)
        run(["cmake", "--build", bd, "-j", str(jobs)] + (["--target", target] if target else []), env=env)
        return bd

    sbd = cmake("libsndfile", src("libsndfile"), SNDFILE_FLAGS.split(), None)
    run(["cmake", "--install", sbd], env=env)
    asrc = src("atracdenc")
    shutil.rmtree(os.path.join(asrc, "src", "lib", "libgha"), ignore_errors=True)
    shutil.copytree(src("libgha"), os.path.join(asrc, "src", "lib", "libgha"))   # a git submodule: not in atracdenc's tarball
    abd = cmake("atracdenc", asrc, ATRACDENC_FLAGS.split() + [
        "-DLIBSNDFILE_INCLUDE_DIR=" + os.path.join(inst, "include"), "-DSNDFILE_LIBRARY=" + os.path.join(inst, "lib", "libsndfile.a"),
        "-DCMAKE_EXE_LINKER_FLAGS=-s"], "atracdenc")
    shutil.copy2(os.path.join(abd, "src", "atracdenc" + exe), os.path.join(out, "bin", "atracdenc" + exe))

    os.makedirs(os.path.join(out, "licenses"), exist_ok=True)
    for name, rel, to in LICENSES:
        shutil.copy2(os.path.join(work, "src-" + name, rel), os.path.join(out, "licenses", to + ".txt"))
    for rel, end, to in NOTICE_HEADERS:   # BSD parts of atracdenc whose notice is only the head of a file
        text = open(os.path.join(asrc, rel), encoding="utf-8", errors="replace").read()
        with open(os.path.join(out, "licenses", to + ".txt"), "w", encoding="utf-8") as f:
            f.write(text[:text.index(end)])
