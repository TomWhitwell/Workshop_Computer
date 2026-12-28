#pragma once

#include <cstdint>

// Persisted Plates settings, stored in the last flash sector of the 2 MB
// program-card image.
struct __attribute__((packed)) PlatesSettings
{
	uint32_t magic;
	uint16_t version;
	uint8_t root_note;  // MIDI note 0..127
	uint8_t model;      // 0..5
	int32_t fine_q16;   // semitones, Q16
	uint8_t decay_shift;
	uint8_t reserved[3];
	uint16_t crc;
};

class SettingsStore
{
public:
	bool Load(PlatesSettings& settings) const;
	bool Save(const PlatesSettings& settings) const;

private:
	static uint16_t Crc16(const uint8_t* data, uint32_t length);
};
