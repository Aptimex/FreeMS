#pragma once

#include "esphome/components/spi/spi.h"
#include "esphome/core/component.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "bambu_tag.h"

namespace esphome::bambu_tag_reader {

// Reads Bambu Lab spool tags through a PN532 that the stock pn532_spi
// component already drives.
//
// This is deliberately not built on ESPHome's pn532 component. It is a second
// SPI device on the same CS pin, carrying its own minimal implementation of the
// PN532 host protocol (frames, ACK, status polling - all fixed by NXP's
// UM0701-02 manual, not by ESPHome). That keeps it independent of the pn532
// component's internals, which upstream reworks from time to time.
//
// Sharing the chip is safe because the stock driver runs its on_tag triggers
// synchronously from its own loop(): nothing else talks to the PN532 while an
// on_tag automation is running, and the stock driver only turns the RF field
// off after the triggers return.
class BambuTagReader : public Component,
                       public spi::SPIDevice<spi::BIT_ORDER_LSB_FIRST, spi::CLOCK_POLARITY_LOW,
                                             spi::CLOCK_PHASE_LEADING, spi::DATA_RATE_1MHZ> {
 public:
  void setup() override;
  void dump_config() override;

  // Reads the tag currently in the field as a Bambu spool tag and renders it as
  // an OS1.0 string, so that a Bambu tag and an OpenSpool NDEF tag both reach
  // the REST layer in exactly the same shape. Returns "" if there is no tag,
  // it is not a Bambu tag, or the read failed.
  //
  // Call this from the stock reader's on_tag automation. It re-selects the tag
  // itself (which also yields the UID the keys are derived from), so it needs
  // nothing from the stock driver.
  std::string read_os1();

  // Valid after a read_os1() that returned non-empty. Exposes the fields that
  // do not fit in an OS1.0 string (spool weight, diameter, drying and bed
  // temperatures) for anything that wants to forward them elsewhere.
  const BambuTagInfo &bambu_info() const { return this->info_; }

  // The five raw blocks from the last successful read, as uppercase hex. For
  // offloading untouched tag data to a separate endpoint, or for debugging a
  // tag whose layout does not parse.
  std::string last_raw_hex() const;

 protected:
  // Largest frame body this component ever receives: an InListPassiveTarget
  // reply for a tag with a 10 byte UID and a short ATS, or an InDataExchange
  // reply carrying one 16 byte block. Bigger replies are rejected.
  static constexpr size_t MAX_RESPONSE = 48;
  struct Response {
    std::array<uint8_t, MAX_RESPONSE> data{};
    size_t len{0};
  };

  // --- PN532 host protocol over SPI (UM0701-02, 6.2.5 and 6.2.1) ---
  bool is_ready_();
  bool wait_ready_(uint32_t timeout_ms);
  void write_frame_(const uint8_t *frame, size_t len);
  // Sends a command frame and waits for the PN532's ACK.
  bool send_command_(const uint8_t *data, size_t len);
  // Reads the reply to `command`; `out` holds only the bytes after the
  // response code. Aborts the command on timeout so the chip is left idle for
  // the stock driver.
  bool read_response_(uint8_t command, Response &out);
  void abort_();
  // InDataExchange with target 1; true only if the PN532 reports status 0.
  // `out` then holds the target's reply without the status byte.
  bool data_exchange_(const uint8_t *data, size_t len, Response &out);

  // --- Bambu tag read ---
  // Re-runs InListPassiveTarget. Required because the stock driver has already
  // tried, and failed, to authenticate the tag with the NDEF key, and a failed
  // Mifare authentication leaves the card unselected.
  bool reselect_(std::vector<uint8_t> &uid);
  bool authenticate_(const std::vector<uint8_t> &uid, uint8_t block, const uint8_t *key);
  bool read_block_(uint8_t block, Response &out);
  bool read_bambu_tag_();

  BambuTagInfo info_;
  std::vector<uint8_t> raw_blocks_;
};

}  // namespace esphome::bambu_tag_reader
