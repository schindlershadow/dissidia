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
ac36b1d30b0835cf raised 1
# Crystal World (its floors are polished: flat, no rule)
747433f4cfbe9101 joints 0.7
2110fd3b196474f6 joints 0.7
bc8e7630901913ac joints 0.7
f7e3ad9982f41964 joints 0.7
37172984ddec7b46 raised 2
2c429cf59998ec39 raised 0.6                       # broken crystal
c5beac95b2c23cec raised 0.6
# Order's Sanctuary (the ground is water: no rule)
3965c607d5227d62 raised 0.84 # ribbed wings
b4232ea849aaaf07 raised 0.84
e9415e578c454048 raised 0.84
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
57dd36f712fbfd1f framed 1 1.5
2de26e62083a11b6 raised 0.6
# World of Darkness
b1e4a71372cf5b7a raised 0.84
ad1288db0566480c raised 0.84
ce1fb82352c4e6be raised 0.42
aadedf821cf9140e raised 0.5
# Lunar Subterrane
fc575e7492be4a5c framed 1 1.5
e021965422b88738 raised 1
cbf4762859b4795d raised 2
6b95c5e48e54de8e raised 2
806052ec2c403c7e raised 2
c3e94862ece6e77b raised 0.56
9033c2b15e10ae3d raised 0.7
e44c7b24be6a4a4b raised 2
047525fd75747318 bowls 1 161 127 24 176 119 20 397 284 25 331 378 16 16 430 13 43 137 8 301 100 6 364 191 7 121 384 7
5425482cac6d4093 bowls 1 19 84 9 189 102 9 227 236 14 91 246 7 300 159 6 383 292 7 301 416 8 318 395 7
e34a8800cfcb27de raised 1
2d4f9ce7e09f97b3 raised 0.9
4bddc42bffc16d43 bowls 1 154 96 17 235 347 25 397 220 17 364 193 8 302 100 5 42 139 8 123 385 7
688d3cc1364b708a bowls 1 161 127 24 176 119 20 397 284 25 331 378 16 16 430 13 43 137 8 301 100 6 121 384 7
84365bceddbae4b5 raised 0.6
a5a7e8d7d3c64619 raised 0.9
# The Rift
38307583948b3804 raised 0.56
6a085afddb22fa34 raised 0.7
42f719eb86895a3b joints 0.7 2
c782edcb952e83d2 framed 0.8 2
607680659b8b41eb joints 0.8 3
3d850448698f1539 joints 0.9 1.5
7b02b213803c8523 framed 0.7 2
a4c46c6d3dcad98f grid 0.35 64 64 4 2 2 0
25b5447bd45d1184 raised 0.7
3179fa2219c8ccf7 joints 0.98 1.5
298d29926b49c093 joints 0.7 2.5
19149ab974a32c92 joints 0.7 1.5
818e63f099226068 raised 0.7
09af12ca0178499d joints 0.6 1.5
3cf50c1d28db7121 joints 0.8 1.5
f114c0d97e915423 framed 1 2
001b77be1d726043 framed 1 2
# Kefka's Tower
3dce87778a742f7e framed 0.9 1.5
590ba5392524c885 raised 0.98
c102bd75d28aa364 raised 1
fc50966ef3a5ea29 raised 1
13d788fbabea3077 joints 0.7 1.5
8bd1a352b83f4abe raised 0.84
82f665eaf99e4463 bars 1 1.5 16 0 16 512 17 0 14 512 14 14 497 0 497 512 16 0 495 512 495 17 0 48 196 48 16 0 80 196 80 16 0 112 196 112 16 33 176 480 176 11 33 330 365 330 11 390 330 480 330 11 482 212 367 325 17 370 325 370 480 14
3d0060c37edf25fc bars 1 0 14 0 14 512 15 0 14 512 14 15 498 0 498 512 14 0 496 512 496 16 41 42 41 472 6 471 42 471 472 6 41 42 471 42 5 255 42 255 472 6 41 77 471 77 7 41 113 471 113 7 41 149 471 149 7 41 185 471 185 7 41 221 471 221 7 41 257 471 257 7 41 293 471 293 7 41 329 471 329 7 41 365 471 365 7 41 401 471 401 7 41 437 471 437 7 41 471 471 471 6
bd99f599936ee643 raised 1
cf0aafdc99f0f0e4 raised 0.7
55e2ed4f6ed4c422 raised 0.56
d28cb333044d83b8 raised 0.7
86a7aa492ea705f0 joints 0.6 1.5
aa510877ae041963 joints 0.63 1.5
1a174d490f98a3ff raised 1
558437ddf25db807 raised 1
de0656bf8af5a077 raised 0.7
6d4fb20008f372f3 raised 0.84
328852ae8b7a6fcc raised 1.2
2ca70e442ba0f2ec raised 1
114cf30c568ea9e7 framed 1 1.5
8c15ef631565795f framed 1 1.5
0eb45e1231147c20 framed 0.8 2
452a25af615604eb framed 1.5 1.5
282f74e77f4e6d95 framed 0.9 2
8b56a0ff11575500 framed 0.8 1.5
# Planet's Core
44405d7798f91d01 raised 0.84
f8a85609333875e1 raised 0.84
95aa4f6b90da799f raised 1.5
371547e036c56fb8 raised 1
e43513bce04a085b raised 1
7d84cb368a61c7cd framed 1 1.5
00814fad5bc74bb3 rects 0.7 8 8 114 114 8 140 374 504
7755ed38f7a611f7 rects 0.7 8 8 370 504 402 8 504 504
d13889c241f2c17d rects 0.7 8 8 240 504 270 270 504 504
e44c601c4163346f framed 0.8 2
# Ultimecia's Castle
e2f58004ca93d280 raised 0.7
f24fdc7b4d48ebd3 joints 0.7 -2
e501ea952bba06b7 raised 0.6
f52fc6a75642e3e6 rects 2 0 0 44 180 90 0 133 180 179 0 222 180 264 0 304 180 0 175 304 180 0 187 304 330 0 337 304 351 0 340 44 512 90 340 133 512 179 340 222 512 264 340 304 512 311 0 512 126 311 133 512 384 311 392 512 512
de9a4df83bcee74b joints 0.6 1.5
d69893b015a978e4 joints 0.6 1.5
22e96a4f4d6c9246 joints 0.6 1.5
5244b05fa6aea95e raised 0.56
65a06bc4cb425954 joints 0.6 1.5
ab08d07b8cd1dd2b raised 0.7
64e915e20f76c22e rects 2 0 0 44 312 90 0 133 312 179 0 222 312 264 0 304 312 0 305 304 332 0 339 304 492 311 0 512 122 311 128 512 332 311 339 512 492 0 498 512 512
91832fe2aee0238d joints 0.84 1.5
2028434c2bd78659 joints 0.84 1.5
e487e3d6aabbb862 joints 0.6 1.5
cd31308daba0a54a joints 0.6 1.5
86f7a1b9009b7f24 framed 1 -2
ccf07e2fe95b2f33 framed 1 -2
4cd297fed744e959 raised 0.7
04337b366238f077 joints 0.7 1.5
0ce5c861f1199404 raised 2.5
4a60a4266ad85fd4 raised 2.5
332a04427d033839 raised 2.5
bd9d324d754c020e joints 0.8 2
d202ee8c6360028d raised 0.5
e24ba250e2fc43cd raised 0.8
# Crystal World
0ffabf7e0e6f930a raised 0.4
8c98ff1f57575641 raised 0.7
4574e1d51bf48a33 raised 0.7
c091b154ef0a01d3 raised 0.7
b8715c9042d2bfef raised 0.7
# Dream's End
f9a4dbe8ab204c56 raised 0.84
09758cba0b268c26 raised 0.56
128808f3419535cd raised 0.56
8475627e0858f9b7 raised 0.56
87185b5828707852 framed 1.2 1.5
e496da98edda8e54 raised 0.56
603a4c422985d417 raised 0.56
3c80e2106da934c7 raised 0.56
9b7438159586b974 raised 0.84
46759f19499ceaa7 raised 0.56
e8378e97d90695db raised 0.56
7b57ecc0ec530cea framed 0.9 1.5
23110e5586a26a08 raised 1.2
4e78ab8b6cec8504 raised 1.2
6a8119194a5caab4 raised 1
061bde9235bf5dda framed 1.2 1.5
6c8b9bf9435e9f43 raised 0.9
f3760199a5d8fae3 framed 1.2 1.5
b197f7b397e7ae00 raised 1.5
34e066f14d298891 raised 1.2
14ac2050f78a5976 framed 1.2 1.5
f8dc1a6bd284cc6f raised 1.5
2d92ecc79b3a44ae raised 1.5
338789a2001a95a4 joints 0.6 2
# Order's Sanctuary
f18715b69a3a088f raised 0.7
a07e3224c4e130e7 raised 0.7
# Sky Fortress Bahamut
4e7a776559967739 joints 0.7 1.5
81e0ba1ac64e8d5e joints 0.7 1.5
681d73afbddc7d96 joints 0.84 1.5
974338e5baea6e97 joints 0.7 1.5
122b09292525ae66 joints 0.7 1.5
69e0422462f98ba5 joints 0.7 1.5
1f0675745fdd3571 joints 0.7 1.5
2ee1ab4ac898e3da joints 0.7 1.5
a242030713ce5e8f raised 0.84
7a5b0ebf0daa024f joints 0.7 1.5
47490422b65bf319 joints 0.7 1.5
2e8d129d2b07c4d4 joints 0.7 1.5
ddf13f8d709e9d87 raised 1
f5d471798f51e74b joints 0.6 1.5
2575b6eca6c34d65 joints 0.84 1.5
112c3a127a099132 joints 0.84 1.5
7381892dd2610d85 joints 0.84 1.5
38ffc0b6892e4f0b joints 0.84 1.5
48c7633fe676b33b joints 0.84 1.5
f205853ccd657192 joints 0.84 1.5
60743d31524aabfd joints 0.7 1.5
6b7decd0e3d54770 joints 0.7 1.5
e22053a906a775c7 joints 0.7 1.5
3b428525a9df40f5 joints 0.7 1.5
c02d7549560347d3 joints 0.84 1.5
09c0ef662fe05bda framed 1.2 1.5
06ee6166b7ca95db raised 0.8
6b15d80c5d79129a framed 0.8 2
062eb39831efbb90 framed 1 1.5
0477ec4b73152ae8 framed 1 1.5
036fee0062eea9f6 framed 0.8 2
1d6cb9da5a9ce838 joints 0.7 2
8188b4290bf54209 framed 0.7 2
# Orphan's Cradle
ae0de404f719e3ea raised 0.84
b95dde5bc7442e74 joints 0.7 1.5
0097b1da884f6a51 joints 0.7 1.5
87b88536d5bcf34b raised 1
d371490e16a9bb7f raised 0.84
0d0445e23628dfdf raised 0.7
81d45b8691fd29cc joints 0.6 1.5
96d150e9ec136d96 joints 0.7 1.5
34a9f64cd93bfc63 joints 0.6 1.5
2d007fe45b94f777 raised 0.98
da8d508c364eaaf0 joints 0.7 1.5
b8e7c8798969bbff raised 0.56
0e983fe85d48437c raised 0.84
bef46c5d01b497bf raised 0.7
2b307dc8d7eff4b7 framed 0.8 1.5
3657785eaf4aac2c raised 0.8
# Pandaemonium - Top Floor
103c3babfcbdf561 raised 1
aae8daa33aff4b63 raised 1
f963b3175ce3c7fe raised 1
243354c957222227 raised 1
bae420dab239f808 raised 0.56
38e1e67061e54424 raised 0.7
d321cf89a8bfea6d raised 0.7
42f11048c387c48e raised 0.5
# Crystal Tower
56da3ae1d735ee11 raised 0.56
0aa52c0375d52fdf raised 0.98
c668f568a664fbcb raised 0.56
24b650d560781aeb raised 0.98
7af4cc17b9c49da0 raised 0.56
574d4b169fdf7c90 raised 0.56
a25a35e5f5e30639 raised 0.56
e66d9a52197b1e88 raised 0.98
ae6970728b46c1ad joints 0.7 1.5
b7c687fa5c63d2e6 joints 1 1.5
6d9bbba827704804 joints 0.84 1.5
646ad46c6ad282f1 raised 0.56
6daa0e0ad8a1eb41 joints 0.7 1.5
30df708d31451a4c raised 0.98
5e9b6511c074bad3 raised 0.56
92c41c1c07729bc7 raised 0.7
b848be58e041e094 raised 0.5
08b1e0796535de45 raised 0.9
aa839d1ad95034ab joints 0.5 3
# Phantom Train
a5fcf3965310a499 raised 0.7
29efa24d77fcf6c8 raised 0.56
16836a4f4e9a62cf raised 0.7
96ef4619ba69c62d raised 0.7
177c4f4dd13057c5 joints 0.6 1.5
9a2bab4561b39f76 raised 0.7
15d5c01ebc0d5d3d raised 0.7
05157681fb7ef228 raised 0.7
5285266280825fdf raised 0.7
fe972d4a94c70695 joints 0.6 1.5
3ac628b017ee8260 joints 0.6 1.5
37bf4956b3e6eb31 raised 0.84
364761823d27e543 raised 1
dcc56dd129f80345 joints 0.6 1.5
5e0f7aae3ed40274 raised 0.8
fdb980e4c6915bed framed 0.7 1.5
# M.S. Prima Vista
017e11a21664c5af joints 0.7 1.5
d1d065c29d86cd33 joints 0.7 1.5
4368b4a49f6c6336 joints 0.6 1.5
7531e37e4a58de57 joints 0.7 1.5
74e6878e4fb285dd joints 0.7 1.5
24ea28c563d8d6c4 joints 0.6 1.5
107af96119bc8ae4 raised 0.7
5cc74db971f4e093 joints 0.7 1.5
524d01af68899514 joints 0.7 1.5
eda02a3fd5474473 joints 0.98 1.5
cfdfdd06661b6fd9 joints 0.7 1.5
dc54968e62c834f9 raised 0.7
d5609918cb790f6e framed 1.2 1.5
432ba00f06a8ca81 framed 0.6 1.5
48c34b30390d5e2f framed 0.7 1.5
f1a40216ccc09cbd framed 0.9 1.5
# Edge of Madness (bones and skulls)
31733275ff0ddc30 raised 1
8cd9f6a9d85d8ade raised 1
93f62772b6de84ac raised 1
ad458f9b77e4d8ac raised 1
c4cfde611dc32395 raised 1
eadab498dc5961f8 raised 1
6cbfbb8d62bbdee0 raised 0.84
d6b06959c2f3783e raised 0.84
c3bd52501b7cf337 raised 0.84
44d34ad248d45a6b raised 0.84
50ad9835c4f935f9 raised 0.84
4e1e73f29b505195 raised 0.84
2a63e7fd5c76a003 raised 0.84
9f6a3903116604fd raised 0.7
efd8682565418df4 raised 0.7
6abc458ff5a554dc raised 0.7
95ce83244375b195 raised 0.7
8de54ec9da3a1783 raised 0.7
dee92d3aa3c670d8 raised 0.7
a33c253f032c1603 raised 0.7
a3ac9d7b0743dcf4 raised 0.7
f5d84e43d4f9540e raised 1
c5ed56d5cbbd8fbd raised 1.2
8c1c5ae3ecec7220 raised 1.2
0aafff3df1d74d84 raised 1.2
9e08645b1a0e9521 bowls 0.9 62 60 16 343 79 14 468 154 12 258 239 17 81 272 12 414 308 17 185 435 18
)RULES";
void dissidia_register_relief() { psp_relief_set_builtin(k_rules); }
