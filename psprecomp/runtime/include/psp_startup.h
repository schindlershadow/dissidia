// Start-up timeline: "[STARTUP] <ms since the process started> ms (+<since the last mark>) <what>" lines in the log, so a slow start can be
// read from last_run.log (a phone's log has no clock). The first mark also says how long the process lived before main() (Android: zygote
// fork, library load, SDL's Java side). PSPRECOMP_STARTUP_LOG=0 turns the lines off.
#pragma once
void psp_startup_mark(const char* what);
