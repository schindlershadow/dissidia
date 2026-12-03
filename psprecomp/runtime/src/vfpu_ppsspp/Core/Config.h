// Stand-in for PPSSPP's Core/Config.h: only the VFPU accuracy switch the interpreter reads.
#pragma once
struct VfpuConfig { bool bAccurateVdot = true; bool bDotPairwise = false; bool bPpssppJit = false; };
extern VfpuConfig g_Config;
