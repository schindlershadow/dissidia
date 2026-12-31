// psp_crashreport.h - did the previous run end abnormally? (the "send a bug report?" popup at the next start, shown by psp_settings.cpp)
//
// A marker file `running.marker` (in the game's working folder) is written at start and removed on a normal quit;
// finding it at the next start means a crash (fatal signals also leave `crash-<time>.txt`), a killed freeze, kill -9 or
// power loss. Not counted: normal quit (incl. SIGTERM), another running copy, an Android background kill unless
// ApplicationExitInfo says it crashed.
//
// PSPRECOMP_CRASHPOPUP=0 never asks; =1 asks even in test runs.
#pragma once
#include <cstdlib>
#include <ctime>
#include <map>
#include <sstream>
#include <string>

namespace psp_crash {

struct Previous {
    bool abnormal = false;
    std::string reason;    // one line for the dialog and the report: "crash (SIGSEGV)", "no clean exit (killed, frozen or power loss)", "Android: native crash"
    std::string detail;    // the facts for the report, "key=value" lines (signal, crash file, Android exit info, last version)
    std::time_t start = 0; // when the crashed run started (crash files older than this belong to earlier runs)
    std::string crash_file;
};

/// Android's exit record "reason|name|description|time in ms" (psp_android_last_exit): from before a run that started at `start`? (That time is in whole seconds.)
inline bool exit_is_older(const std::string& record, std::time_t start) {
    const size_t p = record.rfind('|');
    const long long ms = p == std::string::npos ? 0 : std::atoll(record.c_str() + p + 1);
    return ms > 0 && ms / 1000 < static_cast<long long>(start);
}

/// "key=value" lines. Windows writes the marker with \r\n: a \r left on the value made the crash file's name one that does not exist, so a crash was reported as
/// "no clean exit" (keep_cr = PSPRECOMP_CRASHMARK_CR_OLD=1).
inline std::map<std::string, std::string> parse_pairs(const std::string& s, bool keep_cr = false) {
    std::map<std::string, std::string> m;
    std::istringstream is(s);
    std::string line;
    while (std::getline(is, line)) {
        if (!keep_cr && !line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos) m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return m;
}

/// Early in main (after the settings were read): looks at the marker of the previous run, writes this run's marker, installs the crash handler.
void begin();
/// The previous run's verdict (valid after begin()).
const Previous& previous();
/// The run ended the normal way: the marker goes away. Safe to call more than once and from atexit.
void mark_clean_exit();
/// Android: the app went to / came back from the background (updates the marker). install_event_watch() hooks it up (needs SDL's event system).
void set_background(bool bg);
void install_event_watch();
/// True when a popup should be shown for the previous run (abnormal, not a test run, PSPRECOMP_CRASHPOPUP not 0).
bool popup_wanted();

}  // namespace psp_crash
