#include "bambu_tag_reader.h"

#include <cstdio>
#include <cstring>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

// Protocol references:
// - NXP UM0701-02 "PN532 User Manual": frame format (6.2.1), SPI host
//   interface (6.2.5), InListPassiveTarget (7.3.5), InDataExchange (7.3.8)
// - NXP MF1S50YYX "MIFARE Classic EV1 1K": AUTH (0x60) and READ (0x30)

namespace esphome::bambu_tag_reader {

static const char *const TAG = "bambu_tag_reader";

// SPI operation bytes, sent first in every transaction (UM0701-02, 6.2.5)
static constexpr uint8_t SPI_DATA_WRITE = 0x01;
static constexpr uint8_t SPI_STATUS_READ = 0x02;
static constexpr uint8_t SPI_DATA_READ = 0x03;

// Frame identifiers: host to PN532, and PN532 to host
static constexpr uint8_t TFI_HOST_TO_PN532 = 0xD4;
static constexpr uint8_t TFI_PN532_TO_HOST = 0xD5;

static constexpr uint8_t CMD_INLISTPASSIVETARGET = 0x4A;
static constexpr uint8_t CMD_INDATAEXCHANGE = 0x40;

static constexpr uint8_t MIFARE_CMD_AUTH_A = 0x60;
static constexpr uint8_t MIFARE_CMD_READ = 0x30;

static constexpr uint8_t ACK_FRAME[] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};

// Mifare exchanges answer in a few ms; this matches what the stock driver
// allows. InListPassiveTarget with no tag never answers at all (the chip
// retries forever by default), so this is also how a missing tag shows up.
static constexpr uint32_t READY_TIMEOUT_MS = 100;

// Largest command this component sends: InDataExchange AUTH is
// 0x40, Tg, 0x60, block, key (6), UID (4) = 14 bytes.
static constexpr size_t MAX_COMMAND = 16;

void BambuTagReader::setup() { this->spi_setup(); }

void BambuTagReader::dump_config() {
  ESP_LOGCONFIG(TAG, "Bambu tag reader:");
  LOG_PIN("  CS Pin: ", this->cs_);
}

// ---------------------------------------------------------------------------
// PN532 host protocol over SPI
// ---------------------------------------------------------------------------

bool BambuTagReader::is_ready_() {
  this->enable();
  this->write_byte(SPI_STATUS_READ);
  // only bit 0 (RDY) of the status byte is defined
  const bool ready = this->read_byte() & 0x01;
  this->disable();
  return ready;
}

bool BambuTagReader::wait_ready_(uint32_t timeout_ms) {
  const uint32_t start = millis();
  while (!this->is_ready_()) {
    if (millis() - start > timeout_ms) {
      return false;
    }
    delay(1);
  }
  return true;
}

void BambuTagReader::write_frame_(const uint8_t *frame, size_t len) {
  this->enable();
  delay(2);
  this->write_byte(SPI_DATA_WRITE);
  this->write_array(frame, len);
  this->disable();
}

bool BambuTagReader::send_command_(const uint8_t *data, size_t len) {
  if (len > MAX_COMMAND) {
    return false;
  }
  // Preamble, start code (2), LEN, LCS, TFI, data, DCS, postamble
  std::array<uint8_t, MAX_COMMAND + 8> frame{};
  size_t n = 0;
  frame[n++] = 0x00;
  frame[n++] = 0x00;
  frame[n++] = 0xFF;
  const uint8_t frame_len = len + 1;  // TFI + data
  frame[n++] = frame_len;
  frame[n++] = static_cast<uint8_t>(-frame_len);
  frame[n++] = TFI_HOST_TO_PN532;
  uint8_t sum = TFI_HOST_TO_PN532;
  for (size_t i = 0; i < len; i++) {
    frame[n++] = data[i];
    sum += data[i];
  }
  frame[n++] = static_cast<uint8_t>(-sum);
  frame[n++] = 0x00;

  this->write_frame_(frame.data(), n);

  if (!this->wait_ready_(READY_TIMEOUT_MS)) {
    ESP_LOGV(TAG, "No ACK for command 0x%02X", data[0]);
    return false;
  }
  std::array<uint8_t, sizeof(ACK_FRAME)> ack{};
  this->enable();
  delay(2);
  this->write_byte(SPI_DATA_READ);
  this->read_array(ack.data(), ack.size());
  this->disable();
  if (std::memcmp(ack.data(), ACK_FRAME, sizeof(ACK_FRAME)) != 0) {
    ESP_LOGV(TAG, "Invalid ACK for command 0x%02X", data[0]);
    return false;
  }
  return true;
}

void BambuTagReader::abort_() {
  // An ACK from the host aborts the command in progress (UM0701-02, 6.2.1.3)
  this->write_frame_(ACK_FRAME, sizeof(ACK_FRAME));
  delay(10);
}

bool BambuTagReader::read_response_(uint8_t command, Response &out) {
  out.len = 0;
  if (!this->wait_ready_(READY_TIMEOUT_MS)) {
    ESP_LOGV(TAG, "Timed out waiting for reply to command 0x%02X", command);
    this->abort_();
    return false;
  }

  this->enable();
  delay(2);
  this->write_byte(SPI_DATA_READ);

  // Preamble, start code (2), LEN, LCS, TFI, response code
  std::array<uint8_t, 7> header{};
  this->read_array(header.data(), header.size());
  const uint8_t frame_len = header[3];  // counts TFI + response code + data
  if (header[0] != 0x00 || header[1] != 0x00 || header[2] != 0xFF ||
      static_cast<uint8_t>(header[3] + header[4]) != 0 || header[5] != TFI_PN532_TO_HOST ||
      header[6] != static_cast<uint8_t>(command + 1) || frame_len < 2 || frame_len - 2u > MAX_RESPONSE) {
    this->disable();
    ESP_LOGV(TAG, "Invalid reply header for command 0x%02X", command);
    return false;
  }

  // Data, then DCS and postamble
  const size_t data_len = frame_len - 2;
  std::array<uint8_t, MAX_RESPONSE + 2> body{};
  this->read_array(body.data(), data_len + 2);
  this->disable();

  // TFI + response code + data + DCS sums to zero
  uint8_t sum = header[5] + header[6];
  for (size_t i = 0; i < data_len + 1; i++) {
    sum += body[i];
  }
  if (sum != 0 || body[data_len + 1] != 0x00) {
    ESP_LOGV(TAG, "Invalid reply checksum for command 0x%02X", command);
    return false;
  }

  std::memcpy(out.data.data(), body.data(), data_len);
  out.len = data_len;
  return true;
}

bool BambuTagReader::data_exchange_(const uint8_t *data, size_t len, Response &out) {
  App.feed_wdt();
  if (!this->send_command_(data, len) || !this->read_response_(CMD_INDATAEXCHANGE, out) || out.len == 0) {
    return false;
  }
  if (out.data[0] != 0x00) {
    ESP_LOGV(TAG, "InDataExchange failed, status 0x%02X", out.data[0]);
    return false;
  }
  std::memmove(out.data.data(), out.data.data() + 1, out.len - 1);
  out.len--;
  return true;
}

// ---------------------------------------------------------------------------
// Bambu Lab spool tag read
// ---------------------------------------------------------------------------

bool BambuTagReader::reselect_(std::vector<uint8_t> &uid) {
  static constexpr uint8_t CMD[] = {
      CMD_INLISTPASSIVETARGET,
      0x01,  // max 1 card
      0x00,  // baud rate ISO14443A (106 kbit/s)
  };
  Response resp;
  if (!this->send_command_(CMD, sizeof(CMD)) || !this->read_response_(CMD_INLISTPASSIVETARGET, resp)) {
    return false;
  }
  // NbTg, Tg, SENS_RES (2), SEL_RES, NFCIDLength, NFCID1...
  if (resp.len < 6 || resp.data[0] != 1) {
    return false;
  }
  const uint8_t uid_len = resp.data[5];
  if (uid_len == 0 || resp.len < 6u + uid_len) {
    return false;
  }
  uid.assign(resp.data.begin() + 6, resp.data.begin() + 6 + uid_len);
  return true;
}

bool BambuTagReader::authenticate_(const std::vector<uint8_t> &uid, uint8_t block, const uint8_t *key) {
  // InDataExchange, Tg, AUTH A, block, key (6), UID (4)
  std::array<uint8_t, 14> cmd{CMD_INDATAEXCHANGE, 0x01, MIFARE_CMD_AUTH_A, block};
  std::memcpy(cmd.data() + 4, key, BAMBU_KEY_SIZE);
  std::memcpy(cmd.data() + 10, uid.data(), 4);
  Response resp;
  return this->data_exchange_(cmd.data(), cmd.size(), resp);
}

bool BambuTagReader::read_block_(uint8_t block, Response &out) {
  const uint8_t cmd[] = {CMD_INDATAEXCHANGE, 0x01, MIFARE_CMD_READ, block};
  if (!this->data_exchange_(cmd, sizeof(cmd), out)) {
    ESP_LOGW(TAG, "Failed to read block %u", block);
    return false;
  }
  if (out.len != BAMBU_BLOCK_SIZE) {
    ESP_LOGW(TAG, "Block %u read returned %u bytes", block, (unsigned) out.len);
    return false;
  }
  return true;
}

bool BambuTagReader::read_bambu_tag_() {
  this->info_ = BambuTagInfo{};
  this->raw_blocks_.clear();

  std::vector<uint8_t> uid;
  if (!this->reselect_(uid)) {
    ESP_LOGW(TAG, "Could not re-select tag for Bambu read");
    return false;
  }

  // Bambu spool tags are Mifare Classic 1K, which always has a 4 byte UID.
  // Anything else is a different tag entirely.
  if (uid.size() != 4) {
    ESP_LOGD(TAG, "Tag has a %u byte UID; not a Bambu tag", (unsigned) uid.size());
    return false;
  }

  uint8_t keys[BAMBU_KEY_COUNT][BAMBU_KEY_SIZE];
  if (!derive_bambu_keys(uid.data(), uid.size(), keys)) {
    ESP_LOGW(TAG, "HKDF key derivation failed");
    return false;
  }

  struct BlockRead {
    uint8_t block;
    uint8_t sector;
  };
  static const BlockRead READS[] = {
      {BAMBU_BLOCK_MATERIAL_ID, 0},   {BAMBU_BLOCK_FILAMENT_TYPE, 0}, {BAMBU_BLOCK_DETAILED_TYPE, 1},
      {BAMBU_BLOCK_COLOR, 1},         {BAMBU_BLOCK_TEMPS, 1},
  };

  // Authenticating is per sector, not per block, so the key is only re-sent
  // when crossing into a new sector.
  int16_t authed_sector = -1;
  for (const auto &read : READS) {
    if (read.sector != authed_sector) {
      if (!this->authenticate_(uid, read.block, keys[read.sector])) {
        // Expected for any Classic tag that is not a Bambu spool - the derived
        // key simply will not open it.
        ESP_LOGD(TAG, "Sector %u did not accept the derived key; not a Bambu tag", read.sector);
        return false;
      }
      authed_sector = read.sector;
    }

    Response data;
    if (!this->read_block_(read.block, data)) {
      return false;
    }
    this->raw_blocks_.insert(this->raw_blocks_.end(), data.data.begin(), data.data.begin() + data.len);
  }

  if (!parse_bambu_blocks(this->raw_blocks_, this->info_)) {
    ESP_LOGW(TAG, "Bambu blocks read but could not be parsed");
    return false;
  }
  return true;
}

std::string BambuTagReader::read_os1() {
  if (!this->read_bambu_tag_()) {
    return "";
  }

  const BambuTagInfo &info = this->info_;

  // The material ID is the printer's own filament code, so it is sent under the
  // RAWCODE brand, which the QRSpool backend passes straight through to the
  // printer instead of trying to match brand and type strings. If a tag somehow
  // lacks one, fall back to the human readable type and let the server match it.
  std::string type = info.material_id;
  std::string brand = "RAWCODE";
  if (type.empty()) {
    type = info.detailed_type.empty() ? info.filament_type : info.detailed_type;
    brand = "Bambu";
  }
  if (type.empty()) {
    return "";
  }

  ESP_LOGI(TAG, "Bambu tag: %s (%s / %s), color #%s, nozzle %u-%u C, %u g, %.2f mm", info.material_id.c_str(),
           info.detailed_type.c_str(), info.material_variant.c_str(), info.color_rgb.c_str(),
           info.min_hotend_temp_c, info.max_hotend_temp_c, info.spool_weight_g, info.filament_diameter_mm);

  // Same OS1.0 shape the NDEF tags produce, so the REST layer needs no changes:
  // OS1.0|TYPE|COLOR_HEX|BRAND|MIN_TEMP|MAX_TEMP
  char buf[128];
  std::snprintf(buf, sizeof(buf), "OS1.0|%s|%s|%s|%u|%u", type.c_str(), info.color_rgb.c_str(), brand.c_str(),
                info.min_hotend_temp_c, info.max_hotend_temp_c);
  return std::string(buf);
}

std::string BambuTagReader::last_raw_hex() const {
  std::string out;
  out.reserve(this->raw_blocks_.size() * 2);
  char byte_buf[3];
  for (uint8_t b : this->raw_blocks_) {
    std::snprintf(byte_buf, sizeof(byte_buf), "%02X", b);
    out += byte_buf;
  }
  return out;
}

}  // namespace esphome::bambu_tag_reader
