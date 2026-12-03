#include "psp_qr.h"
#include "../../third_party/qrcodegen/qrcodegen.hpp"

namespace psp_qr {
bool encode(const std::string& text, int* n, std::vector<uint8_t>* modules) {
    if (text.empty()) return false;
    try {
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        const int s = qr.getSize();
        modules->assign(size_t(s) * size_t(s), 0);
        for (int y = 0; y < s; ++y)
            for (int x = 0; x < s; ++x) (*modules)[size_t(y) * size_t(s) + size_t(x)] = qr.getModule(x, y) ? 1 : 0;
        *n = s;
        return true;
    } catch (...) {   // data too long
        return false;
    }
}
}
