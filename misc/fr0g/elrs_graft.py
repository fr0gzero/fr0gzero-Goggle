#!/usr/bin/env python3
"""fr0gOS: put a radio module's own settings onto the fr0g ELRS TX build, so flashing it changes nothing but the
firmware. The module's web page serves its running firmware at http://10.0.0.1/firmware.bin: the app image followed
by its trailer (product name, device name, options incl. the binding UID, hardware layout). This copies that trailer
onto the new build. usage: elrs_graft.py <downloaded firmware.bin> <fr0g raw build.bin> <out.bin>"""
import struct, sys

def firmware_end(b):   # same as ExpressLRS python/UnifiedConfiguration.py findFirmwareEnd (ESP32)
    magic, segments = b[0], b[1]
    if magic != 0xE9:
        sys.exit("not an ESP firmware image")
    pos = 24
    for _ in range(segments):
        _, size = struct.unpack_from("<II", b, pos)
        pos += 8 + size
    pos = (pos + 16) & ~15
    return pos + 32

TRAILER = 128 + 16 + 512 + 2048   # product name, device name, options json, hardware layout json
cur, new, out = sys.argv[1:4]
c = open(cur, "rb").read()
n = open(new, "rb").read()
ce, ne = firmware_end(c), firmware_end(n)
trailer = c[ce:ce + TRAILER]
product = trailer[:128].split(b"\0")[0].decode(errors="replace")
device = trailer[128:144].split(b"\0")[0].decode(errors="replace")
options = trailer[144:656].split(b"\0")[0].decode(errors="replace")
hw = trailer[656:2704].split(b"\0")[0]
print("module:", product, "/", device)
print("options:", options[:200])
print("hardware layout:", len(hw), "bytes")
if not product or not hw:
    sys.exit("the downloaded file has no settings trailer: not grafting")
open(out, "wb").write(n[:ne] + trailer)
print("wrote", out, ne + len(trailer), "bytes")
