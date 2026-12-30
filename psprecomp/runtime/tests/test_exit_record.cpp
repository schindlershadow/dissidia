// Android's newest exit record can be from an earlier run (a power loss leaves none): it must not explain the last one.
#include "psp_crashreport.h"
#include <cstdio>

int main() {
    using psp_crash::exit_is_older;
    int bad = 0;
    const auto check = [&](bool ok, const char* what) { bad += !ok; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); };
    check(exit_is_older("5|native crash|a | b|1766600000000", 1766600100), "a record from before the run");
    check(!exit_is_older("5|native crash||1766600200000", 1766600100), "a record from after its start");
    check(!exit_is_older("5|native crash||1766600100999", 1766600100), "the same second");
    check(!exit_is_older("5|native crash||0", 1766600100) && !exit_is_older("", 1766600100), "no time, no record");
    auto m = psp_crash::parse_pairs("state=bg\r\ncrash_file=crash-1.txt\r\n");   // the marker as Windows writes it
    check(m["crash_file"] == "crash-1.txt" && m["state"] == "bg", "a marker with Windows line ends");
    check(psp_crash::parse_pairs("crash_file=crash-1.txt\r\n", true)["crash_file"] != "crash-1.txt", "the old reading fails it");
    return bad ? 1 : 0;
}
