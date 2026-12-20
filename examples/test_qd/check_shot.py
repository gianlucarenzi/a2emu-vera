#!/usr/bin/env python3
"""check_shot.py PNG - the picture of the VERAQD window that test_qd.c leaves (colours col0 blue, col1 yellow; rectangles, a picture run again,
the cursor with its opaque, inverting and transparent parts) is what mono_video.v must show.  Exit 1 if not."""
import sys

from PIL import Image

BLUE, YELLOW = (0, 0, 255), (255, 255, 0)
img = Image.open(sys.argv[1]).convert("RGB")
bad = 0
if img.size != (640, 480):
    print("FAIL: the picture is %d x %d, not 640 x 480 (make test uses --shot-full)" % img.size)
    sys.exit(1)


def region(x0, y0, x1, y1):
    return {img.getpixel((x, y)) for y in range(y0, y1) for x in range(x0, x1)}


wants = [
    ("a black rectangle is col1 (yellow)", (8, 8, 72, 10), {YELLOW}),
    ("an erased band is col0 (blue)", (8, 20, 72, 24), {BLUE}),
    ("the picture run again is col1", (8, 40, 72, 44), {YELLOW}),
    ("the white square is col0", (192, 192, 200, 208), {BLUE}),
    ("the black square is col1", (192, 216, 224, 224), {YELLOW}),
    ("cursor, upper left: opaque col1", (200, 200, 208, 208), {YELLOW}),
    ("cursor, upper right: transparent, over col0", (208, 200, 216, 208), {BLUE}),
    ("cursor, lower left: inverts col1 to col0", (200, 208, 208, 216), {BLUE}),
    ("cursor, lower right: transparent, over col1", (208, 208, 216, 216), {YELLOW}),
    ("the desktop is a pattern of col0 and col1", (300, 300, 340, 340), {BLUE, YELLOW}),
]
for name, box, want in wants:
    got = region(*box)
    ok = got == want
    print("%s: picture: %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "   got %s" % sorted(got)[:4]))
    bad += 0 if ok else 1
sys.exit(1 if bad else 0)
