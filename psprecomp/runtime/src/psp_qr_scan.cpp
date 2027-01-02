// psp_qr_scan.cpp - see psp_qr_scan.h.
#include "psp_qr_scan.h"
#include "../third_party/quirc/quirc.h"

#include <cstring>
#include <memory>
#ifdef __ANDROID__
#include "psp_android.h"
#endif

namespace psp_qr_scan {

std::string decode(const uint8_t* grey, int w, int h, int stride) {
    if (!grey || w < 21 || h < 21 || stride < w) return "";
    const std::unique_ptr<quirc, void (*)(quirc*)> q(quirc_new(), quirc_destroy);
    if (!q || quirc_resize(q.get(), w, h) < 0) return "";
    uint8_t* to = quirc_begin(q.get(), nullptr, nullptr);
    for (int y = 0; y < h; y++) std::memcpy(to + size_t(y) * size_t(w), grey + size_t(y) * size_t(stride), size_t(w));
    quirc_end(q.get());
    const auto code = std::make_unique<quirc_code>();
    const auto data = std::make_unique<quirc_data>();
    for (int i = 0; i < quirc_count(q.get()); i++) {
        quirc_extract(q.get(), i, code.get());
        if (quirc_decode(code.get(), data.get()) == QUIRC_SUCCESS && data->payload_len > 0) return std::string(reinterpret_cast<const char*>(data->payload), size_t(data->payload_len));
    }
    return "";
}

#ifdef __ANDROID__
bool available() { static const bool yes = psp_android_qr_call("available") == "yes"; return yes; }
std::string start() { const std::string r = psp_android_qr_call("start"); return r == "ok" ? "" : r.empty() ? "The camera cannot be used" : r; }
State poll(std::string* text) {   // "" while open, "!cancel", "!error <text>", "=<the code's text>"
    const std::string r = psp_android_qr_call("poll");
    if (r.empty()) return State::Open;
    if (r[0] == '=') { *text = r.substr(1); return State::Done; }
    if (r.compare(0, 7, "!error ") == 0) { *text = r.substr(7); return State::Failed; }
    return State::Cancelled;
}
#else
bool available() { return false; }
std::string start() { return "No camera"; }
State poll(std::string*) { return State::Cancelled; }
#endif

}  // namespace psp_qr_scan
