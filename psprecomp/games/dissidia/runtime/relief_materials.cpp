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
# --- other stages: textures that are not here are flat on purpose (sky, water, grass, glass, flush inlay)
# Old Chaos Shrine
9e5259f666415768 raised 0.5
e4c01b4f1cf02f96 raised 0.5
57795f5123bdb18c raised 0.5
2b25587c84d284bd raised 0.5
f3a7db2fb29c5bbe raised 0.5
9d77f151284803ef raised 0.5
d87ed00203a32ef0 raised 0.5
559310a643bb4610 raised 0.5
28755feb5600f085 raised 0.5
1ed421d54f39c775 raised 0.5
43501f8f97cdd501 raised 0.5
# World of Darkness
b1e4a71372cf5b7a raised 0.6
ad1288db0566480c raised 0.6
ce1fb82352c4e6be raised 0.3
# Lunar Subterrane
fc575e7492be4a5c raised 0.7
e021965422b88738 raised 0.4
cbf4762859b4795d raised 0.8
6b95c5e48e54de8e raised 0.8
806052ec2c403c7e raised 0.8
c3e94862ece6e77b raised 0.4
9033c2b15e10ae3d raised 0.5
# The Rift
38307583948b3804 raised 0.4
6a085afddb22fa34 raised 0.5
42f719eb86895a3b joints 0.2
c782edcb952e83d2 joints 0.5
607680659b8b41eb joints 0.2
3d850448698f1539 joints 0.5
7b02b213803c8523 raised 0.4
a4c46c6d3dcad98f grid 0.35 64 64 4 2 2 0
25b5447bd45d1184 raised 0.5
3179fa2219c8ccf7 joints 0.7
298d29926b49c093 joints 0.4
19149ab974a32c92 joints 0.5
818e63f099226068 raised 0.5
09af12ca0178499d joints 0.4
3cf50c1d28db7121 joints 0.5
f114c0d97e915423 raised 0.5
001b77be1d726043 raised 0.5
# Kefka's Tower
3dce87778a742f7e raised 0.6
590ba5392524c885 raised 0.7
c102bd75d28aa364 raised 0.9
fc50966ef3a5ea29 raised 0.9
13d788fbabea3077 joints 0.5
8bd1a352b83f4abe raised 0.6
82f665eaf99e4463 raised 0.8
3d0060c37edf25fc raised 0.8
bd99f599936ee643 raised 0.9
cf0aafdc99f0f0e4 raised 0.5
55e2ed4f6ed4c422 raised 0.4
d28cb333044d83b8 raised 0.5
86a7aa492ea705f0 joints 0.4
aa510877ae041963 joints 0.45
1a174d490f98a3ff raised 0.9
558437ddf25db807 raised 0.9
de0656bf8af5a077 raised 0.5
6d4fb20008f372f3 raised 0.6
# Planet's Core
44405d7798f91d01 raised 0.6
f8a85609333875e1 raised 0.6
95aa4f6b90da799f raised 0.8
371547e036c56fb8 raised 0.8
e43513bce04a085b raised 0.8
# Ultimecia's Castle
e2f58004ca93d280 raised 0.5
f24fdc7b4d48ebd3 joints 0.5
e501ea952bba06b7 joints 0.4
f52fc6a75642e3e6 raised 0.5
de9a4df83bcee74b joints 0.4
d69893b015a978e4 joints 0.4
22e96a4f4d6c9246 joints 0.4
5244b05fa6aea95e raised 0.4
65a06bc4cb425954 joints 0.4
ab08d07b8cd1dd2b raised 0.5
64e915e20f76c22e raised 0.5
91832fe2aee0238d joints 0.6
2028434c2bd78659 joints 0.6
e487e3d6aabbb862 joints 0.4
cd31308daba0a54a joints 0.4
86f7a1b9009b7f24 raised 0.6
ccf07e2fe95b2f33 raised 0.6
4cd297fed744e959 raised 0.5
04337b366238f077 joints 0.5
# Crystal World
0ffabf7e0e6f930a raised 0.4
8c98ff1f57575641 raised 0.7
4574e1d51bf48a33 raised 0.7
c091b154ef0a01d3 raised 0.7
b8715c9042d2bfef raised 0.7
# Dream's End
f9a4dbe8ab204c56 raised 0.6
09758cba0b268c26 raised 0.4
128808f3419535cd raised 0.4
8475627e0858f9b7 raised 0.4
87185b5828707852 raised 0.4
e496da98edda8e54 raised 0.4
603a4c422985d417 raised 0.4
3c80e2106da934c7 raised 0.4
9b7438159586b974 raised 0.6
46759f19499ceaa7 raised 0.4
e8378e97d90695db raised 0.4
# Order's Sanctuary
f18715b69a3a088f raised 0.5
a07e3224c4e130e7 raised 0.5
# Sky Fortress Bahamut
4e7a776559967739 joints 0.5
81e0ba1ac64e8d5e joints 0.5
681d73afbddc7d96 joints 0.6
974338e5baea6e97 joints 0.5
122b09292525ae66 joints 0.5
69e0422462f98ba5 joints 0.5
1f0675745fdd3571 joints 0.5
2ee1ab4ac898e3da joints 0.5
a242030713ce5e8f raised 0.6
7a5b0ebf0daa024f joints 0.5
47490422b65bf319 joints 0.5
2e8d129d2b07c4d4 joints 0.5
ddf13f8d709e9d87 raised 0.8
f5d471798f51e74b joints 0.4
2575b6eca6c34d65 joints 0.6
112c3a127a099132 joints 0.6
7381892dd2610d85 joints 0.6
38ffc0b6892e4f0b joints 0.6
48c7633fe676b33b joints 0.6
f205853ccd657192 joints 0.6
60743d31524aabfd joints 0.5
6b7decd0e3d54770 joints 0.5
e22053a906a775c7 joints 0.5
3b428525a9df40f5 joints 0.5
c02d7549560347d3 joints 0.6
# Orphan's Cradle
ae0de404f719e3ea raised 0.6
b95dde5bc7442e74 joints 0.5
0097b1da884f6a51 joints 0.5
87b88536d5bcf34b raised 0.8
d371490e16a9bb7f raised 0.6
0d0445e23628dfdf raised 0.5
81d45b8691fd29cc joints 0.4
96d150e9ec136d96 joints 0.5
34a9f64cd93bfc63 joints 0.4
2d007fe45b94f777 raised 0.7
da8d508c364eaaf0 joints 0.5
b8e7c8798969bbff raised 0.4
0e983fe85d48437c raised 0.6
bef46c5d01b497bf raised 0.5
# Pandaemonium - Top Floor
103c3babfcbdf561 raised 0.8
aae8daa33aff4b63 raised 0.8
f963b3175ce3c7fe raised 0.8
243354c957222227 raised 0.8
bae420dab239f808 raised 0.4
38e1e67061e54424 raised 0.5
d321cf89a8bfea6d raised 0.5
# Crystal Tower
56da3ae1d735ee11 raised 0.4
0aa52c0375d52fdf raised 0.7
c668f568a664fbcb raised 0.4
24b650d560781aeb raised 0.7
7af4cc17b9c49da0 raised 0.4
574d4b169fdf7c90 raised 0.4
a25a35e5f5e30639 raised 0.4
e66d9a52197b1e88 raised 0.7
ae6970728b46c1ad joints 0.5
b7c687fa5c63d2e6 joints 0.8
6d9bbba827704804 joints 0.6
646ad46c6ad282f1 raised 0.4
6daa0e0ad8a1eb41 joints 0.5
30df708d31451a4c raised 0.7
5e9b6511c074bad3 raised 0.4
92c41c1c07729bc7 raised 0.5
# Phantom Train
a5fcf3965310a499 raised 0.5
29efa24d77fcf6c8 raised 0.4
16836a4f4e9a62cf raised 0.5
96ef4619ba69c62d raised 0.5
177c4f4dd13057c5 joints 0.4
9a2bab4561b39f76 raised 0.5
15d5c01ebc0d5d3d raised 0.5
05157681fb7ef228 raised 0.5
5285266280825fdf raised 0.5
fe972d4a94c70695 joints 0.3
3ac628b017ee8260 joints 0.4
37bf4956b3e6eb31 raised 0.6
364761823d27e543 raised 0.8
dcc56dd129f80345 joints 0.4
# M.S. Prima Vista
017e11a21664c5af joints 0.5
d1d065c29d86cd33 joints 0.5
4368b4a49f6c6336 joints 0.4
7531e37e4a58de57 joints 0.5
74e6878e4fb285dd joints 0.5
24ea28c563d8d6c4 joints 0.3
107af96119bc8ae4 raised 0.5
5cc74db971f4e093 joints 0.5
524d01af68899514 joints 0.5
eda02a3fd5474473 joints 0.7
cfdfdd06661b6fd9 joints 0.5
dc54968e62c834f9 raised 0.5
# Edge of Madness (bones and skulls)
31733275ff0ddc30 raised 0.8
8cd9f6a9d85d8ade raised 0.8
93f62772b6de84ac raised 0.8
ad458f9b77e4d8ac raised 0.8
c4cfde611dc32395 raised 0.8
eadab498dc5961f8 raised 0.8
6cbfbb8d62bbdee0 raised 0.6
d6b06959c2f3783e raised 0.6
c3bd52501b7cf337 raised 0.6
44d34ad248d45a6b raised 0.6
50ad9835c4f935f9 raised 0.6
4e1e73f29b505195 raised 0.6
2a63e7fd5c76a003 raised 0.6
9f6a3903116604fd raised 0.5
efd8682565418df4 raised 0.5
6abc458ff5a554dc raised 0.5
95ce83244375b195 raised 0.5
8de54ec9da3a1783 raised 0.5
dee92d3aa3c670d8 raised 0.5
a33c253f032c1603 raised 0.5
a3ac9d7b0743dcf4 raised 0.5
)RULES";
void dissidia_register_relief() { psp_relief_set_builtin(k_rules); }
