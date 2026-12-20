#include "usb_support.h"
#include "msc.h"
#include <algorithm>

volatile uint16_t buttons = 0xFF;

#if USB_SUPPORT == 1

// Parsed report descriptor info for generic (non-boot-protocol) HID devices
#define MAX_REPORT 4

static struct
{
	uint8_t report_count;
	tuh_hid_report_info_t report_info[MAX_REPORT];
} hid_info[CFG_TUH_HID];

static bool KeyInReport(hid_keyboard_report_t const *r, uint8_t kc)
	{
		for (int i = 0; i < 6; i++) // up to six keys in a HID keyboard report
			if (r->keycode[i] == kc) return true;
		return false;
	}

static void ResetKeyboard()
{
	buttons = 0xFF;
}

////////////////////////////////////////////////////////////////////////////////
// TinyUSB host HID callbacks

__attribute__((used)) extern "C" void tuh_mount_cb(uint8_t dev_addr)
{
} 

// Callback when a HID device is mounted
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len)
{
	if (!tuh_hid_receive_report(dev_addr, instance))
		return; // failed to queue receive; device will not send reports
}


// Callback when a HID device is unmounted
void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
	uint8_t proto = tuh_hid_interface_protocol(dev_addr, instance);
	if (proto == HID_ITF_PROTOCOL_KEYBOARD)
	{
		ResetKeyboard();
	}
	hid_info[instance] = {};
}


// Callback when HID report received -


void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len)
{
	uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
	if (itf_protocol == HID_ITF_PROTOCOL_KEYBOARD)
	{
		ProcessKeyboard((hid_keyboard_report_t const *)report);
	}
	else 
	{ 
		DecodeController(report, len);
	}

	if (!tuh_hid_receive_report(dev_addr, instance))
	{
		return; // failed to re-queue; polling stops until device is re-mounted
	}
}



////////////////////////////////////////////////////////////////////////////////


#endif


////////////////////////////////////////////////////////////////////////////////
// TinyUSB MSC callbacks

#if USB_SUPPORT == 1

extern "C" {

bool tud_msc_test_unit_ready_cb(uint8_t lun)
{
    (void)lun;
    return true;
}

void tud_msc_capacity_cb(
    uint8_t lun,
    uint32_t *block_count,
    uint16_t *block_size)
{
    (void)lun;

    *block_count = DISK_BLOCK_NUM;
    *block_size = static_cast<uint16_t>(DISK_BLOCK_SIZE);
}

int32_t tud_msc_read10_cb(
    uint8_t lun,
    uint32_t lba,
    uint32_t offset,
    void* buffer,
    uint32_t bufsize)
{
    (void)lun;

	if (bufsize > 0 && buffer == nullptr) return -1;

    if (lba >= DISK_BLOCK_NUM ||
        offset > DISK_BLOCK_SIZE ||
        bufsize > DISK_BLOCK_SIZE - offset)
        return -1;

    uint8_t sector[DISK_BLOCK_SIZE];

    if (!msc_read_disk(lba, sector))
        return -1;

    memcpy(buffer, sector + offset, bufsize);

    return static_cast<int32_t>(bufsize);
}

bool tud_msc_is_writable_cb(uint8_t lun)
{
    (void)lun;
    return true;
}

int32_t tud_msc_write10_cb(
    uint8_t lun,
    uint32_t lba,
    uint32_t offset,
    uint8_t* buffer,
    uint32_t bufsize)
{
    (void)lun;

    if (buffer == nullptr ||
        lba >= DISK_BLOCK_NUM ||
        offset > DISK_BLOCK_SIZE ||
        bufsize > DISK_BLOCK_SIZE - offset)
        return -1;

    if (!msc_write_disk(lba, offset, buffer, bufsize))
        return -1;

    return static_cast<int32_t>(bufsize);
}

int32_t tud_msc_scsi_cb(
    uint8_t lun,
    uint8_t const scsi_cmd[16],
    void* buffer,
    uint16_t bufsize)
{
    (void)lun;
    (void)scsi_cmd;
    (void)buffer;
    (void)bufsize;

    return -1; // Unsupported SCSI command
}

void tud_msc_inquiry_cb(
    uint8_t lun,
    uint8_t vendor_id[8],
    uint8_t product_id[16],
    uint8_t product_rev[4])
{
    (void)lun;

    memcpy(vendor_id, "MYDEVICE", 8);
    memcpy(product_id, "USB STORAGE     ", 16);
    memcpy(product_rev, "1.0 ", 4);
}


bool tud_msc_start_stop_cb(
    uint8_t lun,
    uint8_t power_condition,
    bool start,
    bool load_eject)
{
    (void)lun;
    (void)power_condition;

    if (load_eject && !start)
    {
		disk_state = DiskState::EJECT;	
    }

    return true;
}

////////////////////////////////////////////////////////////////////////////////
//// descriptors for device mode:

tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = 0xCafe,
    .idProduct          = 0x4001,
    .bcdDevice          = 0x0100,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01
};

uint8_t const * tud_descriptor_device_cb(void)
{
    return (uint8_t const *)&desc_device;
}

// Configuration descriptor
enum
{
    ITF_NUM_MSC = 0,
    ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)

uint8_t const desc_configuration[] =
{
    TUD_CONFIG_DESCRIPTOR(
        1,                  // Configuration number
        ITF_NUM_TOTAL,      // Number of interfaces
        0,                  // Configuration string
        CONFIG_TOTAL_LEN,
        TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP,
        100                 // Max power: 200 mA
    ),

    TUD_MSC_DESCRIPTOR(
        ITF_NUM_MSC,
        0,                  // Interface string
        0x01,               // Endpoint OUT
        0x81,               // Endpoint IN
        64                  // Full-Speed bulk packet size
    )
};

uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return desc_configuration;
}

// String descriptors
char const *string_desc_arr[] =
{
    (const char[]){0x09, 0x04},  // English (United States)
    "My Company",
    "RP2040 USB Storage",
    "123456",
    "Mass Storage"
};

static uint16_t desc_string[32];

uint16_t const * tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;

    uint8_t chr_count;

    if (index == 0)
    {
        desc_string[1] = 0x0409;
        chr_count = 1;
    }
    else
    {
        if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0]))
            return NULL;

        const char *str = string_desc_arr[index];
        chr_count = strlen(str);

        if (chr_count > 31)
            chr_count = 31;

        for (uint8_t i = 0; i < chr_count; i++)
            desc_string[1 + i] = str[i];
    }

    desc_string[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);

    return desc_string;
}

} // end extern C

////////////////////////////////////////////////////////////////////////////////

#endif
