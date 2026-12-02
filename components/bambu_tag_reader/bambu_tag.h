#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace esphome::bambu_tag_reader {

// Bambu Lab spool tags are Mifare Classic 1K. Every sector is locked with a
// key A that is derived from the tag's own UID, so the keys differ per tag and
// have to be computed at scan time. Layout and derivation both come from
// https://github.com/Bambu-Research-Group/RFID-Tag-Guide (BambuLabRfid.md and
// deriveKeys.py).

static constexpr uint8_t BAMBU_KEY_COUNT = 16;  // one key A per sector
static constexpr uint8_t BAMBU_KEY_SIZE = 6;
static constexpr uint8_t BAMBU_BLOCK_SIZE = 16;

// Blocks that carry everything the OS1.0 payload needs, in read order. Sector 0
// holds the material identity, sector 1 the appearance and temperatures.
static constexpr uint8_t BAMBU_BLOCK_MATERIAL_ID = 1;   // sector 0
static constexpr uint8_t BAMBU_BLOCK_FILAMENT_TYPE = 2; // sector 0
static constexpr uint8_t BAMBU_BLOCK_DETAILED_TYPE = 4; // sector 1
static constexpr uint8_t BAMBU_BLOCK_COLOR = 5;         // sector 1
static constexpr uint8_t BAMBU_BLOCK_TEMPS = 6;         // sector 1

struct BambuTagInfo {
  // Block 1: the printer-facing filament code, e.g. "GFA00". This is the value
  // the AMS itself stores, so passing it through beats re-deriving a code from
  // brand and type strings.
  std::string material_id;
  // Block 1 offset 0, e.g. "A00-K0". Kept for logging/diagnostics.
  std::string material_variant;
  std::string filament_type;   // Block 2, e.g. "PLA"
  std::string detailed_type;   // Block 4, e.g. "PLA Basic"
  // Block 5 offset 0 is RGBA, but only RGB is kept: the QRSpool backend hands
  // the value to bambulabs_api, which asserts a 6 character hex code and
  // appends the alpha itself.
  std::string color_rgb;
  uint8_t color_alpha{0xFF};
  uint16_t spool_weight_g{0};      // Block 5 offset 4
  float filament_diameter_mm{0};   // Block 5 offset 8
  uint16_t drying_temp_c{0};       // Block 6 offset 0
  uint16_t drying_time_h{0};       // Block 6 offset 2
  uint16_t bed_temp_c{0};          // Block 6 offset 6
  uint16_t max_hotend_temp_c{0};   // Block 6 offset 8
  uint16_t min_hotend_temp_c{0};   // Block 6 offset 10
};

// HKDF-SHA256 over the tag UID, producing all 16 sector keys at once.
//
// The argument order in the reference deriveKeys.py is easy to misread: it
// calls PyCryptodome's HKDF(master, key_len, salt, hashmod, num_keys, context)
// as HKDF(uid, 6, master, ...), so the *UID* is the input keying material and
// the 16 byte constant is the salt - not the other way around.
//
// out_keys is 16 * 6 = 96 contiguous bytes, which is exactly one HKDF expand to
// L=96 split into 6 byte chunks; key n unlocks sector n.
bool derive_bambu_keys(const uint8_t *uid, size_t uid_len, uint8_t out_keys[BAMBU_KEY_COUNT][BAMBU_KEY_SIZE]);

// Fills info from the five raw blocks listed above, in that order. Returns
// false if the data is obviously not a Bambu tag.
bool parse_bambu_blocks(const std::vector<uint8_t> &blocks, BambuTagInfo &info);

}  // namespace esphome::bambu_tag_reader
