#!/usr/bin/env python3
"""check_qr_screen.py FRAME.ppm EXPECTED_TEXT: decodes the QR code drawn on a screenshot of the settings screen (needs opencv:
pip install opencv-python-headless) and checks it holds EXPECTED_TEXT. Used with DUMP_SETTINGS (run_settings_ui.sh) and with in-game screenshots."""
import sys
import cv2
import numpy as np

def load(path):
    if path.endswith(".ppm"):
        with open(path, "rb") as f:
            assert f.readline().strip() == b"P6"
            w, h = map(int, f.readline().split()); f.readline()
            return np.frombuffer(f.read(), np.uint8).reshape(h, w, 3)[:, :, ::-1].copy()
    return cv2.imread(path)

img = load(sys.argv[1])
scale = 4
big = cv2.resize(img, None, fx=scale if img.shape[1] < 1000 else 1, fy=scale if img.shape[1] < 1000 else 1, interpolation=cv2.INTER_NEAREST)
got, pts, _ = cv2.QRCodeDetector().detectAndDecode(big)
print("decoded: %r" % got)
sys.exit(0 if got == sys.argv[2] else 1)
