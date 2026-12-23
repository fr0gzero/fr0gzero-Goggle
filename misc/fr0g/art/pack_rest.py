"""The app image has an 8 MB ceiling. Takes the pictures that art3.py and art5.py wrote into the program (guns, the centipede) out of it and puts them at
the end of art.bin on the card, in the order of the table AR_REST in art_rest.inc. Run after art5.py, once.
usage: pack_rest.py <art3.inc> <art5.inc> <art_rest.inc> <art.bin>"""
import re, struct, sys
import numpy as np
a3, a5, rest, blob = sys.argv[1:]
table, data = [], b''
def take(path, what):
    global data
    s = open(path).read()
    def one(m):
        global data
        ty, name, n, v = m[1], m[2], int(m[3]), [int(x, 0) for x in m[4].split(',') if x.strip()]
        assert len(v) == n, name
        data += np.array(v, np.uint8 if ty == 'uint8_t' else '<u4').tobytes()
        table.append(name)
        return 'static %s %s[%d];   /* from art.bin */' % (ty, name, n)
    s, k = re.subn(what, one, s)
    assert k, path
    open(path, 'w').write(s)
take(a3, r'static const (uint8_t) (AR_[CS]\d*_?\w*)\[(\d+)\] = \{([^}]*)\};')
take(a5, r'static const (uint32_t) (AR_(?:GAT_A|GAT_B|GATF_A|GATF_B|MGUN)_PX)\[(\d+)\] = \{([^}]*)\};')
open(rest, 'w').write('/* made by pack_rest.py: pictures that are read from the end of art.bin, in this order */\nstatic const struct { void *to; uint32_t n; } AR_REST[] = {\n' + ',\n'.join('    {%s, sizeof %s}' % (t, t) for t in table) + '};\n#define AR_REST_BYTES %d\n' % len(data))
b = open(blob, 'rb').read()
n = struct.unpack('<I', b[4:8])[0]
b = b[:12 + n]
open(blob, 'wb').write(b + struct.pack('<II', len(data), sum(data) & 0xffffffff) + data)
print(len(table), 'pictures,', len(data), 'bytes')
