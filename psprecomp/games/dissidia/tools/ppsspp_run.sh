#!/bin/bash
# ppsspp_run.sh - the flatpak PPSSPP on a HEADLESS mutter Wayland display, with a SCRATCH config / cache / data dir (never ~/.var/app/org.ppsspp.PPSSPP's
# config; every dir below is under $PP_SCRATCH). Used by tools/ppsspp_vs.py (docs/multiplayer.md "Real PPSSPP vs this game").
#   ppsspp_run.sh mutter                 start the headless compositor (wayland-pp, 960x544 virtual monitor); prints its pid
#   ppsspp_run.sh ppsspp ISO             start PPSSPP on it (exec; background it yourself); the debugger port is the one PPSSPPSDL listens on besides 27312
# One-time ini (PP_SCRATCH/config/ppsspp/PSP/SYSTEM/ppsspp.ini): [General] RemoteDebuggerOnStartup = True; [Graphics] GraphicsBackend = 0 (OPENGL),
# SoftwareRenderer = True (the software renderer draws into real emulated VRAM, which is how ppsspp_ws.py takes screenshots), VSync = False;
# [Network] EnableWlan = True, EnableAdhocServer = True, proAdhocServer = localhost, PortOffset = 10000; [CPU] CPUCore = 1 (JIT) / 0 (interpreter).
# Why not Xvfb: PPSSPP (GL or Vulkan) never starts its emulation thread there ("CPU not started", black); Vulkan needs DRI3. Why mutter: a Wayland
# compositor with GPU render nodes and no real screen. After a PPSSPP crash restart mutter too (a protocol error leaves it unusable).
# Another PPSSPP version: install it into a separate flatpak user dir (FLATPAK_USER_DIR=$HOME/dissidia/flatpak_1204 flatpak remote-add --user flathub ...; flatpak install --user flathub
# org.ppsspp.PPSSPP) and run this script with the same FLATPAK_USER_DIR (flatpak reads it): the normal user installation (1.19.3 here) is left alone.
set -e
PP_SCRATCH=${PP_SCRATCH:-$HOME/dissidia/proadhoc_out/ppsspp}
mkdir -p "$PP_SCRATCH/config" "$PP_SCRATCH/cache" "$PP_SCRATCH/data"
case "$1" in
mutter)
    XDG_RUNTIME_DIR=/run/user/$(id -u) setsid mutter --headless --wayland --no-x11 --wayland-display=wayland-pp --virtual-monitor 960x544 > "$PP_SCRATCH/mutter.log" 2>&1 &
    echo $! ;;
ppsspp)
    ISO=$2
    rm -f "$PP_SCRATCH/config/ppsspp/PSP/SYSTEM/FailedGraphicsBackends.txt"
    WAYLAND_DISPLAY=wayland-pp exec flatpak run --command=/usr/bin/env --filesystem="$PP_SCRATCH" --filesystem="$(dirname "$ISO")":ro --socket=wayland --nosocket=x11 --share=network \
        --env=WAYLAND_DISPLAY=wayland-pp --env=SDL_VIDEODRIVER=wayland org.ppsspp.PPSSPP \
        XDG_CONFIG_HOME="$PP_SCRATCH/config" XDG_CACHE_HOME="$PP_SCRATCH/cache" XDG_DATA_HOME="$PP_SCRATCH/data" MESA_SHADER_CACHE_DISABLE=true SDL_AUDIODRIVER=dummy \
        /app/bin/PPSSPPSDL "$ISO" ;;
*) sed -n 2,12p "$0" ;;
esac
