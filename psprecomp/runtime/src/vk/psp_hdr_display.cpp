// Is a display in HDR mode now? The surface's HDR formats do not say so: Mesa and some Windows drivers list them on an SDR
// display too, and the system then tone maps the game back to SDR. HDR Output is on by default only when this says yes.
// Also the display's peak brightness, for the highlights (HDR Peak Brightness = Auto), and the system's white (HDR Paper White = Auto).
#include "psp_vk_context.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <vector>
#include <windows.h>
#include <dxgi1_6.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <SDL.h>
#include <glob.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#endif

namespace pspvk {

// The highest "desired content max luminance" in an EDID's HDR static metadata blocks (CTA-861 extensions), in nits; 0 = none.
int edid_hdr_peak(const uint8_t* e, size_t n) {
    for (size_t o = 128; o + 128 <= n; o += 128) {
        const uint8_t* x = e + o;
        if (x[0] != 2) continue;
        const size_t end = x[2] < 127 ? x[2] : 127;
        for (size_t i = 4; i < end; i += (x[i] & 31u) + 1u)
            if (x[i] >> 5 == 7 && (x[i] & 31) >= 4 && i + 4 < end && x[i + 1] == 6 && x[i + 4]) return static_cast<int>(50.0 * std::exp2(x[i + 4] / 32.0) + 0.5);
    }
    return 0;
}

std::string edid_id(const uint8_t* e, size_t n) {
    if (n < 128 || e[1] != 0xFF) return "";
    const int m = e[8] << 8 | e[9];
    char s[24];
    std::snprintf(s, sizeof s, "%c%c%c %02X%02X", '@' + (m >> 10 & 31), '@' + (m >> 5 & 31), '@' + (m & 31), e[11], e[10]);
    std::string r = s;
    for (size_t d = 54; d <= 108; d += 18)   // the descriptor that holds the name
        if (!e[d] && !e[d + 1] && e[d + 3] == 0xFC) { r += ' '; for (size_t i = d + 5; i < d + 18 && e[i] >= ' '; i++) r += static_cast<char>(e[i]); }
    while (r.back() == ' ') r.pop_back();
    return r;
}

#if defined(_WIN32)
// The brightness Windows shows SDR content at ("SDR content brightness"), of the first display with advanced colour on; 0 = unknown.
static int windows_sdr_white() {
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS) return 0;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) != ERROR_SUCCESS) return 0;
    for (UINT32 i = 0; i < np; i++) {
        struct { DISPLAYCONFIG_DEVICE_INFO_HEADER h; UINT32 value[3]; } col{}, white{};   // written out: older SDK headers lack them
        auto ask = [&](auto& q, int type, UINT32 size) {
            q.h.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(type); q.h.size = size;
            q.h.adapterId = paths[i].targetInfo.adapterId; q.h.id = paths[i].targetInfo.id;
            return DisplayConfigGetDeviceInfo(&q.h) == ERROR_SUCCESS;
        };
        if (ask(col, 9, sizeof(DISPLAYCONFIG_DEVICE_INFO_HEADER) + 12) && (col.value[0] & 2) &&          // GET_ADVANCED_COLOR_INFO: advancedColorEnabled
            ask(white, 11, sizeof(DISPLAYCONFIG_DEVICE_INFO_HEADER) + 4)) return static_cast<int>(white.value[0] * 80 / 1000);   // GET_SDR_WHITE_LEVEL: 1000 = 80 nits
    }
    return 0;
}

HdrDisplay hdr_display() {   // one caller at a time (hdr_display_now)
    using Create = HRESULT(WINAPI*)(REFIID, void**);
    static HMODULE lib = LoadLibraryA("dxgi.dll");
    static Create create = lib ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(lib, "CreateDXGIFactory1"))) : nullptr;
    static IDXGIFactory1* fac = nullptr;
    static HdrDisplay r;
    if (!fac || !fac->IsCurrent()) {   // the displays changed. Not enumerated on every call: that wakes a sleeping second graphics card
        if (fac) fac->Release();
        fac = nullptr;
        r = {};
        if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&fac)))) {
            IDXGIAdapter1* ad = nullptr;
            for (UINT a = 0; fac->EnumAdapters1(a, &ad) == S_OK; a++, ad->Release()) {
                IDXGIOutput* out = nullptr;
                for (UINT o = 0; ad->EnumOutputs(o, &out) == S_OK; o++, out->Release()) {
                    IDXGIOutput6* o6 = nullptr;
                    DXGI_OUTPUT_DESC1 d{};
                    if (FAILED(out->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void**>(&o6)))) continue;   // before Windows 10 1803
                    if (SUCCEEDED(o6->GetDesc1(&d)) && d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) r.add(static_cast<int>(d.MaxLuminance + 0.5f));
                    o6->Release();
                }
            }
        }
    }
    r.white = r.on ? windows_sdr_white() : 0;
    return r;
}
#elif defined(__linux__) && !defined(__ANDROID__)
// Wayland: wp_color_management_v1 describes each output; an HDR one has the PQ or HLG curve, or a range far above its white. libwayland-client is opened at run time
// and the few interfaces are written out here (its ABI is fixed), because release builds have no Wayland headers.
namespace {
struct Iface;
struct Msg { const char* name; const char* sig; const Iface* const* types; };
struct Iface { const char* name; int version; int nreq; const Msg* req; int nev; const Msg* ev; };
extern const Iface k_info, k_desc, k_output;
const Iface* const k_none[8] = {};
const Iface* const k_t_info[] = {&k_info};
const Iface* const k_t_desc[] = {&k_desc};
const Iface* k_t_out[] = {&k_output, nullptr};   // [1] = wl_output, from the library
const Msg k_info_ev[] = {{"done", "", k_none}, {"icc_file", "hu", k_none}, {"primaries", "iiiiiiii", k_none}, {"primaries_named", "u", k_none},
                         {"tf_power", "u", k_none}, {"tf_named", "u", k_none}, {"luminances", "uuu", k_none}, {"target_primaries", "iiiiiiii", k_none},
                         {"target_luminance", "uu", k_none}, {"target_max_cll", "u", k_none}, {"target_max_fall", "u", k_none}};
const Msg k_desc_req[] = {{"destroy", "", k_none}, {"get_information", "n", k_t_info}};
const Msg k_desc_ev[] = {{"failed", "us", k_none}, {"ready", "u", k_none}};
const Msg k_output_req[] = {{"destroy", "", k_none}, {"get_image_description", "n", k_t_desc}};
const Msg k_output_ev[] = {{"image_description_changed", "", k_none}};
const Msg k_mgr_req[] = {{"destroy", "", k_none}, {"get_output", "no", k_t_out}};
const Msg k_mgr_ev[] = {{"supported_intent", "u", k_none}, {"supported_feature", "u", k_none}, {"supported_tf_named", "u", k_none},
                        {"supported_primaries_named", "u", k_none}, {"done", "", k_none}};
const Iface k_info = {"wp_image_description_info_v1", 1, 0, nullptr, 11, k_info_ev};
const Iface k_desc = {"wp_image_description_v1", 1, 2, k_desc_req, 2, k_desc_ev};
const Iface k_output = {"wp_color_management_output_v1", 1, 2, k_output_req, 1, k_output_ev};
const Iface k_mgr = {"wp_color_manager_v1", 1, 2, k_mgr_req, 5, k_mgr_ev};

using Fn = void (*)();
struct Wl {
    void* (*connect)(const char*);
    void (*disconnect)(void*);
    void (*destroy)(void*);
    int (*roundtrip)(void*);
    void* (*ctor)(void*, uint32_t, const Iface*, uint32_t, ...);
    int (*listen)(void*, Fn*, void*);
    uint32_t mgr = 0;
    std::vector<std::pair<uint32_t, uint32_t>> outs;   // wl_output: name, version
    int pending = 0;
    std::vector<void*> made;   // every proxy, freed before the connection closes
    void* keep(void* p) { if (p) made.push_back(p); return p; }
};
struct Out { Wl* w; std::string name; bool hdr = false; int peak = 0, ref = 0; };
void on_global(void* u, void*, uint32_t name, const char* iface, uint32_t ver) {
    Wl& w = *static_cast<Wl*>(u);
    if (!std::strcmp(iface, k_mgr.name)) w.mgr = name;
    if (!std::strcmp(iface, "wl_output")) w.outs.push_back({name, ver});
}
void on_global_remove(void*, void*, uint32_t) {}
void on_icc(void*, void*, int32_t fd, uint32_t) { close(fd); }
void on_done(void* u, void*) { static_cast<Out*>(u)->w->pending--; }
void on_tf(void* u, void*, uint32_t tf) { if (tf == 11 || tf == 13) static_cast<Out*>(u)->hdr = true; }   // st2084_pq, hlg
void on_u1(void*, void*, uint32_t) {}
void on_target(void* u, void*, uint32_t, uint32_t max) { if (max < 10000) static_cast<Out*>(u)->peak = static_cast<int>(max); }   // 10000 = the PQ curve's end: GNOME knows no better
void on_lum(void* u, void*, uint32_t, uint32_t max, uint32_t ref) { static_cast<Out*>(u)->ref = static_cast<int>(ref); if (ref && max >= 4 * ref) static_cast<Out*>(u)->hdr = true; }   // an HDR range on another curve; SDR has max = ref
void on_i8(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}
void on_failed(void* u, void*, uint32_t, const char*) { static_cast<Out*>(u)->w->pending--; }
void on_ready(void* u, void* desc, uint32_t) {
    static Fn ls[] = {(Fn)on_done, (Fn)on_icc, (Fn)on_i8, (Fn)on_u1, (Fn)on_u1, (Fn)on_tf, (Fn)on_lum, (Fn)on_i8, (Fn)on_target, (Fn)on_u1, (Fn)on_u1};
    Wl& w = *static_cast<Out*>(u)->w;
    void* info = w.keep(w.ctor(desc, 1, &k_info, 1, nullptr));
    if (info) w.listen(info, ls, u); else w.pending--;
}
void on_geometry(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, const char*, const char*, int32_t) {}
void on_mode(void*, void*, uint32_t, int32_t, int32_t, int32_t) {}
void on_out_done(void*, void*) {}
void on_scale(void*, void*, int32_t) {}
void on_name(void* u, void*, const char* n) { static_cast<Out*>(u)->name = n; }
void on_description(void*, void*, const char*) {}

int file_peak(const char* path, std::string* id = nullptr) {
    uint8_t b[1024];
    FILE* f = std::fopen(path, "rb");
    const size_t n = f ? std::fread(b, 1, sizeof b, f) : 0;
    if (f) std::fclose(f);
    if (id) *id = edid_id(b, n);
    return edid_hdr_peak(b, n);
}
// The peak in the EDID of the connector (Wayland's "DP-1"; empty = any that is in use) on any graphics card.
int connector_peak(std::string name, std::string* id = nullptr) {
    if (name.compare(0, 5, "HDMI-") == 0 && name.compare(0, 7, "HDMI-A-") != 0) name.insert(5, "A-");   // GNOME drops the kernel's "A"
    glob_t g{};
    int peak = 0;
    if (glob(("/sys/class/drm/card*-" + (name.empty() ? "*" : name)).c_str(), 0, nullptr, &g) == 0)
        for (size_t i = 0; i < g.gl_pathc && !peak; i++) {
            const std::string d = g.gl_pathv[i];
            char en[16] = "enabled";   // a sleeping screen counts as not in use, so ask only when any connector would do
            if (FILE* f = name.empty() ? std::fopen((d + "/enabled").c_str(), "r") : nullptr) { if (!std::fgets(en, sizeof en, f)) en[0] = 0; std::fclose(f); }
            if (!std::strncmp(en, "enabled", 7)) peak = file_peak((d + "/edid").c_str(), id);
        }
    globfree(&g);
    return peak;
}

// gamescope describes its output in properties of the root window of its first X server; -1 = not there.
struct Gamescope { long hdr = -1, white = -1; };
Gamescope gamescope_props() {
    Gamescope g;
    static void* lib = SDL_LoadObject("libX11.so.6");
    if (!lib) return g;
    using Open = void* (*)(const char*);
    using Close = int (*)(void*);
    using Root = unsigned long (*)(void*);
    using Atom = unsigned long (*)(void*, const char*, int);
    using Get = int (*)(void*, unsigned long, unsigned long, long, long, int, unsigned long, unsigned long*, int*, unsigned long*, unsigned long*, unsigned char**);
    static const Open open = reinterpret_cast<Open>(SDL_LoadFunction(lib, "XOpenDisplay"));
    static const Close close = reinterpret_cast<Close>(SDL_LoadFunction(lib, "XCloseDisplay")), xfree = reinterpret_cast<Close>(SDL_LoadFunction(lib, "XFree"));
    static const Root root = reinterpret_cast<Root>(SDL_LoadFunction(lib, "XDefaultRootWindow"));
    static const Atom atom = reinterpret_cast<Atom>(SDL_LoadFunction(lib, "XInternAtom"));
    static const Get get = reinterpret_cast<Get>(SDL_LoadFunction(lib, "XGetWindowProperty"));
    if (!open || !close || !xfree || !root || !atom || !get) return g;
    for (const char* name : {static_cast<const char*>(nullptr), ":0"}) {   // games run on a second X server, which has only some of them
        void* d = open(name);
        if (!d) continue;
        auto read = [&](const char* n, long& v) {
            unsigned long type = 0, cnt = 0, left = 0;
            int fmt = 0;
            unsigned char* p = nullptr;
            const unsigned long a = atom(d, n, 1);
            if (v < 0 && a && get(d, root(d), a, 0, 1, 0, 6 /* CARDINAL */, &type, &fmt, &cnt, &left, &p) == 0 && p) {
                if (fmt == 32 && cnt) v = static_cast<long>(*reinterpret_cast<unsigned long*>(p) & 0xFFFFFFFFul);
                xfree(p);
            }
        };
        read("GAMESCOPE_HDR_OUTPUT_FEEDBACK", g.hdr);
        long bits = -1;
        read("GAMESCOPE_SDR_ON_HDR_CONTENT_BRIGHTNESS", bits);   // a float's bits
        if (bits >= 0 && g.white < 0) { const uint32_t b = static_cast<uint32_t>(bits); float f; std::memcpy(&f, &b, 4); if (f >= 40.f && f <= 2000.f) g.white = std::lround(f); }
        close(d);
    }
    return g;
}
}  // namespace

HdrDisplay hdr_display() {   // one caller at a time (hdr_display_now)
    HdrDisplay r;
    if (std::getenv("GAMESCOPE_WAYLAND_DISPLAY")) {   // gamescope's Vulkan layer offers HDR formats only while its output is in HDR
        const char* e = std::getenv("GAMESCOPE_PATCHED_EDID_FILE");   // its corrected EDID: the Deck OLED's own one says 604 nits, this one 1015
        const int p = e ? file_peak(e, &r.id) : 0;
        const Gamescope g = gamescope_props();
        if (g.hdr == 0) return r;
        r.add(p ? p : connector_peak("", r.id.empty() ? &r.id : nullptr));
        r.white = g.white > 0 ? static_cast<int>(g.white) : 0;
        return r;
    }
    static void* lib = SDL_LoadObject("libwayland-client.so.0");   // kept open
    if (!lib) return r;
    Wl w;
    auto sym = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(SDL_LoadFunction(lib, n)); return f != nullptr; };
    const Iface *reg_i = nullptr, *out_i = nullptr;
    void* dpy = nullptr;
    if (sym(w.connect, "wl_display_connect") && sym(w.disconnect, "wl_display_disconnect") && sym(w.destroy, "wl_proxy_destroy") && sym(w.roundtrip, "wl_display_roundtrip") &&
        sym(w.ctor, "wl_proxy_marshal_constructor_versioned") && sym(w.listen, "wl_proxy_add_listener") && sym(reg_i, "wl_registry_interface") &&
        sym(out_i, "wl_output_interface") && (dpy = w.connect(nullptr))) {
        static Fn reg_ls[] = {(Fn)on_global, (Fn)on_global_remove};
        static Fn desc_ls[] = {(Fn)on_failed, (Fn)on_ready};
        k_t_out[1] = out_i;
        void* reg = w.keep(w.ctor(dpy, 1, reg_i, 1, nullptr));   // wl_display.get_registry
        if (reg) w.listen(reg, reg_ls, &w);
        w.roundtrip(dpy);
        void* mgr = reg && w.mgr ? w.keep(w.ctor(reg, 0, &k_mgr, 1, w.mgr, k_mgr.name, 1u, nullptr)) : nullptr;   // wl_registry.bind
        std::vector<Out> outs(w.outs.size(), Out{&w, {}});
        static Fn out_ls[] = {(Fn)on_geometry, (Fn)on_mode, (Fn)on_out_done, (Fn)on_scale, (Fn)on_name, (Fn)on_description};
        if (mgr) for (size_t i = 0; i < outs.size(); i++) {
            const uint32_t ver = std::min(4u, w.outs[i].second);   // 4 has the name
            void* o = w.keep(w.ctor(reg, 0, out_i, ver, w.outs[i].first, out_i->name, ver, nullptr));
            if (o) w.listen(o, out_ls, &outs[i]);
            void* co = o ? w.keep(w.ctor(mgr, 1, &k_output, 1, nullptr, o)) : nullptr;
            void* d = co ? w.keep(w.ctor(co, 1, &k_desc, 1, nullptr)) : nullptr;
            if (d) { w.pending++; w.listen(d, desc_ls, &outs[i]); }
        }
        for (int i = 0; i < 8 && w.pending > 0 && w.roundtrip(dpy) >= 0; i++) {}
        for (size_t i = w.made.size(); i-- > 0;) w.destroy(w.made[i]);
        w.disconnect(dpy);
        for (const Out& o : outs) if (o.hdr) {
            const int p = o.peak || o.name.empty() ? o.peak : connector_peak(o.name);
            r.add(o.ref >= 40 ? p * 203 / o.ref : p);   // the desktop shows a game's 203 nits at its own white (ref), and the rest scaled with it
        }
        if (r.on) r.white = 203;
    }
    return r;
}
#else
HdrDisplay hdr_display() { HdrDisplay r; r.on = true; return r; }   // Android: create_swapchain asks the display itself
#endif

namespace {
struct Watch {
    std::mutex m;
    std::condition_variable cv;
    std::thread th;
    bool asked = false, stop = false, changed = false;
    HdrDisplay d;
};
Watch& watch() { static Watch* w = new Watch; return *w; }   // never freed: a program that ends without hdr_display_stop must not trip over the thread
}  // namespace

HdrDisplay hdr_display_now() {
    Watch& w = watch();
    std::lock_guard<std::mutex> lk(w.m);
    if (w.asked) return w.d;
    w.asked = true;
    w.d = hdr_display();
#if defined(__ANDROID__)
    return w.d;
#elif defined(__linux__)
    if (!std::getenv("WAYLAND_DISPLAY") && !std::getenv("GAMESCOPE_WAYLAND_DISPLAY")) return w.d;   // plain X11: no HDR, ever
#endif
    w.stop = false;
    w.th = std::thread([&w] {
        std::unique_lock<std::mutex> l(w.m);
        bool again = false;
        while (!w.cv.wait_for(l, std::chrono::seconds(2), [&] { return w.stop; })) {
            l.unlock();
            const HdrDisplay n = hdr_display();
            l.lock();
            const bool sw = n.on != w.d.on;
            if (sw) std::fprintf(stderr, "[VK] display: HDR mode went %s\n", n.on ? "on" : "off");
            if (sw || again) w.changed = true;   // and once more: the driver's format list may follow a moment later
            again = sw;
            w.d = n;
        }
    });
    return w.d;
}
bool hdr_display_changed() {
    Watch& w = watch();
    std::lock_guard<std::mutex> lk(w.m);
    return std::exchange(w.changed, false);
}
void hdr_display_stop() {
    Watch& w = watch();
    { std::lock_guard<std::mutex> lk(w.m); w.stop = true; }
    w.cv.notify_all();
    if (w.th.joinable()) w.th.join();
    w.asked = false;
}

}  // namespace pspvk
