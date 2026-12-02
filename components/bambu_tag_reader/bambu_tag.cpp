#include "bambu_tag.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "mbedtls/md.h"

namespace esphome::bambu_tag_reader {

// Fixed HKDF inputs from deriveKeys.py. The salt is a constant shared by every
// tag; the per-tag variation comes entirely from the UID.
static const uint8_t BAMBU_HKDF_SALT[16] = {0x9A, 0x75, 0x9C, 0xF2, 0xC4, 0xF7, 0xCA, 0xFF,
                                            0x22, 0x2C, 0xB9, 0x76, 0x9B, 0x41, 0xBC, 0x96};
// The trailing NUL is part of the info string, so sizeof() is used deliberately
// rather than strlen().
static const char BAMBU_HKDF_INFO[] = "RFID-A";

static constexpr size_t SHA256_LEN = 32;
static constexpr size_t OKM_LEN = BAMBU_KEY_COUNT * BAMBU_KEY_SIZE;  // 96

bool derive_bambu_keys(const uint8_t *uid, size_t uid_len, uint8_t out_keys[BAMBU_KEY_COUNT][BAMBU_KEY_SIZE]) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (md == nullptr) {
    return false;
  }

  // HKDF-Extract. Written against the plain HMAC API rather than
  // mbedtls_hkdf(), because MBEDTLS_HKDF_C is an opt-in sdkconfig symbol on
  // ESP-IDF while HMAC-SHA256 is always compiled in - this keeps the component
  // working without any sdkconfig_options in the YAML.
  uint8_t prk[SHA256_LEN];
  if (mbedtls_md_hmac(md, BAMBU_HKDF_SALT, sizeof(BAMBU_HKDF_SALT), uid, uid_len, prk) != 0) {
    return false;
  }

  // HKDF-Expand to 96 bytes: T(i) = HMAC(PRK, T(i-1) || info || i), i from 1.
  uint8_t okm[OKM_LEN];
  uint8_t t[SHA256_LEN];
  size_t t_len = 0;  // T(0) is the empty string

  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  bool ok = mbedtls_md_setup(&ctx, md, 1 /* enable HMAC */) == 0;

  for (uint8_t i = 1; ok && (size_t) (i - 1) * SHA256_LEN < OKM_LEN; i++) {
    ok = mbedtls_md_hmac_starts(&ctx, prk, sizeof(prk)) == 0 &&
         mbedtls_md_hmac_update(&ctx, t, t_len) == 0 &&
         mbedtls_md_hmac_update(&ctx, (const uint8_t *) BAMBU_HKDF_INFO, sizeof(BAMBU_HKDF_INFO)) == 0 &&
         mbedtls_md_hmac_update(&ctx, &i, 1) == 0 && mbedtls_md_hmac_finish(&ctx, t) == 0;
    if (!ok) {
      break;
    }
    t_len = SHA256_LEN;
    const size_t offset = (size_t) (i - 1) * SHA256_LEN;
    std::memcpy(okm + offset, t, std::min(SHA256_LEN, OKM_LEN - offset));
  }

  mbedtls_md_free(&ctx);
  if (!ok) {
    return false;
  }

  // uint8_t[16][6] is 96 contiguous bytes, so the split into per-sector keys is
  // just the copy.
  std::memcpy(out_keys, okm, OKM_LEN);
  return true;
}

// Bambu pads its fixed width string fields with NULs, but tags in the wild also
// show 0xFF and trailing spaces, so all three are trimmed.
static std::string ascii_field(const uint8_t *data, size_t len) {
  size_t end = 0;
  while (end < len && data[end] != 0x00 && data[end] != 0xFF) {
    end++;
  }
  while (end > 0 && data[end - 1] == ' ') {
    end--;
  }
  return std::string(reinterpret_cast<const char *>(data), end);
}

static uint16_t le16(const uint8_t *data) { return (uint16_t) data[0] | ((uint16_t) data[1] << 8); }

static float le_float(const uint8_t *data) {
  float value;
  std::memcpy(&value, data, sizeof(value));  // ESP32 is little endian, as is the tag
  return value;
}

bool parse_bambu_blocks(const std::vector<uint8_t> &blocks, BambuTagInfo &info) {
  // Five blocks, in the order read_bambu_tag_ collects them.
  if (blocks.size() < 5 * BAMBU_BLOCK_SIZE) {
    return false;
  }
  const uint8_t *b1 = blocks.data();
  const uint8_t *b2 = b1 + BAMBU_BLOCK_SIZE;
  const uint8_t *b4 = b2 + BAMBU_BLOCK_SIZE;
  const uint8_t *b5 = b4 + BAMBU_BLOCK_SIZE;
  const uint8_t *b6 = b5 + BAMBU_BLOCK_SIZE;

  info.material_variant = ascii_field(b1, 8);
  info.material_id = ascii_field(b1 + 8, 8);
  info.filament_type = ascii_field(b2, BAMBU_BLOCK_SIZE);
  info.detailed_type = ascii_field(b4, BAMBU_BLOCK_SIZE);

  char color[7];
  std::snprintf(color, sizeof(color), "%02X%02X%02X", b5[0], b5[1], b5[2]);
  info.color_rgb = color;
  info.color_alpha = b5[3];
  info.spool_weight_g = le16(b5 + 4);
  info.filament_diameter_mm = le_float(b5 + 8);

  info.drying_temp_c = le16(b6 + 0);
  info.drying_time_h = le16(b6 + 2);
  info.bed_temp_c = le16(b6 + 6);
  info.max_hotend_temp_c = le16(b6 + 8);
  info.min_hotend_temp_c = le16(b6 + 10);

  // Authentication already succeeded with tag-derived keys by this point, which
  // is itself strong evidence this is a Bambu tag, so the check here only has
  // to catch a blank or garbled read.
  return !info.material_id.empty() || !info.detailed_type.empty() || !info.filament_type.empty();
}

}  // namespace esphome::bambu_tag_reader
