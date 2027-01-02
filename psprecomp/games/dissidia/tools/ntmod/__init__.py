"""Dissidia NT (PC, Free Edition) -> Dissidia 012 character mods, built on the player's own machine from their own
NT install (no NT data is shipped). Pure Python + numpy (+ Pillow for textures): runs in the setup app on desktop
and on Android.

  archive   NT file system: COMMON/<sha256> files, the index, GMPK packages (decrypt, decompress, split)
  g1t       NT textures (G1T: BC1 / BC3) -> RGBA arrays
"""

import os

if os.environ.get('NTMOD_SAME'):        # nt_fighter.py's build, in each of its processes
    from . import same
    same.install()
