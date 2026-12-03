// psp_qr.h - QR codes for the in-game screens (Google sign-in when the code cannot be copied). The encoder is Nayuki's QR Code
// generator (third_party/qrcodegen, MIT).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace psp_qr {
// Encodes `text` (byte mode, error correction Medium, automatic version / mask). On success n = the side in modules and
// modules = n * n bytes, row by row, 1 = dark. False if the text is empty or too long for any QR code.
bool encode(const std::string& text, int* n, std::vector<uint8_t>* modules);
}
