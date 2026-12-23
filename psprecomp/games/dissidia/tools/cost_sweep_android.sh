#!/bin/bash
# RP6 cost sweep (docs/settings-costs.md): needs the device's adb serial in S, a script with '1000 mark start' / '40000 quit' in ~/dissidia/costs/script_idle.txt.
# Claim the device in ~/dissidia/tt/headless/claims.md first; each run only counts if hud_check.py sees the HUD in all screenshots.
S=adb-c2aba36c-Ntb0xC._adb-tls-connect._tcp
T="$(dirname "$0")/android_battle.py"
O=~/dissidia/costs_rp6/r6; mkdir -p $O
run() { if pgrep -f "[a]ndroid_battle|[e]mu_battle" | grep -qv "^$$\$"; then :; fi; others=$(pgrep -af "[a]ndroid_battle" | grep -v "$O" | wc -l); if [ "$others" != 0 ]; then echo "$1 SKIPPED other android_battle running" >> $O/progress.txt; return; fi; n=$1; rs=$2; shift 2; envs=(); for e in "$@"; do envs+=(--env "$e"); done
  python3 $T --serial $S --renderer vulkan --direct --wait-script --shots 10,14,18,22,26,30,34,38 --fps 240 --render-scale $rs --env PSPRECOMP_VSYNC=0 --env PSPRECOMP_VK_PASSPROF=1 "${envs[@]}" --script ~/dissidia/costs/script_idle.txt --out $O/$n > $O/$n.out 2>&1; echo "$n rc=$?" >> $O/progress.txt; }
run base1 2
run scale1 1
run scale3 3
run scale4 4
run ssao2 2 PSPRECOMP_SSAO=2
run contact2 2 PSPRECOMP_CONTACT_SHADOWS=2
run ssr2 2 PSPRECOMP_SSR=2
run aa2 2 PSPRECOMP_POST_AA=2
run fsr 2 PSPRECOMP_UPSCALE=fsr
run bicubic 2 PSPRECOMP_UPSCALE=bicubic
run hdr 2 PSPRECOMP_HDR=1 PSPRECOMP_HDR_BOOST=2
run aniso4 2 PSPRECOMP_ANISO=4
run base2 2
echo "$(date) DEVICE rp6 costs-sweep DONE" >> ~/dissidia/tt/headless/claims.md; echo ALLDONE >> $O/progress.txt
curl -s -X POST "$(python3 -c "import json;print(json.load(open('$HOME/.config/gotify/cli.json'))['url'])")/message" -F "title=cost sweep RP6" -F "message=done" -F priority=2 -H "X-Gotify-Key: $(python3 -c "import json;print(json.load(open('$HOME/.config/gotify/cli.json'))['token'])")" >/dev/null
