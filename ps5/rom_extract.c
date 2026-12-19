/*
 * Rebuild smw_assets.dat on the PS5 from the user's own Super Mario World ROM.
 *
 * The Python extractor is a development tool.  This file uses the compact
 * recipe in rom_asset_recipe.c: the same US ROM is either copied in slices or
 * has its two compressed graphics streams expanded with the game's LZ code.
 * Nothing in this file contains the ROM or extracted game data.
 */
#include "rom_extract.h"
#include "rom_asset_recipe.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PS5_ASSET_PATH "/app0/smw_assets.dat"
#define PS5_ROM_DIR "/app0/rom"
#define PS5_ROM_BYTES 524288u
#define PS5_ROM_BYTES_SMC (524288u + 512u)

/* 6B47BB75D16514B6A476AA0C73A683A2A4C18765 */
static const uint8_t kUsRomSha1[20] = {
  0x6b, 0x47, 0xbb, 0x75, 0xd1, 0x65, 0x14, 0xb6, 0xa4, 0x76,
  0xaa, 0x0c, 0x73, 0xa6, 0x83, 0xa2, 0xa4, 0xc1, 0x87, 0x65,
};

/* --------------------------------------------------------------------- */
/* SHA-1                                                                 */
/* --------------------------------------------------------------------- */

typedef struct {
  uint32_t h[5];
  uint64_t total;
  uint8_t block[64];
  size_t used;
} Sha1;

static uint32_t rol32(uint32_t x, unsigned n) {
  return (x << n) | (x >> (32 - n));
}

static void sha1_block(Sha1 *s, const uint8_t *p) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++)
    w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
           ((uint32_t)p[i * 4 + 2] << 8) | p[i * 4 + 3];
  for (int i = 16; i < 80; i++)
    w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5a827999; }
    else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
    else { f = b ^ c ^ d; k = 0xca62c1d6; }
    uint32_t t = rol32(a, 5) + f + e + k + w[i];
    e = d; d = c; c = rol32(b, 30); b = a; a = t;
  }
  s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}

static void sha1_init(Sha1 *s) {
  s->h[0] = 0x67452301; s->h[1] = 0xefcdab89; s->h[2] = 0x98badcfe;
  s->h[3] = 0x10325476; s->h[4] = 0xc3d2e1f0;
  s->total = 0; s->used = 0;
}

static void sha1_update(Sha1 *s, const uint8_t *p, size_t n) {
  s->total += n;
  if (s->used) {
    size_t take = 64 - s->used;
    if (take > n) take = n;
    memcpy(s->block + s->used, p, take);
    s->used += take; p += take; n -= take;
    if (s->used == 64) { sha1_block(s, s->block); s->used = 0; }
  }
  while (n >= 64) { sha1_block(s, p); p += 64; n -= 64; }
  if (n) { memcpy(s->block, p, n); s->used = n; }
}

static void sha1_final(Sha1 *s, uint8_t out[20]) {
  uint64_t bits = s->total * 8;
  uint8_t pad = 0x80;
  sha1_update(s, &pad, 1);
  uint8_t zero = 0;
  while (s->used != 56) sha1_update(s, &zero, 1);
  uint8_t len[8];
  for (int i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - i * 8));
  sha1_update(s, len, 8);
  for (int i = 0; i < 5; i++) {
    out[i * 4] = (uint8_t)(s->h[i] >> 24);
    out[i * 4 + 1] = (uint8_t)(s->h[i] >> 16);
    out[i * 4 + 2] = (uint8_t)(s->h[i] >> 8);
    out[i * 4 + 3] = (uint8_t)s->h[i];
  }
}

/* --------------------------------------------------------------------- */
/* ROM access and the game's LZ decompressor                             */
/* --------------------------------------------------------------------- */

static uint32_t rom_file_offset(uint32_t ea) {
  return ((ea >> 16) & 0x7f) * 0x8000u + (ea & 0x7fffu);
}

typedef struct {
  const uint8_t *rom;
  uint32_t ea;
  uint32_t len;
  int ok;
} RomReader;

static uint8_t rom_reader_next(RomReader *r) {
  if (!r->ok) return 0;
  uint32_t off = rom_file_offset(r->ea);
  if (off >= r->len) { r->ok = 0; return 0; }
  uint8_t b = r->rom[off];
  r->ea++;
  if ((r->ea & 0xffffu) == 0) r->ea += 0x8000u;
  return b;
}

/* Exact port of util.decomp(ea, util.get_byte, return_length=True). */
static int decomp_asset(const uint8_t *rom, uint32_t rom_len, uint32_t ea,
                        uint8_t *out, uint32_t out_len) {
  RomReader r = { rom, ea, rom_len, 1 };
  uint32_t pos = 0;
  for (;;) {
    uint32_t b = rom_reader_next(&r);
    if (!r.ok) return -1;
    if (b == 0xff) break;
    uint32_t lx, cmd;
    if ((b & 0xe0) != 0xe0) {
      lx = b & 0x1f;
      cmd = b & 0xe0;
    } else {
      cmd = (b << 3) & 0xe0;
      lx = ((b & 3) << 8) | rom_reader_next(&r);
      if (!r.ok) return -1;
    }
    lx++;
    if (cmd == 0) {
      if (lx > out_len - pos) return -1;
      while (lx--) out[pos++] = rom_reader_next(&r);
      if (!r.ok) return -1;
    } else if (cmd & 0x80) {
      uint32_t offs = (uint32_t)rom_reader_next(&r) << 8;
      offs |= rom_reader_next(&r);
      if (!r.ok) return -1;
      if (lx > out_len - pos) return -1;
      while (lx--) {
        if (offs >= pos) return -1;
        out[pos++] = out[offs++];
      }
    } else if ((cmd & 0x40) == 0) {
      uint8_t v = rom_reader_next(&r);
      if (!r.ok) return -1;
      if (lx > out_len - pos) return -1;
      while (lx--) out[pos++] = v;
    } else if ((cmd & 0x20) == 0) {
      uint8_t b1 = rom_reader_next(&r), b2 = rom_reader_next(&r);
      if (!r.ok) return -1;
      if (lx > out_len - pos) return -1;
      while (lx) {
        out[pos++] = b1;
        if (lx == 1) break;
        out[pos++] = b2;
        lx -= 2;
      }
    } else {
      uint8_t v = rom_reader_next(&r);
      if (!r.ok) return -1;
      if (lx > out_len - pos) return -1;
      while (lx--) { out[pos++] = v; v = (uint8_t)(v + 1); }
    }
  }
  return (pos == out_len && r.ok) ? 0 : -1;
}

/* --------------------------------------------------------------------- */
/* Reading the ROM and writing the asset file                            */
/* --------------------------------------------------------------------- */

static int g_allow_rom_hacks;

void ps5_rom_extract_set_allow_hacks(int allow) {
  g_allow_rom_hacks = allow;
}

static uint8_t *read_rom_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long length = ftell(f);
  if (length != (long)PS5_ROM_BYTES && length != (long)PS5_ROM_BYTES_SMC) {
    fprintf(stderr, "[SMW] %s is not a 512 KiB US ROM (size %ld)\n", path, length);
    fclose(f);
    return NULL;
  }
  long skip = length == (long)PS5_ROM_BYTES_SMC ? 512 : 0;
  if (fseek(f, skip, SEEK_SET) != 0) { fclose(f); return NULL; }
  uint8_t *rom = (uint8_t *)malloc(PS5_ROM_BYTES);
  if (!rom) { fclose(f); return NULL; }
  if (fread(rom, 1, PS5_ROM_BYTES, f) != PS5_ROM_BYTES) {
    free(rom); fclose(f); return NULL;
  }
  fclose(f);

  Sha1 sha;
  uint8_t digest[20];
  sha1_init(&sha);
  sha1_update(&sha, rom, PS5_ROM_BYTES);
  sha1_final(&sha, digest);
  if (memcmp(digest, kUsRomSha1, sizeof digest) != 0) {
    if (!g_allow_rom_hacks) {
      fprintf(stderr, "[SMW] %s is not the supported US Super Mario World ROM (SHA-1 mismatch; "
                      "set AllowRomHacks = 1 in smw.ini for experimental ROM-hack extraction)\n", path);
      free(rom);
      return NULL;
    }
    fprintf(stderr, "[SMW] %s is a non-vanilla ROM; trying experimental ROM-hack support\n", path);
  }
  return rom;
}

static int write_bytes(FILE *f, const void *data, size_t n) {
  return fwrite(data, 1, n, f) == n ? 0 : -1;
}

static int write_assets_file(const uint8_t *rom, const char *assets_path) {
  char tmp_path[512];
  if (snprintf(tmp_path, sizeof tmp_path, "%s.tmp", assets_path) >= (int)sizeof tmp_path)
    return -1;
  FILE *f = fopen(tmp_path, "wb");
  if (!f) {
    fprintf(stderr, "[SMW] cannot open %s for writing: %s\n", tmp_path, strerror(errno));
    return -1;
  }
  int failed = 0;
  if (write_bytes(f, ps5_asset_header, sizeof ps5_asset_header) != 0) failed = 1;
  for (uint32_t i = 0; i < PS5_ASSET_COUNT && !failed; i++) {
    uint32_t produced = 0;
    for (uint32_t j = ps5_asset_op_start[i]; j < ps5_asset_op_start[i + 1]; j++) {
      const Ps5RomAssetOp *op = &ps5_asset_ops[j];
      if (op->kind == PS5_ASSET_OP_ROM) {
        if ((uint64_t)op->a + op->b > PS5_ROM_BYTES || write_bytes(f, rom + op->a, op->b) != 0) {
          failed = 1; break;
        }
        produced += op->b;
      } else if (op->kind == PS5_ASSET_OP_DECOMP) {
        uint8_t *buf = (uint8_t *)malloc(op->b);
        if (!buf || decomp_asset(rom, PS5_ROM_BYTES, op->a, buf, op->b) != 0) {
          fprintf(stderr, "[SMW] decompression failed for asset %u\n", (unsigned)i);
          free(buf); failed = 1; break;
        }
        int w = write_bytes(f, buf, op->b);
        free(buf);
        if (w != 0) { failed = 1; break; }
        produced += op->b;
      } else if (op->kind == PS5_ASSET_OP_LITERAL) {
        if (op->a + op->b > PS5_ASSET_LITERALS_SIZE || write_bytes(f, ps5_asset_literals + op->a, op->b) != 0) {
          failed = 1; break;
        }
        produced += op->b;
      } else {
        failed = 1; break;
      }
    }
    if (failed) break;
    if (produced != ps5_asset_sizes[i]) {
      fprintf(stderr, "[SMW] recipe produced %u bytes for asset %u, expected %u\n",
              (unsigned)produced, (unsigned)i, (unsigned)ps5_asset_sizes[i]);
      failed = 1; break;
    }
    while (produced & 3) {
      if (fputc(0, f) == EOF) { failed = 1; break; }
      produced++;
    }
  }
  if (!failed && fflush(f) != 0) failed = 1;
  if (fclose(f) != 0) failed = 1;
  if (failed) {
    remove(tmp_path);
    return -1;
  }
  if (rename(tmp_path, assets_path) != 0) {
    fprintf(stderr, "[SMW] cannot rename %s to %s: %s\n", tmp_path, assets_path, strerror(errno));
    remove(tmp_path);
    return -1;
  }
  return 0;
}

int ps5_rom_extract_assets_from_rom(const char *rom_path, const char *assets_path) {
  uint8_t *rom = read_rom_file(rom_path);
  if (!rom) return -1;
  fprintf(stderr, "[SMW] building smw_assets.dat from %s\n", rom_path);
  int result = write_assets_file(rom, assets_path);
  free(rom);
  if (result == 0) fprintf(stderr, "[SMW] wrote %s\n", assets_path);
  return result;
}

/* --------------------------------------------------------------------- */
/* Boot-time discovery                                                   */
/* --------------------------------------------------------------------- */

static int file_exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f);
  return 1;
}

static int has_rom_extension(const char *name) {
  size_t n = strlen(name);
  if (n < 4) return 0;
  const char *e = name + n - 4;
  if (e[0] != '.') return 0;
  char c1 = e[1], c2 = e[2], c3 = e[3];
  if (c2 != 'f' && c2 != 'F') return 0;
  if (c3 != 'c' && c3 != 'C') return 0;
  if (c1 != 's' && c1 != 'S') return 0;
  return 1;
}

void ps5_rom_extract_ensure_assets(void) {
  if (file_exists(PS5_ASSET_PATH)) return;

  static const char *const candidates[] = {
    "/app0/rom/smw.sfc",
    "/app0/rom/smw.smc",
    "/app0/rom/Super Mario World (USA).sfc",
    "/app0/rom/Super Mario World (USA).smc",
  };
  for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
    if (file_exists(candidates[i]) &&
        ps5_rom_extract_assets_from_rom(candidates[i], PS5_ASSET_PATH) == 0)
      return;
  }

  DIR *dir = opendir(PS5_ROM_DIR);
  if (dir) {
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
      if (entry->d_name[0] == '.') continue;
      if (!has_rom_extension(entry->d_name)) continue;
      char path[512];
      if (snprintf(path, sizeof path, PS5_ROM_DIR "/%s", entry->d_name) >= (int)sizeof path)
        continue;
      if (ps5_rom_extract_assets_from_rom(path, PS5_ASSET_PATH) == 0) {
        closedir(dir);
        return;
      }
    }
    closedir(dir);
  }

  fprintf(stderr,
          "[SMW] smw_assets.dat is missing and no supported ROM was found in %s.\n"
          "[SMW] Put your US Super Mario World ROM there (for example smw.sfc) and launch again.\n",
          PS5_ROM_DIR);
}
