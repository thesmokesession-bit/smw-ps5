/* The updater accepts a release whose SHA-256 digest is signed by the update
 * key in ps5/ps5_update_sig.c.  The private key is not in the repository. */
#include "ps5_update_sig.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <openssl/evp.h>

/* Raw Ed25519 public key; the matching public PEM is docs/smw-update-key.pub. */
static const unsigned char kUpdateKey[32] = {
    0x52, 0xf9, 0x11, 0xf7, 0x82, 0x7d, 0x4c, 0xf7,
    0x54, 0xc7, 0xda, 0x6b, 0x71, 0x96, 0x0f, 0x62,
    0x8c, 0x36, 0x07, 0x12, 0xc5, 0xff, 0x49, 0x4a,
    0xb5, 0x93, 0xa6, 0x3a, 0x06, 0x05, 0x32, 0x42,
};

static int FileDigest(const char *path, unsigned char digest[32], char hex[65],
                      long *size) {
  static unsigned char buffer[1 << 16];
  const int fd = open(path, O_RDONLY | O_CLOEXEC);
  snprintf(hex, 65, "none");
  *size = 0;
  if (fd < 0)
    return 0;
  EVP_MD_CTX *ctx = EVP_MD_CTX_new();
  int ok = ctx != NULL && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1;
  ssize_t got = 0;
  while (ok && (got = read(fd, buffer, sizeof(buffer))) > 0) {
    ok = EVP_DigestUpdate(ctx, buffer, (size_t)got) == 1;
    *size += (long)got;
  }
  unsigned int n = 0;
  ok = ok && got == 0 && EVP_DigestFinal_ex(ctx, digest, &n) == 1 && n == 32;
  EVP_MD_CTX_free(ctx);
  close(fd);
  for (unsigned int i = 0; ok && i < 32; ++i)
    snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return ok;
}

int ps5_update_file_sha256(const char *path, char hex[65], long *size) {
  unsigned char digest[32];
  return FileDigest(path, digest, hex, size);
}

int ps5_update_signature_valid(const char *path, const unsigned char *signature,
                               size_t signature_size) {
  if (signature_size != 64)
    return 0;
  unsigned char digest[32];
  char hex[65];
  long size = 0;
  const int hashed = FileDigest(path, digest, hex, &size);
  EVP_PKEY *key = hashed ? EVP_PKEY_new_raw_public_key(
                               EVP_PKEY_ED25519, NULL, kUpdateKey,
                               sizeof(kUpdateKey))
                         : NULL;
  EVP_MD_CTX *ctx = key != NULL ? EVP_MD_CTX_new() : NULL;
  const int init =
      ctx != NULL && EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, key) == 1;
  const int valid =
      init && EVP_DigestVerify(ctx, signature, signature_size, digest, 32) == 1;
  fprintf(stderr,
          "[SMW] update: sha256 %s of %ld bytes, signature %02x%02x...%02x%02x, "
          "check %s\n",
          hex, size, signature[0], signature[1], signature[62], signature[63],
          valid ? "passed" : "failed");
  EVP_MD_CTX_free(ctx);
  EVP_PKEY_free(key);
  return valid;
}
