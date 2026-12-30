"""Stand in for the SSH channel. No network or device access."""
import sys
from pathlib import Path

_, name, size, block, scenario = sys.argv
script = sys.stdin.buffer.read()
assert script.startswith(b"cd /mnt/extsd/") and b"\r" not in script and script.endswith(b"exit 0\n")
assert b"fr0g_copy.state" in script and b"now_recording" in script
s = Path(__file__).with_name('fixture.bin').read_bytes()[int(block)*65536:]
assert int(size) > 0
if scenario == 'pause':
    sys.stdout.buffer.write(s[:524288])
    sys.exit(41)
if scenario == 'fail':
    sys.stdout.buffer.write(s[:398143])
    sys.exit(42)
if scenario == 'fullfail':
    sys.stdout.buffer.write(s)
    sys.exit(42)
if scenario == 'disconnected':
    sys.stdout.buffer.write(s[:316777])
    sys.exit(255)
if scenario == 'bad_prefix':
    s = bytes([s[0] ^ 255]) + s[1:]
if scenario == 'short':
    s = s[:-2]
if scenario == 'large':
    s = s + b'X'
sys.stdout.buffer.write(s)
