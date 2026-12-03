# Credits and licences of everything bundled in the web app

No game asset of any kind is in this repository. Character models, animations and textures are only ever read from the viewer's own
Dissidia 012 ISO, inside the viewer's browser (`src/iso/`), and are never uploaded, stored or committed.

## Stand-in figures (used when the viewer has not loaded an ISO)

| Asset | Author | Licence | Source |
|---|---|---|---|
| `public/models/{Knight,Mage,Barbarian,Rogue}.glb` | Kay Lousberg (KayKit) | **CC0 1.0** (public domain dedication; credit appreciated, not required) | KayKit "Adventurers Character Pack 1.0", https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0 (its `LICENSE.txt` is copied to `public/models/KAYKIT_LICENSE.txt`) |

The glb files are the pack's characters with unused clips, scale/translation tracks and morph targets stripped to shrink them
(~0.5 MB each instead of 3.6 MB). Licence verified by reading the pack's `LICENSE.txt` (CC0, "free to use in personal, educational and
commercial projects") on 3 Dec 2026. No Mixamo asset, no Sketchfab asset, no CC-BY asset is used.

## Fonts (SIL Open Font License 1.1, installed from npm through `@fontsource`)

* Cinzel (headings, HUD letters) - The Cinzel Project Authors, https://github.com/NDISCOVER/Cinzel
* EB Garamond (body text and all digits, through a `unicode-range` face named "Digits") - Octavio Pardo, Georg Duffner, https://github.com/octaviopardo/EBGaramond12

## Code

* three.js (MIT) - rendering, `GLTFLoader`, `OrbitControls`, `SkeletonUtils`.
* Vite (MIT), ws (MIT), playwright-core (Apache-2.0): build and test tooling only.
* `src/iso/gmo.js`, `src/iso/isofs.js`: ported from this repository's own `studio/` (GMO/GIM parsing, ISO + PACKAGE.BIN reader).
