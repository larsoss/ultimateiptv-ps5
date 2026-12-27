#!/usr/bin/env python3
# The picture behind the app on the home screen of the console: make-dds.py <3840x2160 picture> <pic0.dds>   (needs numpy, Pillow, etcpak)
import struct, sys
import etcpak, numpy as np
from PIL import Image
im = np.asarray(Image.open(sys.argv[1]).convert("RGB"), dtype=np.float32); h, w = im.shape[:2]; assert (w, h) == (3840, 2160), "needs 3840 x 2160"
r = np.random.default_rng(1); im = np.clip(im + r.random((h, w, 1), np.float32) - r.random((h, w, 1), np.float32) + .5, 0, 255).astype(np.uint8)      # a little noise: no bands in the dark
data = etcpak.compress_bc7(np.dstack([im, np.full((h, w), 255, np.uint8)]).tobytes(), w, h); assert len(data) == w * h
head = b"DDS " + struct.pack("<7I44x", 124, 0x81007, h, w, w * h, 0, 1) + struct.pack("<2I4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0) + struct.pack("<5I", 98, 3, 0, 1, 3)
assert len(head) == 148; open(sys.argv[2], "wb").write(head + data)
