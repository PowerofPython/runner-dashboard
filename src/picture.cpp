#include "picture.h"

#include <esp_partition.h>
#include <esp_rom_crc.h>

static const uint32_t MAGIC = 0x31434950;  // "PIC1"
static const size_t SECTOR = 4096;         // smallest erasable flash block

struct Header {
  uint32_t magic;
  uint16_t w, h;
  uint32_t crc;
};
static_assert(sizeof(Header) + picture::BYTES <= SECTOR, "picture must fit one flash sector");

static uint8_t pixels[picture::BYTES];
static bool have = false;

static const esp_partition_t* store() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS,
                                  nullptr);
}

void picture::load() {
  have = false;
  const esp_partition_t* p = store();
  Header h;
  if (!p || esp_partition_read(p, 0, &h, sizeof(h)) != ESP_OK) return;
  if (h.magic != MAGIC || h.w != PICTURE_W || h.h != PICTURE_H) return;
  if (esp_partition_read(p, sizeof(h), pixels, BYTES) != ESP_OK) return;
  have = esp_rom_crc32_le(0, pixels, BYTES) == h.crc;
}

const uint8_t* picture::bitmap() { return have ? pixels : nullptr; }

static int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool picture::saveHex(const String& hex) {
  if (hex.length() != BYTES * 2) return false;
  for (size_t i = 0; i < hex.length(); i++) {
    if (hexDigit(hex[i]) < 0) return false;  // check it all before touching the old picture
  }
  if (!remove()) return false;
  for (size_t i = 0; i < BYTES; i++) {
    pixels[i] = hexDigit(hex[2 * i]) << 4 | hexDigit(hex[2 * i + 1]);
  }
  // Header last: a power cut part-way leaves no picture rather than a garbled one.
  const esp_partition_t* p = store();
  Header h = {MAGIC, PICTURE_W, PICTURE_H, esp_rom_crc32_le(0, pixels, BYTES)};
  have = esp_partition_write(p, sizeof(h), pixels, BYTES) == ESP_OK &&
         esp_partition_write(p, 0, &h, sizeof(h)) == ESP_OK;
  return have;
}

bool picture::remove() {
  const esp_partition_t* p = store();
  if (!p || esp_partition_erase_range(p, 0, SECTOR) != ESP_OK) return false;
  have = false;
  return true;
}
