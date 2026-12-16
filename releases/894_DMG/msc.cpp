#include "pico/stdlib.h"
#include "memory.h"
#include "msc.h"
#include "romsymbols.h"
#include "flash_support.h"
#include "hardware/watchdog.h"
#include <cstring>
#include "pico/platform.h"

void Count(uint32_t value); // defined in main.cpp


/* ===================== IMPLEMENTATION NOTES ======================== */
//
// - set up a virtual msc disk in ram
// - catch msc writes and reads
// - directory and fat table writes are done directly on the ram disk
// - larger store operations are written to flash:
// - every cluster write is stored (comitted) sequentially in a queue
// - disk_map maps the cluster to the sequential position ("spos")
// - if a cluster is re-written, it keeps its position in the queue
// - if a comitted clusted is read, we catch the read and provide it from the queue 
//
// - the sequential queue starts in unused flash (STAGING clusters); however, if the
//   staging area is insufficient we use the cartridge rom area instead, as
//   large writes to the disk are presumable to store a new cartridge rom
//
// - on eject of disk, we re-order flash memory to obtain a valid ram/cart array
//
//   note:
//   disk_map[cluster_i - FIRST_CLUSTER] is the spos of cluster_i
//   disk_map_rev(spos_n) is the reverse: it gives the cluster in queue position spos_n 


// derived constants
constexpr uint32_t CLUSTER_SIZE = SECTORS_PER_CLUSTER * DISK_BLOCK_SIZE;
constexpr uint32_t CLUSTER_COUNT = ((DISK_BLOCK_NUM - FIRST_DATA_LBA) / SECTORS_PER_CLUSTER);
constexpr uint32_t STAGING_CLUSTERS = MAX_STAGING_SIZE / CLUSTER_SIZE;


// static variables
static uint16_t current_position = 1;
static uint32_t current_cluster = 0xFFFF;


// global variable
volatile DiskState disk_state;


// set up buffers - we steal and repurpose the ram buffer, which is 32kb and set up in the global space
//
// first part for the block device
uint8_t (*msc_disk)[DISK_BLOCK_SIZE] = reinterpret_cast<uint8_t (*)[DISK_BLOCK_SIZE]>(ram);
//
// second part for the disk_map
uint16_t* disk_map 	 	= reinterpret_cast<uint16_t*>(&msc_disk[0][0] + 0x1000);
//
// disk buffer to store the current cluster before comitting
uint8_t* disk_4kbuffer	= &msc_disk[0][0] + 0x6000;
//
// additional disk buffer for block swapping in the restore_file function
uint8_t* disk_4kbuffer2	= &msc_disk[0][0] + 0x7000;


// flash addresses, from memory.h and romsymbols.h
const uintptr_t ROM_SPACE = reinterpret_cast<uintptr_t>(rom);
const uintptr_t STAGING_BASE = first_free_sector; 

// map sequential write position (spos) to a flash memory address
uint32_t __in_flash() disk2flash_storage_address(uint32_t position)
{
    // by construction the queue cannot exceed #clusters on the virtual disk
	if (position == 0 || position > CLUSTER_COUNT) return 0; // illegal position
    
    if (position-1 < STAGING_CLUSTERS) {
        return STAGING_BASE + (position-1) * CLUSTER_SIZE;
    } else {
        return ROM_SPACE + (position - 1 - STAGING_CLUSTERS) * CLUSTER_SIZE; 
    }
}


// validity check for cluster against disk geometry
bool __in_flash() invalid(uint32_t cluster) {
    return (cluster < FIRST_CLUSTER) || (cluster >= FIRST_CLUSTER + CLUSTER_COUNT);
}

// check if a cluster is written to the sequential chain and if so return its position
uint16_t __in_flash() get_cluster_position(uint32_t cluster)
{
    if (invalid(cluster)) return 0xFFFF;

    return disk_map[cluster - FIRST_CLUSTER];
}

// map a committed cluster to the sequential queue and increase the spos conunter
bool __in_flash() mark_cluster_written(uint32_t cluster)
{
    if (invalid(cluster)) return false;

    uint32_t index = cluster - FIRST_CLUSTER;

    if (disk_map[index] == 0)
    {
        disk_map[index] = current_position++;
    }

    return true;
}

////////////////////////////////////////////////////////////////////////////////
// file system
//
void __in_flash() init_fat()
{
    // FAT starts at sector 1
    uint8_t *fat = msc_disk[1];

    // Reserved FAT12 entries
    fat[0] = 0xF8;
    fat[1] = 0xFF;
    fat[2] = 0xFF;

    // Allocate clusters 2 through 33 to GBXRAM.SAV
    for (uint16_t cluster = 2; cluster < 33; cluster++)
    {
        uint16_t next = cluster + 1;
        uint16_t index = cluster + cluster / 2;

        if (cluster & 1)
        {
            fat[index] = (fat[index] & 0x0F) | ((next << 4) & 0xF0);
            fat[index + 1] = next >> 4;
        }
        else
        {
            fat[index] = next & 0xFF;
            fat[index + 1] = (fat[index + 1] & 0xF0) | ((next >> 8) & 0x0F);
        }
    }

    // Cluster 33: end of file
    uint16_t cluster = 33;
    uint16_t index = cluster + cluster / 2;

    fat[index] = (fat[index] & 0x0F) | 0xF0;
    fat[index + 1] = 0xFF;
}

void __in_flash() init_root_directory()
{
    uint8_t *root = msc_disk[2];

    memset(root, 0, 2*DISK_BLOCK_SIZE);

    // Volume label
    memcpy(&root[0], "DMG894 V0_0", 11);
    root[11] = 0x08;  // Volume label attribute

    // GBXRAM.SAV directory entry (offset 32)
    uint8_t *entry = &root[32];

    memcpy(entry, "GBXRAM  SAV", 11);
    entry[11] = 0x20;  // Archive attribute

	// Creation date: offset 16–17
	entry[16] = 0x95;
	entry[17] = 0x12;

	// Last modified date: offset 24–25
	entry[24] = 0x95;
	entry[25] = 0x12;

    // Starting cluster = 2
    entry[26] = 0x02;
    entry[27] = 0x00;

    // File size = 128 KiB (131072 bytes)
    entry[28] = 0x00;
    entry[29] = 0x00;
    entry[30] = 0x02;
    entry[31] = 0x00;
}

void __in_flash() init_boot_sector()
{
    uint8_t *boot = msc_disk[0];
    memset(boot, 0, DISK_BLOCK_SIZE);

    const uint8_t header[] = {
        0xEB, 0x3C, 0x90,
        'M','S','D','O','S','5','.','0',
        0x00, 0x02,       // 512 bytes per sector
        0x08,             // 8 sectors per cluster
        0x01, 0x00,       // 1 reserved sector
        0x01,             // 1 FAT
        0x20, 0x00,       // 32 root entries
        0x00, 0x0A,       // 2560 total sectors
        0xF8,             // Media descriptor
        0x01, 0x00,       // 1 sector per FAT
        0x01, 0x00,       // Sectors per track
        0x01, 0x00,       // Heads
        0x00, 0x00, 0x00, 0x00, // Hidden sectors
        0x00, 0x00, 0x00, 0x00, // Large sector count
        0x80,             // Drive number
        0x00,             // Reserved
        0x29,             // Extended boot signature
        0x34, 0x12, 0x00, 0x00, // Volume serial
        'D','M','G','8','9','4',' ',' ',
        'F','A','T','1','2',' ',' ',' '
    };

    memcpy(boot, header, sizeof(header));

    boot[510] = 0x55;
    boot[511] = 0xAA;
}


bool __in_flash() msc_read_disk(uint32_t lba, uint8_t* buffer)
{
    if (lba >= DISK_BLOCK_NUM || buffer == nullptr) return false;

    // handle trailing sectors correctly 
    if (lba >= FIRST_DATA_LBA + CLUSTER_COUNT * SECTORS_PER_CLUSTER) {
        memset(buffer, 0, DISK_BLOCK_SIZE);
        return true;
    }

    // read of Boot sector, FAT and root directory
    if (lba < FIRST_DATA_LBA)
    {
        memcpy(buffer, &msc_disk[lba][0], DISK_BLOCK_SIZE);
        return true;
    }

    uint32_t cluster = FIRST_CLUSTER + (lba - FIRST_DATA_LBA) / SECTORS_PER_CLUSTER;
    uint32_t sector_offset = (lba - FIRST_DATA_LBA) % SECTORS_PER_CLUSTER;
    uint32_t cluster_offset = sector_offset * DISK_BLOCK_SIZE;

    // Read from the current 4 KiB buffer
    if (current_cluster == cluster)
    {
        memcpy(buffer, disk_4kbuffer + cluster_offset, DISK_BLOCK_SIZE);
        return true;
    }

    // Read from flash if this cluster was committed
	uint16_t find_spos = get_cluster_position(cluster);
    if (find_spos) // check if committed and get position
    {
		if (find_spos == 0xFFFF) return false; // catch illegal input

		uint32_t flash_address = disk2flash_storage_address(find_spos) + cluster_offset;
        memcpy(buffer, reinterpret_cast<const void*>(flash_address), DISK_BLOCK_SIZE);

        return true;
    }

    // Otherwise read original data from xram
    uint32_t file_offset = (cluster - FIRST_CLUSTER) * CLUSTER_SIZE + cluster_offset;

    if (file_offset < sizeof(xram))
    {
        memcpy(buffer, &xram[file_offset], DISK_BLOCK_SIZE);
    }
    else
    {
        memset(buffer, 0, DISK_BLOCK_SIZE);
    }
    return true;
}

bool __in_flash() load_cluster(uint32_t cluster)
{
    if (invalid(cluster)) return false;

    uint32_t first_lba = FIRST_DATA_LBA + (cluster - FIRST_CLUSTER) * SECTORS_PER_CLUSTER;

    for (uint32_t i = 0; i < SECTORS_PER_CLUSTER; i++)
    {
        if (!msc_read_disk(first_lba + i, disk_4kbuffer + i * DISK_BLOCK_SIZE))
        {
            return false;
        }
    }

    Count(cluster); // light up leds

    return true;
}

bool __in_flash() commit_cluster(uint32_t cluster)
{
    if (invalid(cluster)) return false;

    if (!get_cluster_position(cluster))
    {
        if (!mark_cluster_written(cluster)) return false;
    }

    uint32_t flash_address = disk2flash_storage_address(get_cluster_position(cluster));

	if (!qspi_write(flash_address, disk_4kbuffer, CLUSTER_SIZE)) return false;

    Count(cluster); // light up leds

    return true;
}


bool __in_flash() msc_write_disk(uint32_t lba, uint32_t offset, const uint8_t* buffer, uint32_t bufsize)
{
    if (lba >= DISK_BLOCK_NUM ||
        buffer == nullptr ||
        offset > DISK_BLOCK_SIZE ||
        bufsize > DISK_BLOCK_SIZE - offset)
        return false;

    // Metadata sectors: boot sector, FAT, root directory
    if (lba < FIRST_DATA_LBA)
    {
        memcpy(
            &msc_disk[lba][offset],
            buffer,
            bufsize
        );
        return true;
    }

	// else
    uint32_t cluster = FIRST_CLUSTER + (lba - FIRST_DATA_LBA) / SECTORS_PER_CLUSTER;

    uint32_t sector_offset = (lba - FIRST_DATA_LBA) % SECTORS_PER_CLUSTER;

    // Switch clusters if necessary
    if (cluster != current_cluster)
    {
        if (current_cluster != 0xFFFF)
        {
            if (!commit_cluster(current_cluster)) return false;
        }

        if (!load_cluster(cluster)) return false;

        current_cluster = cluster;
    }

    // Write requested bytes into the 4 KiB buffer
    memcpy(disk_4kbuffer + sector_offset * DISK_BLOCK_SIZE + offset, buffer, bufsize);

    return true;
}

bool __in_flash() flush_disk()
{
    if (current_cluster != 0xFFFF)
    {
        if (!commit_cluster(current_cluster)) return false;
        current_cluster = 0xFFFF;
    }
    return true;
}


////////////////////////////////////////////////////////////////////////////////
// commit saved file to flash after disk eject
//

uint16_t __in_flash() fat12_get_next(uint16_t cluster)
{
    uint32_t offset = cluster + cluster / 2;
    uint16_t value = msc_disk[1][offset] | (msc_disk[1][offset + 1] << 8);

    if (cluster & 1) value >>= 4; else value &= 0x0FFF;
    
    return value;
}

// do the reverse lookup for disk_map
uint16_t __in_flash() disk_map_rev(uint16_t spos)
{
    for (uint16_t i = 0; i < CLUSTER_COUNT; i++)
    {
        if (disk_map[i] == spos)
            return i;
    }

    return UINT16_MAX;
}

uint8_t* __in_flash() find_modified_file()
{
    for (uint32_t i = 0; i < 32; i++)
    {
        uint8_t* entry = &msc_disk[2 + i / 16][(i % 16) * 32];

        if (entry[0] == 0x00) break; // end of directory
        
        if (entry[0] == 0xE5 ||     // skip deleted files
            entry[0] == '.' ||      // skip hidden files
            entry[11] == 0x0F ||    // skip long file name entries
            (entry[11] & 0x18))     // skip volume labels or directories
            continue;

        uint16_t cluster = entry[26] | (static_cast<uint16_t>(entry[27]) << 8);

        uint32_t file_size =
            entry[28] |
            (static_cast<uint32_t>(entry[29]) << 8) |
            (static_cast<uint32_t>(entry[30]) << 16) |
            (static_cast<uint32_t>(entry[31]) << 24);

        uint32_t cluster_count = (file_size + CLUSTER_SIZE - 1) / CLUSTER_SIZE;

        for (uint32_t c = 0; c < cluster_count; c++)
        {
            if (invalid(cluster)) break;

            if (get_cluster_position(cluster)) return entry; // file modified
            
            if (c + 1 < cluster_count) cluster = fat12_get_next(cluster);
        }
    }

    return nullptr;
}


bool __in_flash() restore_file(uint8_t* entry)
{
    disk_state = DiskState::ERROR_RESTORE;

    if (!entry) return false;

    // lower and uppercase exensions
    char ext0 = entry[8] & ~0x20;
    char ext1 = entry[9] & ~0x20;
    char ext2 = entry[10] & ~0x20;

    bool is_gb = ext0 == 'G' && ext1 == 'B';
	bool is_sav = ext0 == 'S' && ext1 == 'A' && ext2 == 'V';

    if (!is_gb && !is_sav) {  disk_state = DiskState::ERROR_FILENOTFOUND; return false; }

    uint32_t max_size = is_gb ? 1024 * 1024 : 128 * 1024;

    const uint8_t* destination = is_gb ? rom : xram;

    uint32_t file_size =
        entry[28] |
        (static_cast<uint32_t>(entry[29]) << 8) |
        (static_cast<uint32_t>(entry[30]) << 16) |
        (static_cast<uint32_t>(entry[31]) << 24);

    if (file_size > max_size || file_size == 0) return false;

    uint16_t cluster = entry[26] | (static_cast<uint16_t>(entry[27]) << 8);
    uint32_t remaining = file_size;
	uint32_t dest_offset = reinterpret_cast<uintptr_t>(destination) - XIP_BASE;

	// if gb, first walk the FAT chain searching for uncommitted blocks, so we can safely swap
	if (is_gb)
	{
		while (true)
		{
			if (cluster < FIRST_CLUSTER || cluster >= FIRST_CLUSTER + CLUSTER_COUNT) return false;

			// uncommitted cluster?
			if (get_cluster_position(cluster) == 0)
			{
				if (!load_cluster(cluster))   return false;	// load it
				if (!commit_cluster(cluster)) return false; // commit it
			}

			cluster = fat12_get_next(cluster);

			// FAT12 end-of-chain
			if (cluster >= 0xFF8) break;
		}
		
		// reset to initial cluster
		cluster = entry[26] | (static_cast<uint16_t>(entry[27]) << 8);
	}

    for (uint32_t i = 0; i < (max_size/CLUSTER_SIZE) && remaining > 0; i++)
    {
        if (cluster < FIRST_CLUSTER || cluster >= FIRST_CLUSTER + CLUSTER_COUNT)  { disk_state=DiskState::ERROR_ILLEGAL; return false; }

		// cluster i belongs in destination block i
        
        // Read cluster into SRAM staging buffer
        if (!load_cluster(cluster)) { disk_state=DiskState::ERROR_NOTLOAD; return false; }

        Count(is_gb+(i<<1)); // light up leds

		// determine from write position whether a swap is needed:
		// we are writing to gb rom and i < (current_position-1) - STAGING_CLUSTERS;
		uint16_t dest_spos = STAGING_CLUSTERS + 1 + i;
		
		bool swap_needed = false;
		if (is_gb && (dest_spos < current_position)) swap_needed = true;

		// if a swap is needed 
		if (swap_needed) {
			// we need to make sure that cluster is actually in the queue
			uint16_t cluster_spos = get_cluster_position(cluster);
			if (cluster_spos == 0 || cluster_spos == UINT16_MAX) { disk_state=DiskState::ERROR_NOTFOUND; return false; }

			// since we have pre-walked the fat chain, every cluster is committed to flash (somewhere)
			
            // stash the contents of block i
			uint32_t src = XIP_BASE + dest_offset + i * CLUSTER_SIZE;
			memcpy(disk_4kbuffer2, reinterpret_cast<const void*>(src), CLUSTER_SIZE);

			// find out which cluster is stored in block i
			uint16_t stashed_cluster = disk_map_rev(dest_spos);
			if (stashed_cluster == UINT16_MAX) { disk_state=DiskState::ERROR_STASH ; return false; }

			// write it to the spos of cluster i
			uint32_t dst = disk2flash_storage_address(cluster_spos);
			if (dst == 0) { disk_state=DiskState::ERROR_STORAGE ; return false; }

			if (!qspi_write(dst,disk_4kbuffer2,CLUSTER_SIZE)) { disk_state=DiskState::ERROR_QSPI ; return false; }

			// swap them in the map
			disk_map[stashed_cluster] = cluster_spos;
			disk_map[cluster - FIRST_CLUSTER] = dest_spos;
		}
		
        uint32_t bytes_to_write = remaining < CLUSTER_SIZE ? remaining : CLUSTER_SIZE;

        if (bytes_to_write < CLUSTER_SIZE) {
            memset(disk_4kbuffer + bytes_to_write, 0, CLUSTER_SIZE - bytes_to_write);
        }

        if (!qspi_write(XIP_BASE + dest_offset + i * CLUSTER_SIZE, disk_4kbuffer, CLUSTER_SIZE))
            { disk_state=DiskState::ERROR_QSPI2; return false; }

        remaining -= bytes_to_write;

        if (remaining > 0)
        {
            cluster = fat12_get_next(cluster);
        }
    }
    if (remaining == 0) {
        disk_state = is_gb ? DiskState::REBOOT_GB : DiskState::REBOOT_SAV;
    } else {
        disk_state = DiskState::REBOOT_MISSING;
    } 
    return true;
}

////////////////////////////////////////////////////////////////////////////////
// main application interface
//
void __in_flash() msc_setup_disk() {
	memset(msc_disk, 0, 0x8000);
	init_boot_sector();
	init_fat();
	init_root_directory();
}

void __in_flash() msc_reboot_internal(uint32_t report_out) {
    Count(report_out);
    sleep_ms(2500);
	watchdog_reboot(0, 0, 0);
}

void __in_flash() msc_reboot() {

    if (flush_disk()) { 
        uint8_t* file = find_modified_file(); 
        
        if (file != nullptr) {
            restore_file(file);
        } else {
            disk_state = DiskState::EJECT; // nothing seems to have been written  
        }
    } else {
        disk_state = DiskState::ERROR; 
    }

    switch (disk_state) 
    {
        case DiskState::ERROR:			    Count(8+32);  break;
        case DiskState::ERROR_ILLEGAL:      Count(1+32);  break;
        case DiskState::ERROR_NOTLOAD:      Count(2+32);  break;
        case DiskState::ERROR_NOTFOUND:     Count(3+32);  break;
        case DiskState::ERROR_STASH:        Count(4+32);  break;
        case DiskState::ERROR_STORAGE:      Count(5+32);  break;
        case DiskState::ERROR_QSPI:         Count(6+32);  break;
        case DiskState::ERROR_QSPI2:        Count(7+32);  break;
        case DiskState::ERROR_FILENOTFOUND: Count(27);    break; // "?""
        case DiskState::ERROR_RESTORE:      Count(9+32);  break;

        case DiskState::EJECT:              msc_reboot_internal(25); break; // ">"
        case DiskState::REBOOT_GB:          msc_reboot_internal(55); break; // "c"
        case DiskState::REBOOT_SAV:         msc_reboot_internal(23); break; // "r"
        case DiskState::REBOOT_MISSING:     msc_reboot_internal(12); break; // "-"

        default: Count(8+32);  break;
    }

    while(true) {} // never return
}

bool __in_flash() msc_isdirty() {
    return find_modified_file() != nullptr;
}