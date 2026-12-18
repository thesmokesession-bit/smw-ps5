#!/usr/bin/env python3
"""Generate the PS5 title's compact ROM -> assets recipe.

The PS5 title cannot run the Python asset extractor.  This tool runs the
normal snesrev extractor once on a developer machine, then records a recipe:
ROM byte ranges to copy, plus the two compressed graphics streams that need
LZ decompression.  The generated tables contain no game data: only offsets,
sizes, asset metadata and the decompressor source addresses.  At runtime the
title verifies the user's US ROM hash and rebuilds smw_assets.dat from that ROM.

Run from anywhere:
    python3 ps5/tools/gen_rom_asset_recipe.py
       [--rom wide/smw.sfc] [--assets wide/smw_assets.dat]
"""
import argparse
import os
import struct
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", ".."))
DEFAULT_ROM = os.path.join(ROOT, "wide", "smw.sfc")
DEFAULT_ASSETS = os.path.join(ROOT, "wide", "smw_assets.dat")
OUT_H = os.path.join(ROOT, "ps5", "rom_asset_recipe.h")
OUT_C = os.path.join(ROOT, "ps5", "rom_asset_recipe.c")


def read_asset_file(data):
    if len(data) < 88:
        raise SystemExit("assets file too short")
    n, klen = struct.unpack("<II", data[80:88])
    if n != 178:
        raise SystemExit(f"expected 178 assets, got {n}")
    sizes = struct.unpack("<%dI" % n, data[88:88 + 4 * n])
    key_start = 88 + 4 * n
    key_sig = data[key_start:key_start + klen]
    names = [x.decode() for x in key_sig.split(b"\0") if x]
    if len(names) != n:
        raise SystemExit("asset key names do not match count")
    data_start = key_start + klen
    while data_start % 4:
        data_start += 1
    assets = []
    pos = data_start
    for name, size in zip(names, sizes):
        assets.append((name, size, data[pos:pos + size]))
        pos += size
        while pos % 4:
            pos += 1
    if pos != len(data):
        raise SystemExit("assets file length does not match its header")
    return names, sizes, assets, data[:data_start]


def build_recipe(rom, assets):
    """Turn the Python extractor's output into (kind, a, b) operations."""
    # The two assets the Python extractor actually decompresses. Everything
    # else is a byte-slice of the ROM plus the packed-array metadata.
    sys.path.insert(0, os.path.join(ROOT, "wide", "assets"))
    import util
    util.load_rom(os.path.abspath(rom))
    decomp_src = {
        "kGfx32": 0x80000 | util.get_word(0xB8D8),
        "kGfx33": 0x80000 | util.get_word(0xB88B),
    }
    for name, src in decomp_src.items():
        i = [a[0] for a in assets].index(name)
        dec, _ = util.decomp(src, util.get_byte, return_length=True)
        if dec != assets[i][2]:
            raise SystemExit(f"{name}: decompressed data does not match assets file")

    rom_bytes = open(rom, "rb").read()
    long_idx = {}
    for i in range(0, len(rom_bytes) - 8):
        long_idx.setdefault(rom_bytes[i:i + 8], []).append(i)

    def longest8(buf, p):
        if p + 8 > len(buf):
            return 0, -1
        cand = long_idx.get(buf[p:p + 8])
        if not cand:
            return 0, -1
        best, best_off = 0, -1
        for off in cand:
            l = 8
            while p + l < len(buf) and off + l < len(rom_bytes) and buf[p + l] == rom_bytes[off + l]:
                l += 1
            if l > best:
                best, best_off = l, off
        return best, best_off

    ops = []
    literal_blob = bytearray()
    for name, size, buf in assets:
        if name in decomp_src:
            ops.append([("D", decomp_src[name], len(buf))])
            continue
        if not buf:
            ops.append([])
            continue
        found = rom_bytes.find(buf)
        if found >= 0:
            ops.append([("R", found, len(buf))])
            continue
        aops = []
        p = 0
        while p < len(buf):
            l, off = longest8(buf, p)
            if l >= 8:
                aops.append(("R", off, l))
                p += l
                continue
            # A short or generated run. Prefer any ROM slice, down to one
            # byte, so game bytes are never embedded in the table.
            st = p
            while p < len(buf):
                l2, _ = longest8(buf, p)
                if l2 >= 8:
                    break
                p += 1
            run = buf[st:p]
            q = 0
            while q < len(run):
                mx = min(7, len(run) - q)
                best_k, best_off = 0, -1
                for k in range(mx, 0, -1):
                    off = rom_bytes.find(run[q:q + k])
                    if off >= 0:
                        best_k, best_off = k, off
                        break
                if best_k:
                    aops.append(("R", best_off, best_k))
                    q += best_k
                else:
                    lit_off = len(literal_blob)
                    literal_blob.append(run[q])
                    aops.append(("L", lit_off, 1))
                    q += 1
        ops.append(aops)

    # Verify the recipe reproduces the exact asset file.
    out = bytearray()
    for (name, size, buf), aops in zip(assets, ops):
        start = len(out)
        for kind, a, b in aops:
            if kind == "R":
                out.extend(rom_bytes[a:a + b])
            elif kind == "L":
                out.extend(literal_blob[a:a + b])
            elif kind == "D":
                dec, _ = util.decomp(a, util.get_byte, return_length=True)
                out.extend(dec)
            else:
                raise AssertionError(kind)
        if bytes(out[start:]) != buf:
            raise SystemExit(f"recipe verification failed for {name}")
        while len(out) % 4:
            out.append(0)
    return ops, bytes(literal_blob)


def emit_array(f, ctype, name, values, per_line=12, fmt="%d"):
    f.write(f"const {ctype} {name}[{len(values)}] = {{\n")
    for i in range(0, len(values), per_line):
        f.write("  " + ", ".join(fmt % v for v in values[i:i + per_line]) + ",\n")
    f.write("};\n\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--rom", default=DEFAULT_ROM)
    ap.add_argument("--assets", default=DEFAULT_ASSETS)
    args = ap.parse_args()
    if not os.path.exists(args.rom) or not os.path.exists(args.assets):
        raise SystemExit("ROM or wide/smw_assets.dat is missing; extract the assets first")
    rom = open(args.rom, "rb").read()
    data = open(args.assets, "rb").read()
    names, sizes, assets, header = read_asset_file(data)
    ops, literals = build_recipe(args.rom, assets)
    total_ops = sum(len(a) for a in ops)
    op_start = []
    n = 0
    for aops in ops:
        op_start.append(n)
        n += len(aops)
    op_start.append(n)

    with open(OUT_H, "w") as f:
        f.write("/* Generated by ps5/tools/gen_rom_asset_recipe.py. Do not edit. */\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write("#define PS5_ASSET_COUNT %d\n" % len(assets))
        f.write("#define PS5_ASSET_HEADER_SIZE %d\n" % len(header))
        f.write("#define PS5_ASSET_TOTAL_OPS %d\n" % total_ops)
        f.write("#define PS5_ASSET_LITERALS_SIZE %d\n" % len(literals))
        f.write("enum { PS5_ASSET_OP_ROM = 0, PS5_ASSET_OP_DECOMP = 1, PS5_ASSET_OP_LITERAL = 2 };\n")
        f.write("typedef struct { uint32_t kind, a, b; } Ps5RomAssetOp;\n\n")
        f.write("extern const uint8_t ps5_asset_header[PS5_ASSET_HEADER_SIZE];\n")
        f.write("extern const Ps5RomAssetOp ps5_asset_ops[PS5_ASSET_TOTAL_OPS];\n")
        f.write("extern const uint32_t ps5_asset_op_start[PS5_ASSET_COUNT + 1];\n")
        f.write("extern const uint32_t ps5_asset_sizes[PS5_ASSET_COUNT];\n")
        f.write("extern const uint8_t ps5_asset_literals[PS5_ASSET_LITERALS_SIZE ? PS5_ASSET_LITERALS_SIZE : 1];\n")

    kind_ids = {"R": 0, "D": 1, "L": 2}
    with open(OUT_C, "w") as f:
        f.write("/* Generated by ps5/tools/gen_rom_asset_recipe.py. Do not edit.\n")
        f.write(" * Contains no ROM data: only structural metadata, ROM offsets and\n")
        f.write(" * the two LZ-decompression source addresses. */\n")
        f.write('#include "rom_asset_recipe.h"\n\n')
        emit_array(f, "uint8_t", "ps5_asset_header", header, per_line=16, fmt="0x%02x")
        f.write("const Ps5RomAssetOp ps5_asset_ops[%d] = {\n" % total_ops)
        for aops in ops:
            for kind, a, b in aops:
                f.write("  { %d, %du, %du },\n" % (kind_ids[kind], a, b))
        f.write("};\n\n")
        emit_array(f, "uint32_t", "ps5_asset_op_start", op_start)
        emit_array(f, "uint32_t", "ps5_asset_sizes", list(sizes))
        if literals:
            emit_array(f, "uint8_t", "ps5_asset_literals", literals, per_line=16, fmt="0x%02x")
        else:
            f.write("const uint8_t ps5_asset_literals[1] = { 0 };\n")
    print(f"wrote {OUT_H}")
    print(f"wrote {OUT_C}")
    print(f"{len(assets)} assets, {total_ops} operations, {len(header)} header bytes, {len(literals)} literal bytes")


if __name__ == "__main__":
    main()
