// Test stub: psp_spectate_cfg's identity-key sync hooks used by psp_cloud_service.cpp.
// The real psp_spectate_cfg.cpp pulls in HTTP / Discord / the release version; the cloud tests need no key.
#include "psp_achievements.h"
#include "psp_spectate_cfg.h"
namespace psp_spectate_cfg {
std::string key_export() { return {}; }
bool key_import(const std::string&) { return false; }
}
// The RetroAchievements login, held here so test_cloud_service.cpp can look at it.
std::string g_stub_login; bool g_stub_login_fresh = false;
namespace psp_ach {
std::string key_export(bool* fresh) { *fresh = g_stub_login_fresh; return g_stub_login; }
void key_exported(const std::string&) { g_stub_login_fresh = false; }
bool key_import(const std::string& t) { if (!g_stub_login.empty()) return false; g_stub_login = t; return true; }
}
