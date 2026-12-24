#!/bin/bash
# hidden_run.sh CMD...   runs a test (Vulkan, ray query) on an invisible screen, so that no game window opens on the desktop of a machine someone is using.
# Needs gamescope 3.16+. HIDDEN_GPU=<vendor:device> picks the GPU that gamescope itself uses (lspci -nn). See docs/testing.md, "No window on the user's desktop".
# Nothing in it can reach the desktop session: its own runtime folder (a program without WAYLAND_DISPLAY falls back to wayland-0 in XDG_RUNTIME_DIR), no
# session bus, a zenity that shows nothing, and gamescope's Vulkan layer off (with X11 only, the layer opens endless error boxes).
[ $# -gt 0 ] || { sed -n 2,3p "$0"; exit 2; }
R=$(mktemp -d /tmp/hidden_run.XXXXXX) || exit 1
mkdir "$R/bin"; printf '#!/bin/sh\nexit 1\n' > "$R/bin/zenity"; chmod +x "$R/bin/zenity"
unset WAYLAND_DISPLAY DISPLAY XAUTHORITY SDL_VIDEODRIVER BT_DISPLAY
export XDG_RUNTIME_DIR=$R DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent PATH=$R/bin:$PATH DISABLE_GAMESCOPE_WSI=1
export PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1 SDL_AUDIODRIVER=dummy
nice -n 19 gamescope --backend headless ${HIDDEN_GPU:+--prefer-vk-device "$HIDDEN_GPU"} -W 1280 -H 720 -w 1280 -h 720 -r 240 -- \
    bash -c 'export BT_DISPLAY=$DISPLAY SDL_VIDEODRIVER=x11 WAYLAND_DISPLAY=none ENABLE_GAMESCOPE_WSI=0; unset GAMESCOPE_WAYLAND_DISPLAY; "$@"' _ "$@"
rc=$?; rm -rf "$R"; exit $rc
