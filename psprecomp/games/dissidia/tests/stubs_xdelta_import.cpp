// What xdelta_import.cpp needs from the runtime, for run_xdelta_import_test.sh: it runs the installer's own start-up path.
#include <cstdint>
#include <string>
#include "psp_settings.h"
void psp_init_data_sections(uint8_t*) {}
void psp_settings_add_mod_installer(const PspModInstaller&) {}
std::string psp_io_ms0_host_path() { return "./ms0"; }
void dissidia_xdelta_register_installer();
int main() { dissidia_xdelta_register_installer(); return 2; }   // (exits by itself with the result)
