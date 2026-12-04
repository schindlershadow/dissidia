#!/usr/bin/env bash
# Rebuilds public/audio/ (music + sfx, Ogg Opus) from the CC0 source downloads. Not part of `npm run build`; the encoded files are committed.
# usage: build_audio.sh PACK5_DIR BATTLE1_DIR EPIC_INTRO.mp3 EPIC_LOOP.mp3 COMBAT150_DIR RPGSOUND_DIR   (each an unzipped download, see public/audio/CREDITS.md)
set -euo pipefail
P5=$1 B1=$2 EI=$3 EL=$4 C150=$5 RPG=$6
OUT="$(cd "$(dirname "$0")/.." && pwd)/public/audio"; TMP=$(mktemp -d); rm -rf "$OUT/music" "$OUT/sfx"; mkdir -p "$OUT/music" "$OUT/sfx"
enc() { ffmpeg -v error -y -i "$1" -af "$3" -c:a libopus -b:a "$2" -vbr on -application audio "$4"; }
LN="loudnorm=I=-17:TP=-1.5:LRA=11"
# music: intro (optional) + loop concatenated losslessly, then encoded once; the viewer loops from the intro length (loopStart) to the end.
mus() { # name file-or-intro [loopfile]
  local n=$1; local w="$TMP/$n.wav"
  if [ $# -eq 3 ]; then ffmpeg -v error -y -i "$2" -i "$3" -filter_complex "[0][1]concat=n=2:v=0:a=1" -ar 48000 "$w"; else ffmpeg -v error -y -i "$2" -ar 48000 "$w"; fi
  enc "$w" 64k "$LN" "$OUT/music/$n.ogg"
}
mus witches "$P5/Action1 - Encounter With The Witches.ogg"
mus army "$P5/Action2 - Army Approaching.ogg"
mus preparing "$P5/Action3 - Preparing For Battle.ogg"
mus rock "$EI" "$EL"
mus battle16 "$B1/01. Battle Theme I (intro).wav" "$B1/01. Battle Theme I (loop).wav"
# sfx: mono, trimmed to MAXLEN seconds with a short fade-out, peak-normalised to -3 dB, 48 kbps
sfx() { # out-name maxlen src
  local o=$1 t=$2 s=$3 w="$TMP/s.wav"
  ffmpeg -v error -y -i "$s" -ac 1 -t "$t" -af "silenceremove=start_periods=1:start_threshold=-50dB,afade=t=out:st=$(echo "$t" | awk '{printf "%.3f", ($1>0.05)?$1-0.04:0}'):d=0.04" -ar 44100 "$w"
  local mx; mx=$(ffmpeg -v info -i "$w" -af volumedetect -f null - 2>&1 | sed -n 's/.*max_volume: \(-\?[0-9.]*\) dB.*/\1/p')
  enc "$w" 48k "volume=$(awk -v m="$mx" 'BEGIN{printf "%.2fdB", -3-m}')" "$OUT/sfx/$o.ogg"
}
M="$C150/01_combat_melee" X="$C150/03_explosions_destruction" S="$C150/04_magic_spells" B="$RPG/RPG Sound Pack/battle"
for i in 0 1 2 3 4; do sfx hit$i 0.55 "$M"/impact_punch_heavy_00${i}_*.wav; done
for i in 0 1 2 3; do sfx hitBrv$i 0.38 "$M"/impact_punch_medium_00${i}_*.wav; done
for i in 1 2; do sfx hitBrv$((i+3)) 0.3 "$M/SmallImpact_0${i}_s01.wav"; done
for i in 1 2 3; do sfx break$i 0.6 "$X/BreakGlass_0${i}_s01.wav"; done
sfx ko0 1.5 "$X"/low_frequency_explosion_000_*.wav; sfx ko1 1.1 "$X"/low_frequency_explosion_001_*.wav; sfx ko2 1.3 "$X"/explosion_crunch_001_*.wav; sfx ko3 1.0 "$X"/explosion_crunch_000_*.wav
sfx ex0 1.4 "$S/Retro Charge StereoUP 12_s05.wav"; sfx ex1 1.3 "$S/Retro Charge Magic 11_s05.wav"; sfx ex2 1.4 "$S/Retro Charge StereoUP 01_s05.wav"
sfx exBurst0 1.8 "$X/Retro Explosion Short 01_s05.wav"; sfx exBurst1 1.8 "$X/Retro Explosion Short 15_s05.wav"; sfx exBurst2 1.8 "$X/ElectricExplosion_s01.wav"; sfx exBurst3 1.8 "$S/Retro Electronic Burst 05_s05.wav"
for i in 1 2 5; do sfx summon$i 2.2 "$S/Healing Spell Impact ${i}_s08.wav"; done
sfx assist0 0.6 "$S/Retro Electric Short 03_s05.wav"; sfx assist1 0.8 "$S/Retro Electric Short 17_s05.wav"; sfx assist2 0.9 "$B/magic1.wav"
sfx tag0 0.25 "$B/swing.wav"; sfx tag1 0.2 "$B/swing2.wav"; sfx tag2 0.2 "$B/swing3.wav"; sfx tag3 0.5 "$M"/knife_slice_48kHz*.wav
sfx chase0 0.55 "$M"/knife_slice2_*.wav; sfx chase1 0.4 "$B/sword-unsheathe2.wav"; sfx chase2 0.9 "$X/Retro Explosion Swoshes 04_s05.wav"
for i in 1 2 3; do sfx wall$i 0.8 "$X/GravityBomb_0${i}_s01.wav"; done; sfx wall4 0.6 "$X/BlastImpact_01_s01.wav"; sfx wall5 0.6 "$X/BlastImpact_02_s01.wav"
sfx end0 2.2 "$S/Healing Spell Impact 3_s08.wav"; sfx end1 2.0 "$S/Healing Spell Impact 4_s08.wav"
sfx start0 0.55 "$B/sword-unsheathe3.wav"; sfx start1 0.5 "$B/sword-unsheathe5.wav"; sfx start2 0.55 "$B/sword-unsheathe.wav"
rm -rf "$TMP"; du -sh "$OUT/music" "$OUT/sfx"
