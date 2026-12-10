// Test stub: psp_spectate_cfg's identity-key sync hooks used by psp_cloud_service.cpp.
// The real psp_spectate_cfg.cpp pulls in HTTP / Discord / the release version; the cloud tests need no key.
#include "psp_spectate_cfg.h"
namespace psp_spectate_cfg {
std::string key_export() { return {}; }
bool key_import(const std::string&) { return false; }
}
