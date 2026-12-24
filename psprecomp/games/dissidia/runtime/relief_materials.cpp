// Dissidia 012: the shape of the stage textures for the surface relief (psp_relief_height.h). A texture that is not listed stays flat.
#include "psp_relief_height.h"

static const char k_rules[] = R"RULES(
# Think of the real thing: a floor is flat slabs with cut joints (inlay lies flush), a lattice or a frame stands out, brick has sunk mortar.
# Old Chaos Shrine
e9a1672dcb6eced8 grid 0.6 256 256 16 7 7 0 104 149 13   # floor: four slabs, their edge is the gold line with its notches
a1ba4e33471af5f9 raised 0.45                      # outer floor, carved panels
027f3cc164ff3da7 joints 0.5                       # brick
b4356540bd29669d raised 0.9                       # broken rock
d7459a739928ca4b raised 0.6
219b321f37c1b07e raised 0.5
16af30d15d9277b1 raised 0.5                       # gold frames on stone panels
26e47f20e5010e99 raised 0.5
28c534600652366b raised 0.5
424ce5b853baa512 raised 0.5
44950d6546c5dabc raised 0.5
539660184f62b100 raised 0.5
92ba9a70402b37cb raised 0.5
977d1993764c3b3f raised 0.5
ca794ba6afda7d77 raised 0.5
d09c86253dcf6422 raised 0.5
ec3f27bc06a75fc4 raised 0.5
fbbdae4ec6bb67fd raised 0.5
fd60b105971fda12 raised 0.5
# Pandaemonium
89d4a50ccf71cf29 grid 0.5 126 83.8 8 8 8 63       # brick floor (its joints are painted light)
e08f5a4fddfed630 rects 0.4 8 8 249 249 263 8 504 249 8 263 249 504 263 263 504 504
0a987e3f2e882996 joints 0.6                       # cracks
444628202540e35b raised 0.6                       # stone cells
5dabeaab73c17563 raised 0.6
67cc099e23143907 raised 0.7
e68e44c46da893fa raised 0.5
cc9a2b1899d3850a raised 0.4
f196a43734649faf raised 0.8
3d348b7afe4bcd22 raised 0.8
bfcfe816e0f253f6 raised 0.8
a30b804799559002 raised 0.8
10340e86ba28f6da raised 1                         # crystal cells
19de3ebb54089e8b raised 1
1d3fe15e156c1e18 raised 1
20efaf0d8e5161b7 raised 1
2754eba465494ef1 raised 1
2d1bdb2370ee52f1 raised 1
333198f627f84293 raised 1
4cdd2dd6227fdc93 raised 1
5079c9965429a449 raised 1
55526d9bc73b5a9e raised 1
ce70e69ed88a8f68 raised 1
da66d07b34fe26f1 raised 1
db1c7c5ea8ae2d2d raised 1
# Crystal World (its floors are polished: flat, no rule)
747433f4cfbe9101 joints 0.35                       # long crystals side by side
2110fd3b196474f6 joints 0.35
bc8e7630901913ac joints 0.35
f7e3ad9982f41964 joints 0.35
37172984ddec7b46 raised 0.7                       # columns, bright edges
2c429cf59998ec39 raised 0.6                       # broken crystal
c5beac95b2c23cec raised 0.6
# Order's Sanctuary (the ground is water: no rule)
3965c607d5227d62 raised 0.6                       # ribbed wings
b4232ea849aaaf07 raised 0.6
e9415e578c454048 raised 0.6
)RULES";
void dissidia_register_relief() { psp_relief_set_builtin(k_rules); }
