#!/usr/bin/env python3
"""pad_enum.py - list the controllers SDL sees (name, GUID, VID:PID, type, mapping), read-only; no build needed.

  python3 pad_enum.py [libSDL2-2.0.so.0]      # on a Steam Deck: system python3 + the system SDL2 (run it where the game runs: Game Mode via Steam, Desktop Mode, the container)

Loads SDL2 through ctypes (SteamOS has python3 and libSDL2), initialises only the joystick / game controller subsystems (no window) and prints one line per
joystick like the game's `[PAD] connected` line. Honours the same SDL environment (SDL_GAMECONTROLLER_IGNORE_DEVICES, SteamVirtualGamepadInfo ...);
set SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD=1 to see Steam's virtual pads like a game started by Steam does.
"""
import ctypes
import ctypes.util
import os
import sys

name = sys.argv[1] if len(sys.argv) > 1 else (ctypes.util.find_library('SDL2') or 'libSDL2-2.0.so.0')
sdl = ctypes.CDLL(name)
sdl.SDL_GetError.restype = ctypes.c_char_p
sdl.SDL_JoystickNameForIndex.restype = ctypes.c_char_p
sdl.SDL_GameControllerMappingForDeviceIndex.restype = ctypes.c_void_p
sdl.SDL_GameControllerTypeForIndex.restype = ctypes.c_int
sdl.SDL_JoystickGetDeviceVendor.restype = ctypes.c_uint16
sdl.SDL_JoystickGetDeviceProduct.restype = ctypes.c_uint16
sdl.SDL_free.argtypes = [ctypes.c_void_p]
os.environ.setdefault('SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS', '1')
if sdl.SDL_Init(0x200 | 0x2000) != 0:   # JOYSTICK | GAMECONTROLLER
    sys.exit('SDL_Init: %s' % sdl.SDL_GetError().decode())
TYPES = ['UNKNOWN', 'XBOX360', 'XBOXONE', 'PS3', 'PS4', 'SWITCH_PRO', 'VIRTUAL', 'PS5', 'LUNA', 'STADIA', 'SHIELD', 'JOYCON_L', 'JOYCON_R', 'JOYCON_PAIR']
n = sdl.SDL_NumJoysticks()
print('SDL joysticks: %d (SteamDeck=%s SteamGameId=%s SteamVirtualGamepadInfo=%s IGNORE_DEVICES=%s)' % (
    n, os.environ.get('SteamDeck'), os.environ.get('SteamGameId'), os.environ.get('SteamVirtualGamepadInfo'), os.environ.get('SDL_GAMECONTROLLER_IGNORE_DEVICES')))
for i in range(n):
    guid = (ctypes.c_uint8 * 16)()
    sdl.SDL_JoystickGetDeviceGUID.restype = None
    buf = ctypes.create_string_buffer(40)
    # SDL_JoystickGUID is a 16 byte struct returned by value: use the string form through the index instead
    sdl.SDL_JoystickGetDeviceGUID.restype = type('G', (ctypes.Structure,), {'_fields_': [('data', ctypes.c_uint8 * 16)]})
    g = sdl.SDL_JoystickGetDeviceGUID(i)
    sdl.SDL_JoystickGetGUIDString(g, buf, 40)
    t = sdl.SDL_GameControllerTypeForIndex(i)
    mp = sdl.SDL_GameControllerMappingForDeviceIndex(i)
    mapping = ctypes.string_at(mp).decode(errors='replace') if mp else 'no mapping'
    if mp:
        sdl.SDL_free(mp)
    print('[%d] "%s" guid=%s vid:pid=%04x:%04x is_controller=%d type=%s mapping=%s' % (
        i, sdl.SDL_JoystickNameForIndex(i).decode(errors='replace'), buf.value.decode(), sdl.SDL_JoystickGetDeviceVendor(i), sdl.SDL_JoystickGetDeviceProduct(i),
        sdl.SDL_IsGameController(i), TYPES[t] if 0 <= t < len(TYPES) else t, mapping))
sdl.SDL_Quit()
