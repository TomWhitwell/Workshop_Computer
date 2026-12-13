#include "settings.h"

#include <cstring>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace
{

constexpr uint32_t kMagic = 0x504C4154u; // "PLAT"
constexpr uint16_t kVersion = 1;
constexpr uint32_t kOffset =
	PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE;

} // namespace

uint16_t SettingsStore::Crc16(const uint8_t* data, uint32_t length)
{
	uint16_t crc = 0xFFFF;
	for (uint32_t i = 0; i < length; ++i)
	{
		crc ^= static_cast<uint16_t>(data[i]) << 8;
		for (int bit = 0; bit < 8; ++bit)
		{
			if (crc & 0x8000)
			{
				crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
			}
			else
			{
				crc = static_cast<uint16_t>(crc << 1);
			}
		}
	}
	return crc;
}

bool SettingsStore::Load(PlatesSettings& settings) const
{
	const auto* stored = reinterpret_cast<const PlatesSettings*>(
		XIP_BASE + kOffset);

	if (stored->magic != kMagic || stored->version != kVersion)
	{
		return false;
	}

	const uint16_t crc = Crc16(
		reinterpret_cast<const uint8_t*>(stored),
		sizeof(PlatesSettings) - sizeof(uint16_t));
	if (crc != stored->crc)
	{
		return false;
	}

	if (stored->root_note > 127 || stored->model > 5 ||
	    stored->decay_shift > 18 ||
	    stored->fine_q16 < -32768 || stored->fine_q16 > 32767)
	{
		return false;
	}

	settings = *stored;
	return true;
}

bool SettingsStore::Save(const PlatesSettings& settings) const
{
	PlatesSettings out = settings;
	out.magic = kMagic;
	out.version = kVersion;
	out.crc = Crc16(reinterpret_cast<const uint8_t*>(&out),
	                sizeof(PlatesSettings) - sizeof(uint16_t));

	uint8_t page[FLASH_PAGE_SIZE] = {};
	memcpy(page, &out, sizeof(out));

	const uint32_t irq = save_and_disable_interrupts();
	flash_range_erase(kOffset, FLASH_SECTOR_SIZE);
	flash_range_program(kOffset, page, FLASH_PAGE_SIZE);
	restore_interrupts(irq);
	return true;
}
