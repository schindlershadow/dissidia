#pragma once
// The built-in PRO ad-hoc server (psp_adhoc_pro_server.cpp): PPSSPP's proAdhocServer protocol, hosted by this copy.
#include <string>
namespace psp_adhoc_pro_server {
bool start(int port = 27312);
void stop();
bool running();
std::string status();   // "off", "running on port 27312, 2 players", ...
}
