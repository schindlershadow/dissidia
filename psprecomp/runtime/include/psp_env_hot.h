// psp_env_hot.h: ENV_HOT(name) reads an environment variable once per call site (getenv walks the whole environment on
// every call). debug / test flags read with std::getenv in per-frame and per-fighter code made ~100k getenv calls a
// second on the game thread (the game module: PSPRECOMP_XMOD_INTERP_ALL alone 11.6 M in a 2 minute online fight).
#pragma once
#include <cstdlib>
inline bool env_hot_old() { static const bool o = std::getenv("PSPRECOMP_ENVONCE_OLD") != nullptr; return o; }
#define ENV_HOT(name) ([]() -> const char* { static const char* e = std::getenv(name); return env_hot_old() ? std::getenv(name) : e; }())
