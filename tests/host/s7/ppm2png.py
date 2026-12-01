# ppm (P6) -> png with the standard library only: python ppm2png.py in.ppm out.png [scale]
import sys, zlib, struct
def conv(src, dst, k=2):
    d = open(src, 'rb').read()
    parts = d.split(None, 4)
    assert parts[0] == b'P6'
    w, h, mx = int(parts[1]), int(parts[2]), int(parts[3])
    px = d[len(d) - w * h * 3:]
    rows = []
    for y in range(h):
        r = px[y * w * 3:(y + 1) * w * 3]
        r = b''.join(r[x * 3:x * 3 + 3] * k for x in range(w))
        rows.extend([b'\x00' + r] * k)
    raw = b''.join(rows)
    def ch(t, b):
        c = struct.pack('>I', len(b)) + t + b
        return c + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w * k, h * k, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))
if __name__ == '__main__':
    conv(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 2)
