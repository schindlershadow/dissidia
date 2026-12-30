"""the mouth moves only while a line is heard (ntmod.mouth.spoken). python3 test_nt_lips.py"""
import struct

import numpy as np

from ntmod import mouth

step, line = np.full(44100, 9000, '<i2'), np.zeros(88200, '<i2')
line[22050:66150] = 8000                                    # half a second of silence, a second of speech, silence
cues = [(1200, 0, 0, 0, 0.0, 1.0), (1200, 1, 1, 1, 60.0, 1.0)]                 # a sound effect at once, the English line after a second
table = (b'NTSN' + struct.pack('<4I', 1, 2, 2, 0) + struct.pack('<2I', len(step), len(line))
         + b''.join(struct.pack('<4I2f', *c) for c in cues) + step.tobytes() + line.tobytes())
out = mouth.spoken({(1200, 1): np.full(120, 3, np.uint8), (1200, 2): np.full(120, 3, np.uint8)}, table)
assert set(np.flatnonzero(out[1200, 1])) == set(range(44, 76)), np.flatnonzero(out[1200, 1])
assert not out[1200, 2].any()                              # no Japanese line in this file
print('ok: lips')
