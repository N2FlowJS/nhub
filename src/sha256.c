#include "nhub.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

typedef struct nhub_sha256_ctx {
  uint32_t state[8];
  uint64_t bitlen;
  uint8_t data[64];
  size_t datalen;
} nhub_sha256_ctx_t;

static inline uint32_t rotr32(uint32_t x, uint32_t n) {
  return (x >> n) | (x << (32U - n));
}

static const uint32_t K256[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

static void sha256_transform(nhub_sha256_ctx_t *ctx, const uint8_t data[64]) {
  uint32_t m[64];
  for (size_t i = 0U, j = 0U; i < 16U; i++, j += 4U) {
    m[i] = ((uint32_t)data[j] << 24U) | ((uint32_t)data[j + 1U] << 16U) |
           ((uint32_t)data[j + 2U] << 8U) | (uint32_t)data[j + 3U];
  }
  for (size_t i = 16U; i < 64U; i++) {
    uint32_t s0 = rotr32(m[i - 15U], 7U) ^ rotr32(m[i - 15U], 18U) ^ (m[i - 15U] >> 3U);
    uint32_t s1 = rotr32(m[i - 2U], 17U) ^ rotr32(m[i - 2U], 19U) ^ (m[i - 2U] >> 10U);
    m[i] = m[i - 16U] + s0 + m[i - 7U] + s1;
  }

  uint32_t a = ctx->state[0];
  uint32_t b = ctx->state[1];
  uint32_t c = ctx->state[2];
  uint32_t d = ctx->state[3];
  uint32_t e = ctx->state[4];
  uint32_t f = ctx->state[5];
  uint32_t g = ctx->state[6];
  uint32_t h = ctx->state[7];

  for (size_t i = 0U; i < 64U; i++) {
    uint32_t S1 = rotr32(e, 6U) ^ rotr32(e, 11U) ^ rotr32(e, 25U);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t temp1 = h + S1 + ch + K256[i] + m[i];
    uint32_t S0 = rotr32(a, 2U) ^ rotr32(a, 13U) ^ rotr32(a, 22U);
    uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    uint32_t temp2 = S0 + maj;

    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }

  ctx->state[0] += a;
  ctx->state[1] += b;
  ctx->state[2] += c;
  ctx->state[3] += d;
  ctx->state[4] += e;
  ctx->state[5] += f;
  ctx->state[6] += g;
  ctx->state[7] += h;
}

static void sha256_init(nhub_sha256_ctx_t *ctx) {
  ctx->datalen = 0U;
  ctx->bitlen = 0ULL;
  ctx->state[0] = 0x6a09e667U;
  ctx->state[1] = 0xbb67ae85U;
  ctx->state[2] = 0x3c6ef372U;
  ctx->state[3] = 0xa54ff53aU;
  ctx->state[4] = 0x510e527fU;
  ctx->state[5] = 0x9b05688cU;
  ctx->state[6] = 0x1f83d9abU;
  ctx->state[7] = 0x5be0cd19U;
}

static void sha256_update(nhub_sha256_ctx_t *ctx, const uint8_t *data, size_t len) {
  for (size_t i = 0U; i < len; i++) {
    ctx->data[ctx->datalen++] = data[i];
    if (ctx->datalen == 64U) {
      sha256_transform(ctx, ctx->data);
      ctx->bitlen += 512ULL;
      ctx->datalen = 0U;
    }
  }
}

static void sha256_final(nhub_sha256_ctx_t *ctx, uint8_t hash[32]) {
  size_t i = ctx->datalen;
  if (ctx->datalen < 56U) {
    ctx->data[i++] = 0x80U;
    while (i < 56U) {
      ctx->data[i++] = 0x00U;
    }
  } else {
    ctx->data[i++] = 0x80U;
    while (i < 64U) {
      ctx->data[i++] = 0x00U;
    }
    sha256_transform(ctx, ctx->data);
    memset(ctx->data, 0, 56U);
  }

  ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
  for (size_t j = 0U; j < 8U; j++) {
    ctx->data[63U - j] = (uint8_t)((ctx->bitlen >> (j * 8U)) & 0xffU);
  }
  sha256_transform(ctx, ctx->data);

  for (size_t j = 0U; j < 8U; j++) {
    hash[j * 4U + 0U] = (uint8_t)((ctx->state[j] >> 24U) & 0xffU);
    hash[j * 4U + 1U] = (uint8_t)((ctx->state[j] >> 16U) & 0xffU);
    hash[j * 4U + 2U] = (uint8_t)((ctx->state[j] >> 8U) & 0xffU);
    hash[j * 4U + 3U] = (uint8_t)(ctx->state[j] & 0xffU);
  }
}

void nhub_sha256_bytes(const void *data, size_t len, uint8_t out_digest[32]) {
  if (!out_digest) {
    return;
  }
  nhub_sha256_ctx_t ctx;
  sha256_init(&ctx);
  if (data && len > 0U) {
    sha256_update(&ctx, (const uint8_t *)data, len);
  }
  sha256_final(&ctx, out_digest);
}

void nhub_sha256_hex(const uint8_t digest[32], char out_hex[65]) {
  static const char k_hex[] = "0123456789abcdef";
  if (!digest || !out_hex) {
    if (out_hex) {
      out_hex[0] = '\0';
    }
    return;
  }
  for (size_t i = 0U; i < 32U; i++) {
    out_hex[i * 2U] = k_hex[(digest[i] >> 4U) & 0x0fU];
    out_hex[i * 2U + 1U] = k_hex[digest[i] & 0x0fU];
  }
  out_hex[64] = '\0';
}

bool nhub_sha256_file(const char *path, char out_hex[65]) {
  if (!path || path[0] == '\0' || !out_hex) {
    if (out_hex) {
      out_hex[0] = '\0';
    }
    return false;
  }
#ifdef _WIN32
  struct _stat sb;
  if (_stat(path, &sb) != 0 || ((sb.st_mode & _S_IFMT) != _S_IFREG)) {
    out_hex[0] = '\0';
    return false;
  }
#else
  struct stat sb;
  if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode)) {
    out_hex[0] = '\0';
    return false;
  }
#endif
  FILE *fp = fopen(path, "rb");
  if (!fp) {
    out_hex[0] = '\0';
    return false;
  }

  nhub_sha256_ctx_t ctx;
  sha256_init(&ctx);
  uint8_t buf[16384];
  for (;;) {
    size_t n = fread(buf, 1U, sizeof(buf), fp);
    if (n > 0U) {
      sha256_update(&ctx, buf, n);
    }
    if (n < sizeof(buf)) {
      if (ferror(fp)) {
        fclose(fp);
        out_hex[0] = '\0';
        return false;
      }
      break;
    }
  }
  fclose(fp);

  uint8_t digest[32];
  sha256_final(&ctx, digest);
  nhub_sha256_hex(digest, out_hex);
  return true;
}

static bool is_valid_hex64(const char *s) {
  if (!s) {
    return false;
  }
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    if (!isxdigit((unsigned char)s[i])) {
      return false;
    }
  }
  return s[NHUB_SHA256_HEX_LEN] == '\0';
}

static bool copy_sha256_hex64(const char *s, char out_hex[65]) {
  if (!s || !out_hex) {
    return false;
  }
  char buf[65];
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (!isxdigit(ch)) {
      return false;
    }
    buf[i] = (char)tolower(ch);
  }
  buf[NHUB_SHA256_HEX_LEN] = '\0';
  memcpy(out_hex, buf, 65U);
  return true;
}

bool nhub_parse_sha256sums_line(const char *line, char out_hex[65], char *out_name, size_t name_cap) {
  if (out_hex) {
    out_hex[0] = '\0';
  }
  if (out_name && name_cap > 0U) {
    out_name[0] = '\0';
  }
  if (!line || !out_hex || !out_name || name_cap < 2U) {
    return false;
  }

  const char *p = line;
  if ((unsigned char)p[0] == 0xEFU &&
      (unsigned char)p[1] == 0xBBU &&
      (unsigned char)p[2] == 0xBFU) {
    p += 3;
  }
  while (*p == ' ' || *p == '\t') {
    p++;
  }
  if (*p == '\0' || *p == '#') {
    return false;
  }

  char hex_buf[65];
  if (strncmp(p, "SHA256 (", 8U) == 0) {
    const char *name_start = p + 8U;
    if (name_start[0] == '.' && (name_start[1] == '/' || name_start[1] == '\\')) {
      name_start += 2;
    }
    const char *sep = strstr(name_start, ") = ");
    if (!sep || sep == name_start) {
      return false;
    }
    size_t bname_len = (size_t)(sep - name_start);
    if (bname_len >= name_cap) {
      return false;
    }
    const char *hex_start = sep + 4U;
    if (!copy_sha256_hex64(hex_start, hex_buf)) {
      return false;
    }
    const char *tail = hex_start + NHUB_SHA256_HEX_LEN;
    while (*tail == ' ' || *tail == '\t' || *tail == '\r' || *tail == '\n') {
      tail++;
    }
    if (*tail != '\0') {
      return false;
    }
    memcpy(out_hex, hex_buf, 65U);
    memcpy(out_name, name_start, bname_len);
    out_name[bname_len] = '\0';
    return true;
  }

  if (!copy_sha256_hex64(p, hex_buf)) {
    return false;
  }
  p += NHUB_SHA256_HEX_LEN;

  if (*p != ' ' && *p != '\t') {
    return false;
  }
  while (*p == ' ' || *p == '\t') {
    p++;
  }
  if (*p == '*') {
    p++;
  }
  if (p[0] == '.' && (p[1] == '/' || p[1] == '\\')) {
    p += 2;
  }

  size_t nlen = strlen(p);
  while (nlen > 0U && (p[nlen - 1U] == '\r' || p[nlen - 1U] == '\n' ||
                       p[nlen - 1U] == ' ' || p[nlen - 1U] == '\t')) {
    nlen--;
  }
  if (nlen == 0U || nlen >= name_cap) {
    return false;
  }

  memcpy(out_hex, hex_buf, 65U);
  memcpy(out_name, p, nlen);
  out_name[nlen] = '\0';
  return true;
}

bool nhub_lookup_sha256sums(const char *sums_text, const char *asset_name, char out_hex[65]) {
  if (out_hex) {
    out_hex[0] = '\0';
  }
  if (!sums_text || !asset_name || asset_name[0] == '\0' || !out_hex) {
    return false;
  }
  bool found = false;
  char matched[65] = "";
  const char *p = sums_text;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len > 0U && len < 1024U) {
      char line_buf[1024];
      memcpy(line_buf, p, len);
      line_buf[len] = '\0';
      char hex_buf[65];
      char name_buf[512];
      if (nhub_parse_sha256sums_line(line_buf, hex_buf, name_buf, sizeof(name_buf)) &&
          strcmp(name_buf, asset_name) == 0) {
        if (!found) {
          memcpy(matched, hex_buf, 65U);
          found = true;
        } else {
          unsigned char diff = 0U;
          for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
            char a = (char)tolower((unsigned char)matched[i]);
            char b = (char)tolower((unsigned char)hex_buf[i]);
            diff |= (unsigned char)(a ^ b);
          }
          if (diff != 0U) {
            out_hex[0] = '\0';
            return false;
          }
        }
      }
    }
    p = nl ? (nl + 1) : (p + len);
  }
  if (found) {
    memcpy(out_hex, matched, 65U);
    return true;
  }
  return false;
}

bool nhub_verify_file_sha256(const char *file_path, const char *expected_hex) {
  if (!file_path || !is_valid_hex64(expected_hex)) {
    return false;
  }
  char actual[65];
  if (!nhub_sha256_file(file_path, actual)) {
    return false;
  }
  unsigned char diff = 0U;
  for (size_t i = 0U; i < NHUB_SHA256_HEX_LEN; i++) {
    char a = (char)tolower((unsigned char)actual[i]);
    char b = (char)tolower((unsigned char)expected_hex[i]);
    diff |= (unsigned char)(a ^ b);
  }
  return diff == 0U;
}
