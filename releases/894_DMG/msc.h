/* =============================== */
//
//    MSC disk implementation
//
/* =============================== */

#pragma once
#include <cstdint>

// disk geometry: 2560*512 = 1310720 bytes (1.25 MB);
// ensure clusters of 4096 bytes for flash compatibility
inline constexpr uint32_t DISK_BLOCK_SIZE = 512;
inline constexpr uint32_t DISK_BLOCK_NUM = 2560;
inline constexpr uint32_t SECTORS_PER_CLUSTER = 8;
inline constexpr uint32_t FIRST_CLUSTER = 2;
inline constexpr uint32_t FIRST_DATA_LBA = 4;

// for a 2MB workshop computer card, there is enough room in flash for a 768MB staging buffer
constexpr uint32_t MAX_STAGING_SIZE = 768*1024;

// Main application inferface
void msc_setup_disk();
void msc_reboot();
bool msc_isdirty();

// Interface for the tinyusb callbacks
bool msc_read_disk(uint32_t lba, uint8_t* buffer);
bool msc_write_disk(uint32_t lba, uint32_t offset, const uint8_t* buffer, uint32_t bufsize);
               
// disk status accessible for main.cpp
enum DiskState : uint32_t {
    START,
    EJECT,
    ERROR,
    REBOOT_MISSING,
    REBOOT_GB,
    REBOOT_SAV,
    ERROR_ILLEGAL,
    ERROR_NOTLOAD,
    ERROR_NOTFOUND,
    ERROR_STASH,
    ERROR_STORAGE,
    ERROR_QSPI,
    ERROR_QSPI2,
    ERROR_FILENOTFOUND,
    ERROR_RESTORE    
};
extern volatile DiskState disk_state;