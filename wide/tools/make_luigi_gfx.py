#!/usr/bin/env python3
"""Builds the optional Luigi graphics (luigi/GFX32.bin and luigi/GFX26.bin) from YOUR OWN rom and two
third-party BPS patches. Nothing in this repository contains game graphics, so run this once if you want Luigi
to have his own sprites (otherwise the game still works, Luigi just uses Mario's graphics with a palette swap).

  python tools/make_luigi_gfx.py smw.sfc "Super Mario World Separated Player Sprites.bps" \
         "Super Mario World Separated Player Sprites + Fixed Yoshi arms.bps"

  GFX32.bin  Luigi's player sheet (0x5D00 bytes) taken from the "Separated Player Sprites" patch
  GFX26.bin  the Yoshi sprite graphics with the rider's arms fixed for that sheet (3bpp, 3072 bytes): vanilla
             graphics file 0x26 plus the pixel edits of the "+ Fixed Yoshi arms" patch
"""
import hashlib, os, sys

SMW_SHA1 = '6b47bb75d16514b6a476aa0c73a683a2a4c18765'


def bps_apply(src, patch):
    p = 4
    def num():
        nonlocal p
        v, s = 0, 1
        while True:
            x = patch[p]; p += 1
            v += (x & 0x7f) * s
            if x & 0x80:
                break
            s <<= 7; v += s
        return v
    assert patch[:4] == b'BPS1', 'not a BPS patch'
    num(); target_size = num(); meta = num(); p += meta
    out = bytearray(target_size); o = sr = tr = 0
    end = len(patch) - 12
    while p < end:
        d = num(); action = d & 3; l = (d >> 2) + 1
        if action == 0:
            out[o:o + l] = src[o:o + l]; o += l
        elif action == 1:
            out[o:o + l] = patch[p:p + l]; p += l; o += l
        else:
            v = num(); off = -(v >> 1) if v & 1 else v >> 1
            if action == 2:
                sr += off; out[o:o + l] = src[sr:sr + l]; sr += l; o += l
            else:
                tr += off
                for _ in range(l):
                    out[o] = out[tr]; o += 1; tr += 1
    return bytes(out)


def rom_off(a):  # LoROM
    return ((a >> 16) & 0x7f) * 0x8000 + (a & 0x7fff)


def lz2(d, o):  # the game's graphics compression
    out = bytearray(); i = o
    while True:
        tag = d[i]; i += 1
        if tag == 0xFF:
            break
        if tag & 0xE0 == 0xE0:
            cmd = (8 * tag) & 0xE0; n = (((tag & 3) << 8) | d[i]) + 1; i += 1
        else:
            cmd = tag & 0xE0; n = (tag & 0x1F) + 1
        if cmd == 0:
            out += d[i:i + n]; i += n
        elif cmd & 0x80:
            a = d[i] << 8 | d[i + 1]; i += 2
            for k in range(n):
                out.append(out[a + k])
        elif cmd & 0x40:
            if cmd & 0x20:
                b = d[i]; i += 1
                for k in range(n):
                    out.append((b + k) & 0xff)
            else:
                b0, b1 = d[i], d[i + 1]; i += 2
                k = n
                while k > 0:
                    out.append(b0)
                    if k <= 1:
                        break
                    out.append(b1); k -= 2
        else:
            b = d[i]; i += 1; out += bytes([b]) * n
    return bytes(out)


def gfx_file(rom, n):  # graphics file n through the rom's pointer tables
    lo, hi, bk = rom[rom_off(0x00B992) + n], rom[rom_off(0x00B9C4) + n], rom[rom_off(0x00B9F6) + n]
    return lz2(rom, rom_off(bk << 16 | hi << 8 | lo))


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    rom = open(sys.argv[1], 'rb').read()
    if hashlib.sha1(rom).hexdigest() != SMW_SHA1:
        sys.exit('smw.sfc must be the original Super Mario World (USA) rom, SHA-1 ' + SMW_SHA1)
    sep = bps_apply(rom, open(sys.argv[2], 'rb').read())
    arms = bps_apply(rom, open(sys.argv[3], 'rb').read())
    out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'luigi')
    os.makedirs(out_dir, exist_ok=True)

    gfx32 = sep[0x90000:0x90000 + 0x5D00]
    open(os.path.join(out_dir, 'GFX32.bin'), 'wb').write(gfx32)

    van, a4, b4 = bytearray(gfx_file(rom, 0x26)), gfx_file(sep, 0x26), gfx_file(arms, 0x26)
    assert len(van) == 3072 and len(a4) == len(b4) == 4096
    for i in range(len(a4)):
        if a4[i] != b4[i]:
            t, o = divmod(i, 32)
            assert not (o >= 16 and o % 2), 'the patch edits a plane the game does not use'
            van[t * 24 + (o if o < 16 else 16 + (o - 16) // 2)] = b4[i]
    open(os.path.join(out_dir, 'GFX26.bin'), 'wb').write(bytes(van))
    print('wrote luigi/GFX32.bin (%d bytes) and luigi/GFX26.bin (%d bytes)' % (len(gfx32), len(van)))


if __name__ == '__main__':
    main()
