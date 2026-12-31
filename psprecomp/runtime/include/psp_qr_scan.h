// psp_qr_scan.h - reading a QR code with the device's camera (Android: org.psprecomp.game.QrScan). The decoder is quirc
// (third_party/quirc, ISC).
#pragma once
#include <cstdint>
#include <string>

namespace psp_qr_scan {
enum class State { Open, Done, Cancelled, Failed };
bool available();                // this device has a camera the game can read codes with
std::string start();             // opens the camera view; "" or why not
State poll(std::string* text);   // Done: what the code says; Failed: why
/// The text of a QR code in an 8-bit grey picture, "" without one. `stride`: bytes per row.
std::string decode(const uint8_t* grey, int w, int h, int stride);
}
