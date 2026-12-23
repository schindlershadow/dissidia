// Is a display in HDR mode now? The surface's HDR formats do not say so: Mesa and some Windows drivers list them on an SDR
// display too, and the system then tone maps the game back to SDR. HDR Output is on by default only when this says yes.
// Also the display's peak brightness, for the highlights (HDR Peak Brightness = Auto).
#include "psp_vk_context.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#include <dxgi1_6.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <SDL.h>
#include <glob.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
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

#if defined(_WIN32)
HdrDisplay hdr_display() {
    HMODULE lib = LoadLibraryA("dxgi.dll");
    using Create = HRESULT(WINAPI*)(REFIID, void**);
    Create create = lib ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(lib, "CreateDXGIFactory1"))) : nullptr;
    IDXGIFactory1* fac = nullptr;
    HdrDisplay r;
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
        fac->Release();
    }
    if (lib) FreeLibrary(lib);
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
    int (*roundtrip)(void*);
    void* (*ctor)(void*, uint32_t, const Iface*, uint32_t, ...);
    int (*listen)(void*, Fn*, void*);
    uint32_t mgr = 0;
    std::vector<std::pair<uint32_t, uint32_t>> outs;   // wl_output: name, version
    int pending = 0;
};
struct Out { Wl* w; std::string name; bool hdr = false; int peak = 0; };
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
void on_lum(void* u, void*, uint32_t, uint32_t max, uint32_t ref) { if (ref && max >= 4 * ref) static_cast<Out*>(u)->hdr = true; }   // an HDR range on another curve; SDR has max = ref
void on_i8(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}
void on_failed(void* u, void*, uint32_t, const char*) { static_cast<Out*>(u)->w->pending--; }
void on_ready(void* u, void* desc, uint32_t) {
    static Fn ls[] = {(Fn)on_done, (Fn)on_icc, (Fn)on_i8, (Fn)on_u1, (Fn)on_u1, (Fn)on_tf, (Fn)on_lum, (Fn)on_i8, (Fn)on_target, (Fn)on_u1, (Fn)on_u1};
    Wl& w = *static_cast<Out*>(u)->w;
    void* info = w.ctor(desc, 1, &k_info, 1, nullptr);
    if (info) w.listen(info, ls, u); else w.pending--;
}
void on_geometry(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, const char*, const char*, int32_t) {}
void on_mode(void*, void*, uint32_t, int32_t, int32_t, int32_t) {}
void on_out_done(void*, void*) {}
void on_scale(void*, void*, int32_t) {}
void on_name(void* u, void*, const char* n) { static_cast<Out*>(u)->name = n; }
void on_description(void*, void*, const char*) {}

int file_peak(const char* path) {
    uint8_t b[1024];
    FILE* f = std::fopen(path, "rb");
    const size_t n = f ? std::fread(b, 1, sizeof b, f) : 0;
    if (f) std::fclose(f);
    return edid_hdr_peak(b, n);
}
// The peak in the EDID of the connector (Wayland's "DP-1"; empty = any that is in use) on any graphics card.
int connector_peak(std::string name) {
    if (name.compare(0, 5, "HDMI-") == 0 && name.compare(0, 7, "HDMI-A-") != 0) name.insert(5, "A-");   // GNOME drops the kernel's "A"
    glob_t g{};
    int peak = 0;
    if (glob(("/sys/class/drm/card*-" + (name.empty() ? "*" : name)).c_str(), 0, nullptr, &g) == 0)
        for (size_t i = 0; i < g.gl_pathc && !peak; i++) {
            const std::string d = g.gl_pathv[i];
            char en[16] = "";
            if (FILE* f = std::fopen((d + "/enabled").c_str(), "r")) { if (!std::fgets(en, sizeof en, f)) en[0] = 0; std::fclose(f); }
            if (!std::strncmp(en, "enabled", 7)) peak = file_peak((d + "/edid").c_str());
        }
    globfree(&g);
    return peak;
}
}  // namespace

HdrDisplay hdr_display() {
    HdrDisplay r;
    if (std::getenv("GAMESCOPE_WAYLAND_DISPLAY")) {   // gamescope's Vulkan layer offers HDR formats only while its output is in HDR
        const char* e = std::getenv("GAMESCOPE_PATCHED_EDID_FILE");   // its corrected EDID: the Deck OLED's own one says 604 nits, this one 1015
        const int p = e ? file_peak(e) : 0;
        r.add(p ? p : connector_peak(""));
        return r;
    }
    void* lib = SDL_LoadObject("libwayland-client.so.0");
    if (!lib) return r;
    Wl w;
    auto sym = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(SDL_LoadFunction(lib, n)); return f != nullptr; };
    const Iface *reg_i = nullptr, *out_i = nullptr;
    void* dpy = nullptr;
    if (sym(w.connect, "wl_display_connect") && sym(w.disconnect, "wl_display_disconnect") && sym(w.roundtrip, "wl_display_roundtrip") &&
        sym(w.ctor, "wl_proxy_marshal_constructor_versioned") && sym(w.listen, "wl_proxy_add_listener") && sym(reg_i, "wl_registry_interface") &&
        sym(out_i, "wl_output_interface") && (dpy = w.connect(nullptr))) {
        static Fn reg_ls[] = {(Fn)on_global, (Fn)on_global_remove};
        static Fn desc_ls[] = {(Fn)on_failed, (Fn)on_ready};
        k_t_out[1] = out_i;
        void* reg = w.ctor(dpy, 1, reg_i, 1, nullptr);   // wl_display.get_registry
        if (reg) w.listen(reg, reg_ls, &w);
        w.roundtrip(dpy);
        void* mgr = reg && w.mgr ? w.ctor(reg, 0, &k_mgr, 1, w.mgr, k_mgr.name, 1u, nullptr) : nullptr;   // wl_registry.bind
        std::vector<Out> outs(w.outs.size(), Out{&w, {}});
        static Fn out_ls[] = {(Fn)on_geometry, (Fn)on_mode, (Fn)on_out_done, (Fn)on_scale, (Fn)on_name, (Fn)on_description};
        if (mgr) for (size_t i = 0; i < outs.size(); i++) {
            const uint32_t ver = std::min(4u, w.outs[i].second);   // 4 has the name
            void* o = w.ctor(reg, 0, out_i, ver, w.outs[i].first, out_i->name, ver, nullptr);
            if (o) w.listen(o, out_ls, &outs[i]);
            void* co = o ? w.ctor(mgr, 1, &k_output, 1, nullptr, o) : nullptr;
            void* d = co ? w.ctor(co, 1, &k_desc, 1, nullptr) : nullptr;
            if (d) { w.pending++; w.listen(d, desc_ls, &outs[i]); }
        }
        for (int i = 0; i < 8 && w.pending > 0 && w.roundtrip(dpy) >= 0; i++) {}
        w.disconnect(dpy);
        for (const Out& o : outs) if (o.hdr) r.add(o.peak || o.name.empty() ? o.peak : connector_peak(o.name));
    }
    SDL_UnloadObject(lib);
    return r;
}
#else
HdrDisplay hdr_display() { HdrDisplay r; r.on = true; return r; }   // Android: create_swapchain asks the display itself
#endif

}  // namespace pspvk
