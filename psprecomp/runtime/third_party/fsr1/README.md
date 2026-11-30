AMD FidelityFX Super Resolution 1.0 (FSR 1: EASU upscale + RCAS sharpen), MIT licence (see LICENSE.txt).
Upstream: https://github.com/GPUOpen-Effects/FidelityFX-FSR (ffx-fsr/ffx_a.h, ffx_fsr1.h, unmodified).
The runtime does not compile these headers: src/psp_post.cpp carries a plain-GLSL (330 core / ES 300) port of the FsrEasuF / FsrRcasF
functions (full fp32, textureGather replaced by texelFetch, the same approximate rcp / rsqrt bit tricks) so it runs on the GL and the
Vulkan-through-vkgl paths and on Android. The headers are kept as the reference the port is checked against.
