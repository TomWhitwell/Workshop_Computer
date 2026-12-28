/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2023 rppicomidi
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

#include "tusb_option.h"

#if (TUSB_OPT_HOST_ENABLED)

#include "host/usbh.h"
#include "host/usbh_pvt.h"

#include "usb_midi_host.h"
#include "pico/platform/sections.h"
//--------------------------------------------------------------------+
// MACRO CONSTANT TYPEDEF
//--------------------------------------------------------------------+
/* TinyUSB renamed this in 0.21.0. */
#ifndef USBH_EPSIZE_BULK_MAX
#ifdef TUH_EPSIZE_BULK_MAX
#define USBH_EPSIZE_BULK_MAX TUH_EPSIZE_BULK_MAX
#else
#define USBH_EPSIZE_BULK_MAX 64
#endif
#endif

/* TinyUSB 0.21.0 dropped the item-size argument from tu_fifo_config(). */
#if defined(TUSB_VERSION_NUMBER) && (TUSB_VERSION_NUMBER >= 2100)
#define MIDIH_FIFO_CONFIG(_f, _buf, _depth, _item_size, _overwritable) \
	tu_fifo_config((_f), (_buf), (_depth), (_overwritable))
#else
#define MIDIH_FIFO_CONFIG(_f, _buf, _depth, _item_size, _overwritable) \
	tu_fifo_config((_f), (_buf), (_depth), (_item_size), (_overwritable))
#endif

#ifndef CFG_TUH_MAX_CABLES
#define CFG_TUH_MAX_CABLES 16
#endif

/* MLRws only ever needs one MIDI device (the Launchpad).  Keeping one
 * instance instead of CFG_TUH_DEVICE_MAX saves several KB of RAM. */
#ifndef MIDIH_MAX_DEVICES
#define MIDIH_MAX_DEVICES 1
#endif

/* The Launchpad Mini MK3 exposes a DAW MIDI port and a standard MIDI port.
 * Programmer-mode SysEx only works on the standard port (port 2).  If the
 * descriptor contains a later MIDI interface, skip this one and let the host
 * stack open the later/standard one.  Set to 0 if a device needs the first. */
#ifndef USB_MIDI_HOST_SKIP_FIRST_INTERFACE
#define USB_MIDI_HOST_SKIP_FIRST_INTERFACE 1
#endif
#ifndef CFG_TUH_MIDI_RX_BUFSIZE
#define CFG_TUH_MIDI_RX_BUFSIZE USBH_EPSIZE_BULK_MAX
#endif
#ifndef CFG_TUH_MIDI_TX_BUFSIZE
#define CFG_TUH_MIDI_TX_BUFSIZE USBH_EPSIZE_BULK_MAX
#endif
#ifndef CFG_TUH_MIDI_EP_BUFSIZE
#define CFG_TUH_MIDI_EP_BUFSIZE USBH_EPSIZE_BULK_MAX
#endif

#define MIDI_MAX_DATA_VAL 0x7f
static struct midih_limits_s
{
	size_t midi_rx_buf;
	size_t midi_tx_buf;
	uint8_t max_cables;
} midih_limits = { CFG_TUH_MIDI_RX_BUFSIZE, CFG_TUH_MIDI_TX_BUFSIZE, 2 /* MIDIH_STATIC_CABLES */ };

// This descriptor follows the standard bulk data endpoint descriptor
typedef struct
{
	uint8_t bLength; ///< Size of this descriptor in bytes (4+bNumEmbMIDIJack)
	uint8_t bDescriptorType; ///< Descriptor Type, must be CS_ENDPOINT
	uint8_t bDescriptorSubType; ///< Descriptor SubType, must be MS_GENERAL
	uint8_t bNumEmbMIDIJack;
	; ///< Number of embedded MIDI jacks associated with this endpoint
	uint8_t baAssocJackID[];
	; ///< A list of associated jacks
} midi_cs_desc_endpoint_t;

typedef struct
{
	uint8_t buffer[4];
	uint8_t index;
	uint8_t total;
} midi_stream_t;

typedef struct
{
	uint8_t dev_addr;
	uint8_t itf_num;

	uint8_t ep_in; // IN endpoint address
	uint8_t ep_out; // OUT endpoint address
	uint16_t ep_in_max; // min( midih_limits.midi_rx_buf, wMaxPacketSize of the IN endpoint)
	uint16_t ep_out_max; //  min( midih_limits.midi_tx_buf, wMaxPacketSize of the OUT endpoint)

	uint8_t num_cables_rx; // IN endpoint CS descriptor bNumEmbMIDIJack value
	uint8_t num_cables_tx; // OUT endpoint CS descriptor bNumEmbMIDIJack value

	// For Stream read()/write() API
	// Messages are always 4 bytes long, queue them for reading and writing so the
	// callers can use the Stream interface with single-byte read/write calls.
	midi_stream_t *stream_write;
	midi_stream_t stream_read;

	/*------------- From this point, data is not cleared by bus reset -------------*/
	// Endpoint FIFOs
	tu_fifo_t rx_ff;
	tu_fifo_t tx_ff;


	uint8_t *rx_ff_buf;
	uint8_t *tx_ff_buf;

#if CFG_FIFO_MUTEX
	osal_mutex_def_t rx_ff_mutex;
	osal_mutex_def_t tx_ff_mutex;
#endif

	// Endpoint Transfer buffer
	CFG_TUSB_MEM_ALIGN uint8_t epout_buf[CFG_TUH_MIDI_EP_BUFSIZE];
	CFG_TUSB_MEM_ALIGN uint8_t epin_buf[CFG_TUH_MIDI_EP_BUFSIZE];

	bool configured;
	// Track the transfer result in the xfer_cb function
	// If the result is not XFER_RESULT_SUCCESS, block
	// midih_flush() and do not restart IN polling.
	// The user will need to unplug and re-plug the device
	xfer_result_t last_xfer_result;
#if CFG_MIDI_HOST_DEVSTRINGS
#define MAX_STRING_INDICES 32
	uint8_t all_string_indices[MAX_STRING_INDICES];
	uint8_t num_string_indices;
#define MAX_IN_JACKS 8
#define MAX_OUT_JACKS 8
	struct
	{
		uint8_t jack_id;
		uint8_t jack_type;
		uint8_t string_index;
	} in_jack_info[MAX_IN_JACKS];
	uint8_t next_in_jack;
	struct
	{
		uint8_t jack_id;
		uint8_t jack_type;
		uint8_t num_source_ids;
		uint8_t source_ids[MAX_IN_JACKS / 4];
		uint8_t string_index;
	} out_jack_info[MAX_OUT_JACKS];
	uint8_t next_out_jack;
	uint8_t ep_in_associated_jacks[MAX_OUT_JACKS / 2];
	uint8_t ep_out_associated_jacks[MAX_IN_JACKS / 2];
#endif
} midih_interface_t;

/* The host stack, and so every function here, runs only on core 1, which also
 * does all flash writes. It can execute from flash; RAM is kept for audio. */
#define MIDIH_IN_FLASH __in_flash("midih") __attribute__((noinline))

static midih_interface_t _midi_host[MIDIH_MAX_DEVICES];

/* Fixed buffers instead of malloc(): nothing else on this card allocates, and
 * linking the allocator costs about 4 KB of RAM. */
#ifndef MIDIH_STATIC_CABLES
#define MIDIH_STATIC_CABLES 2
#endif
static uint8_t s_rx_ff_store[MIDIH_MAX_DEVICES][CFG_TUH_MIDI_RX_BUFSIZE];
static uint8_t s_tx_ff_store[MIDIH_MAX_DEVICES][CFG_TUH_MIDI_TX_BUFSIZE];
static midi_stream_t s_stream_store[MIDIH_MAX_DEVICES][MIDIH_STATIC_CABLES];

/* Only claim supported Launchpads (LaunchpadGrid.cpp). A grid that also exposes
 * a MIDI port must be left entirely to the CDC (monome) driver. */
extern bool usb_midi_host_accept_device(uint16_t vid, uint16_t pid);

static midih_interface_t *get_midi_host(uint8_t dev_addr)
{
	TU_VERIFY(dev_addr > 0);
	return &_midi_host[0];
}

/* True if there is a different MIDI Streaming interface between p and end. */
static bool MIDIH_IN_FLASH midih_has_later_midi_streaming(uint8_t const *p, uint8_t const *end,
                                           uint8_t current_itf)
{
	while (p + sizeof(tusb_desc_interface_t) <= end) {
		tusb_desc_interface_t const *itf = (tusb_desc_interface_t const *)p;
		if (itf->bLength < sizeof(tusb_desc_interface_t)) break;
		if (itf->bDescriptorType == TUSB_DESC_INTERFACE &&
		    itf->bInterfaceNumber != current_itf &&
		    itf->bInterfaceClass == TUSB_CLASS_AUDIO &&
		    itf->bInterfaceSubClass == AUDIO_SUBCLASS_MIDI_STREAMING &&
		    itf->bAlternateSetting == 0) {
			return true;
		}
		p += itf->bLength;
	}
	return false;
}

//------------- Internal prototypes -------------//
static uint32_t write_flush(uint8_t dev_addr, midih_interface_t *midi);

//--------------------------------------------------------------------+
// USBH API
//--------------------------------------------------------------------+
void tuh_midih_define_limits(size_t midi_rx_buffer_bytes, size_t midi_tx_buffer_bytes, uint8_t max_cables)
{
	midih_limits.midi_rx_buf = TU_MIN(midi_rx_buffer_bytes, (size_t)CFG_TUH_MIDI_RX_BUFSIZE);
	midih_limits.midi_tx_buf = TU_MIN(midi_tx_buffer_bytes, (size_t)CFG_TUH_MIDI_TX_BUFSIZE);
	midih_limits.max_cables = TU_MIN(max_cables, (uint8_t)MIDIH_STATIC_CABLES);
}

bool MIDIH_IN_FLASH midih_init(void)
{
	tu_memclr(&_midi_host, sizeof(_midi_host));
	// config fifos
	for (int inst = 0; inst < MIDIH_MAX_DEVICES; inst++)
	{
		midih_interface_t *p_midi_host = &_midi_host[inst];
		p_midi_host->rx_ff_buf = s_rx_ff_store[inst];
		p_midi_host->tx_ff_buf = s_tx_ff_store[inst];
		p_midi_host->stream_write = s_stream_store[inst];
		tu_memclr(p_midi_host->stream_write, sizeof(*(p_midi_host->stream_write)) * midih_limits.max_cables);
		MIDIH_FIFO_CONFIG(&p_midi_host->rx_ff, p_midi_host->rx_ff_buf, midih_limits.midi_rx_buf, 1, false); // true, true
		MIDIH_FIFO_CONFIG(&p_midi_host->tx_ff, p_midi_host->tx_ff_buf, midih_limits.midi_tx_buf, 1, false); // OBVS.

#if CFG_FIFO_MUTEX
		tu_fifo_config_mutex(&p_midi_host->rx_ff, NULL, osal_mutex_create(&p_midi_host->rx_ff_mutex));
		tu_fifo_config_mutex(&p_midi_host->tx_ff, osal_mutex_create(&p_midi_host->tx_ff_mutex), NULL);
#endif
	}
	return true;
}

bool MIDIH_IN_FLASH midih_deinit()
{
	return true;
}
bool MIDIH_IN_FLASH midih_xfer_cb(uint8_t dev_addr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	p_midi_host->last_xfer_result = result;
	if (result == XFER_RESULT_FAILED)
	{
		TU_LOG2("MIDIH xfer result failed\r\n");
		return false;
	}
	TU_ASSERT(result == XFER_RESULT_SUCCESS);

	if (ep_addr == p_midi_host->ep_in)
	{
		// receive new data if available
		uint32_t packets_queued = 0;
		if (xferred_bytes)
		{
			// put in the RX FIFO only non-zero MIDI IN 4-byte packets
			uint8_t *buf = p_midi_host->epin_buf;
			uint32_t npackets = xferred_bytes / 4;
			uint32_t packet_num;
			for (packet_num = 0; packet_num < npackets; packet_num++)
			{
				// some devices send back all zero packets even if there is no data ready
				uint32_t packet = (uint32_t)((*buf) << 24) | ((uint32_t)(*(buf + 1)) << 16) | ((uint32_t)(*(buf + 2)) << 8) | ((uint32_t)(*(buf + 3)));
				if (packet != 0)
				{
					tu_fifo_write_n(&p_midi_host->rx_ff, buf, 4);
					++packets_queued;
					TU_LOG3("MIDI RX=%08lx\r\n", packet);
				}
				buf += 4;
			}
			// invoke receive callback if available
			if (tuh_midi_rx_cb && packets_queued)
			{
				tuh_midi_rx_cb(dev_addr, packets_queued);
			}
		}

		TU_LOG2("Requesting poll IN endpoint %d\r\n", p_midi_host->ep_in);
		TU_ASSERT(usbh_edpt_xfer(p_midi_host->dev_addr, p_midi_host->ep_in, p_midi_host->epin_buf, p_midi_host->ep_in_max), 0);
	}
	else if (ep_addr == p_midi_host->ep_out)
	{
		if (0 == write_flush(dev_addr, p_midi_host))
		{
			// If there is no data left, a ZLP should be sent if
			// xferred_bytes is multiple of EP size and not zero
			if (!tu_fifo_count(&p_midi_host->tx_ff) && xferred_bytes && (0 == (xferred_bytes % p_midi_host->ep_out_max)))
			{
				if (usbh_edpt_claim(dev_addr, p_midi_host->ep_out))
				{
					TU_ASSERT(usbh_edpt_xfer(dev_addr, p_midi_host->ep_out, XFER_RESULT_SUCCESS, 0));
				}
			}
		}
		if (tuh_midi_tx_cb)
		{
			tuh_midi_tx_cb(dev_addr);
		}
	}

	return true;
}

void MIDIH_IN_FLASH midih_close(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	if (p_midi_host == NULL)
		return;
	if (p_midi_host->dev_addr != dev_addr)
		return;
	if (tuh_midi_umount_cb)
		tuh_midi_umount_cb(dev_addr, 0);
	tu_fifo_clear(&p_midi_host->rx_ff);
	tu_fifo_clear(&p_midi_host->tx_ff);
	p_midi_host->ep_in = 0;
	p_midi_host->ep_in_max = 0;
	p_midi_host->ep_out = 0;
	p_midi_host->ep_out_max = 0;
	p_midi_host->itf_num = 0;
	p_midi_host->num_cables_rx = 0;
	p_midi_host->num_cables_tx = 0;
	p_midi_host->dev_addr = 255; // invalid
	p_midi_host->configured = false;
	tu_memclr(&p_midi_host->stream_read, sizeof(p_midi_host->stream_read));
	tu_memclr(p_midi_host->stream_write, sizeof(*(p_midi_host->stream_write)) * midih_limits.max_cables);
}

//--------------------------------------------------------------------+
// Enumeration
//--------------------------------------------------------------------+
MIDIH_OPEN_RETURN_TYPE MIDIH_IN_FLASH midih_open(uint8_t rhport, uint8_t dev_addr, tusb_desc_interface_t const *desc_itf, uint16_t max_len)
{
	(void)rhport;

	uint16_t vid = 0, pid = 0;
	TU_VERIFY(tuh_vid_pid_get(dev_addr, &vid, &pid) && usb_midi_host_accept_device(vid, pid), 0);

	uint8_t const *config_end = (uint8_t const *)desc_itf + max_len;
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);

	TU_VERIFY(p_midi_host != NULL);
	/* One MIDI device at a time.  0 = never used, 255 = closed. */
	TU_VERIFY(p_midi_host->dev_addr == 0 || p_midi_host->dev_addr == 255 ||
	          p_midi_host->dev_addr == dev_addr);
	p_midi_host->last_xfer_result = XFER_RESULT_SUCCESS;
#if CFG_MIDI_HOST_DEVSTRINGS
	p_midi_host->num_string_indices = 0;
#endif
	TU_VERIFY(TUSB_CLASS_AUDIO == desc_itf->bInterfaceClass);
	// There can be just a MIDI interface or an audio and a MIDI interface. Only open the MIDI interface
	uint8_t const *p_desc = (uint8_t const *)desc_itf;
	uint16_t len_parsed = 0;
	if (AUDIO_SUBCLASS_CONTROL == desc_itf->bInterfaceSubClass)
	{
#if CFG_MIDI_HOST_DEVSTRINGS
		// Keep track of any string descriptor that might be here
		if (desc_itf->iInterface != 0)
			p_midi_host->all_string_indices[p_midi_host->num_string_indices++] = desc_itf->iInterface;
#endif
		// This driver does not support audio streaming. However, if this is the audio control interface
		// there might be a MIDI interface following it. Search through every descriptor until a MIDI
		// interface is found or the end of the descriptor is found
		while (len_parsed < max_len && (desc_itf->bInterfaceClass != TUSB_CLASS_AUDIO || desc_itf->bInterfaceSubClass != AUDIO_SUBCLASS_MIDI_STREAMING))
		{
			len_parsed += desc_itf->bLength;
			p_desc = tu_desc_next(p_desc);
			desc_itf = (tusb_desc_interface_t const *)p_desc;
		}

		TU_VERIFY(TUSB_CLASS_AUDIO == desc_itf->bInterfaceClass);
	}
	TU_VERIFY(AUDIO_SUBCLASS_MIDI_STREAMING == desc_itf->bInterfaceSubClass);
	len_parsed += desc_itf->bLength;

#if USB_MIDI_HOST_SKIP_FIRST_INTERFACE
	/* A Mini MK3 has a DAW port first and the standard MIDI port second.
	 * Skip the first MIDI interface so Programmer-mode SysEx reaches port 2. */
	uint8_t const *after_current = tu_desc_next((uint8_t const *)desc_itf);
	TU_VERIFY(!midih_has_later_midi_streaming(after_current, config_end,
	                                          desc_itf->bInterfaceNumber), 0);
#endif

#if CFG_MIDI_HOST_DEVSTRINGS
	// Keep track of any string descriptor that might be here
	if (desc_itf->iInterface != 0)
		p_midi_host->all_string_indices[p_midi_host->num_string_indices++] = desc_itf->iInterface;
#endif
	p_desc = tu_desc_next(p_desc);
	TU_LOG1("MIDI opening Interface %u (addr = %u)\r\n", desc_itf->bInterfaceNumber, dev_addr);
	// Find out if getting the MIDI class specific interface header or an endpoint descriptor
	// or a class-specific endpoint descriptor
	// Jack descriptors or element descriptors must follow the cs interface header,
	// but this driver does not support devices that contain element descriptors

	// assume it is an interface header
	midi_desc_header_t const *p_mdh = (midi_desc_header_t const *)p_desc;
	TU_VERIFY((p_mdh->bDescriptorType == TUSB_DESC_CS_INTERFACE && p_mdh->bDescriptorSubType == MIDI_CS_INTERFACE_HEADER) || (p_mdh->bDescriptorType == TUSB_DESC_CS_ENDPOINT && p_mdh->bDescriptorSubType == MIDI_CS_ENDPOINT_GENERAL) || p_mdh->bDescriptorType == TUSB_DESC_ENDPOINT);

	uint8_t prev_ep_addr = 0; // the CS endpoint descriptor is associated with the previous endpoint descrptor
	p_midi_host->itf_num = desc_itf->bInterfaceNumber;
	tusb_desc_endpoint_t const *in_desc = NULL;
	tusb_desc_endpoint_t const *out_desc = NULL;
	while (len_parsed < max_len)
	{
		/* max_len covers the rest of the configuration descriptor, so stop
		 * at the start of the next interface instead of treating it as an
		 * invalid MIDI descriptor. */
		if (p_mdh->bDescriptorType == TUSB_DESC_INTERFACE ||
		    p_mdh->bDescriptorType == TUSB_DESC_INTERFACE_ASSOCIATION)
			break;
		TU_VERIFY((p_mdh->bDescriptorType == TUSB_DESC_CS_INTERFACE) || (p_mdh->bDescriptorType == TUSB_DESC_CS_ENDPOINT && p_mdh->bDescriptorSubType == MIDI_CS_ENDPOINT_GENERAL) || p_mdh->bDescriptorType == TUSB_DESC_ENDPOINT);

		if (p_mdh->bDescriptorType == TUSB_DESC_CS_INTERFACE)
		{
			// The USB host doesn't really need this information unless it uses
			// the string descriptor for a jack or Element

			// assume it is an input jack
			midi_desc_in_jack_t const *p_mdij = (midi_desc_in_jack_t const *)p_desc;
			if (p_mdij->bDescriptorSubType == MIDI_CS_INTERFACE_HEADER)
			{
				TU_LOG2("Found MIDI Interface Header\r\b");
			}
			else if (p_mdij->bDescriptorSubType == MIDI_CS_INTERFACE_IN_JACK)
			{
				// Then it is an in jack.
				TU_LOG2("Found in jack\r\n");
#if CFG_MIDI_HOST_DEVSTRINGS
				if (p_midi_host->next_in_jack < MAX_IN_JACKS)
				{
					p_midi_host->in_jack_info[p_midi_host->next_in_jack].jack_id = p_mdij->bJackID;
					p_midi_host->in_jack_info[p_midi_host->next_in_jack].jack_type = p_mdij->bJackType;
					p_midi_host->in_jack_info[p_midi_host->next_in_jack].string_index = p_mdij->iJack;
					++p_midi_host->next_in_jack;
					// Keep track of any string descriptor that might be here
					if (p_mdij->iJack != 0)
						p_midi_host->all_string_indices[p_midi_host->num_string_indices++] = p_mdij->iJack;
				}
#endif
			}
			else if (p_mdij->bDescriptorSubType == MIDI_CS_INTERFACE_OUT_JACK)
			{
				// then it is an out jack
				TU_LOG2("Found out jack\r\n");
#if CFG_MIDI_HOST_DEVSTRINGS
				if (p_midi_host->next_out_jack < MAX_OUT_JACKS)
				{
					midi_desc_out_jack_t const *p_mdoj = (midi_desc_out_jack_t const *)p_desc;
					p_midi_host->out_jack_info[p_midi_host->next_out_jack].jack_id = p_mdoj->bJackID;
					p_midi_host->out_jack_info[p_midi_host->next_out_jack].jack_type = p_mdoj->bJackType;
					p_midi_host->out_jack_info[p_midi_host->next_out_jack].num_source_ids = p_mdoj->bNrInputPins;
					const struct associated_jack_s
					{
						uint8_t id;
						uint8_t pin;
					} *associated_jack = (const struct associated_jack_s *)(p_desc + 6);
					int jack;
					for (jack = 0; jack < p_mdoj->bNrInputPins; jack++)
					{
						p_midi_host->out_jack_info[p_midi_host->next_out_jack].source_ids[jack] = associated_jack->id;
					}
					p_midi_host->out_jack_info[p_midi_host->next_out_jack].string_index = *(p_desc + 6 + p_mdoj->bNrInputPins * 2);
					++p_midi_host->next_out_jack;
					if (p_mdoj->iJack != 0)
						p_midi_host->all_string_indices[p_midi_host->num_string_indices++] = p_mdoj->iJack;
				}
#endif
			}
			else if (p_mdij->bDescriptorSubType == MIDI_CS_INTERFACE_ELEMENT)
			{
				// the it is an element;
#if CFG_MIDI_HOST_DEVSTRINGS
				TU_LOG1("Found element; strings not supported\r\n");
#else
				TU_LOG2("Found element\r\n");
#endif
			}
			else
			{
				TU_LOG2("Unknown CS Interface sub-type %u\r\n", p_mdij->bDescriptorSubType);
				TU_VERIFY(false); // unknown CS Interface sub-type
			}
			len_parsed += p_mdij->bLength;
		}
		else if (p_mdh->bDescriptorType == TUSB_DESC_CS_ENDPOINT)
		{
			TU_LOG2("found CS_ENDPOINT Descriptor for %02x\r\n", prev_ep_addr);
			TU_VERIFY(prev_ep_addr != 0);
			// parse out the mapping between the device's embedded jacks and the endpoints
			// Each embedded IN jack is assocated with an OUT endpoint
			midi_cs_desc_endpoint_t const *p_csep = (midi_cs_desc_endpoint_t const *)p_mdh;
			if (tu_edpt_dir(prev_ep_addr) == TUSB_DIR_OUT)
			{
				TU_VERIFY(p_midi_host->ep_out == prev_ep_addr);
				TU_VERIFY(p_midi_host->num_cables_tx == 0);
				p_midi_host->num_cables_tx = p_csep->bNumEmbMIDIJack;
#if CFG_MIDI_HOST_DEVSTRINGS
				uint8_t jack;
				uint8_t max_jack = p_midi_host->num_cables_tx;
				if (max_jack > sizeof(p_midi_host->ep_out_associated_jacks))
				{
					max_jack = sizeof(p_midi_host->ep_out_associated_jacks);
				}
				for (jack = 0; jack < max_jack; jack++)
				{
					p_midi_host->ep_out_associated_jacks[jack] = p_csep->baAssocJackID[jack];
				}
#endif
			}
			else
			{
				TU_VERIFY(p_midi_host->ep_in == prev_ep_addr);
				TU_VERIFY(p_midi_host->num_cables_rx == 0);
				p_midi_host->num_cables_rx = p_csep->bNumEmbMIDIJack;
#if CFG_MIDI_HOST_DEVSTRINGS
				uint8_t jack;
				uint8_t max_jack = p_midi_host->num_cables_rx;
				if (max_jack > sizeof(p_midi_host->ep_in_associated_jacks))
				{
					max_jack = sizeof(p_midi_host->ep_in_associated_jacks);
				}
				for (jack = 0; jack < max_jack; jack++)
				{
					p_midi_host->ep_in_associated_jacks[jack] = p_csep->baAssocJackID[jack];
				}
#endif
			}
			len_parsed += p_csep->bLength;
			prev_ep_addr = 0;
		}
		else if (p_mdh->bDescriptorType == TUSB_DESC_ENDPOINT)
		{
			// parse out the bulk endpoint info
			tusb_desc_endpoint_t *p_ep = (tusb_desc_endpoint_t *)p_mdh;
			TU_LOG2("found ENDPOINT Descriptor %02x\r\n", p_ep->bEndpointAddress);
			if (p_ep->wMaxPacketSize > USBH_EPSIZE_BULK_MAX)
			{
				TU_LOG2("ENDPOINT %02x wMaxPacketSize shorted from %u to %u\r\n", p_ep->bEndpointAddress, p_ep->wMaxPacketSize, USBH_EPSIZE_BULK_MAX);
				p_ep->wMaxPacketSize = USBH_EPSIZE_BULK_MAX;
			}
			if (tu_edpt_dir(p_ep->bEndpointAddress) == TUSB_DIR_OUT)
			{
				TU_VERIFY(p_midi_host->ep_out == 0);
				TU_VERIFY(p_midi_host->num_cables_tx == 0);
				p_midi_host->ep_out = p_ep->bEndpointAddress;
				p_midi_host->ep_out_max = p_ep->wMaxPacketSize;
				if (p_midi_host->ep_out_max > midih_limits.midi_tx_buf)
					p_midi_host->ep_out_max = midih_limits.midi_tx_buf;
				prev_ep_addr = p_midi_host->ep_out;
				out_desc = p_ep;
			}
			else
			{
				TU_VERIFY(p_midi_host->ep_in == 0);
				TU_VERIFY(p_midi_host->num_cables_rx == 0);
				p_midi_host->ep_in = p_ep->bEndpointAddress;
				p_midi_host->ep_in_max = p_ep->wMaxPacketSize;
				if (p_midi_host->ep_in_max > midih_limits.midi_rx_buf)
					p_midi_host->ep_in_max = midih_limits.midi_rx_buf;
				prev_ep_addr = p_midi_host->ep_in;
				in_desc = p_ep;
			}
			len_parsed += p_mdh->bLength;
		}
		p_desc = tu_desc_next(p_desc);
		p_mdh = (midi_desc_header_t const *)p_desc;
	}
	TU_VERIFY((p_midi_host->ep_out != 0 && p_midi_host->num_cables_tx != 0) || (p_midi_host->ep_in != 0 && p_midi_host->num_cables_rx != 0));
	TU_LOG1("MIDI descriptor parsed successfully\r\n");
#if CFG_MIDI_HOST_DEVSTRINGS
	// remove duplicate string indices
	for (int idx = 0; idx < p_midi_host->num_string_indices; idx++)
	{
		for (int jdx = idx + 1; jdx < p_midi_host->num_string_indices; jdx++)
		{
			while (jdx < p_midi_host->num_string_indices && p_midi_host->all_string_indices[idx] == p_midi_host->all_string_indices[jdx])
			{
				// delete the duplicate by overwriting it with the last entry and reducing the number of entries by 1
				p_midi_host->all_string_indices[jdx] = p_midi_host->all_string_indices[p_midi_host->num_string_indices - 1];
				--p_midi_host->num_string_indices;
			}
		}
	}
#endif
	if (in_desc)
	{
		TU_ASSERT(tuh_edpt_open(dev_addr, in_desc));
		// Some devices always return exactly the request length so transfers won't complete
		// unless you assume every transfer is the last one.
		// TODO usbh_edpt_force_last_buffer(dev_addr, p_midi_host->ep_in, true);
	}
	if (out_desc)
	{
		TU_ASSERT(tuh_edpt_open(dev_addr, out_desc));
	}
	p_midi_host->dev_addr = dev_addr;

#if defined(TUSB_VERSION_NUMBER) && (TUSB_VERSION_NUMBER >= 2100)
	/* TinyUSB >= 0.21 expects the number of descriptor bytes claimed. */
	return len_parsed;
#else
	return true;
#endif
}

bool MIDIH_IN_FLASH tuh_midi_configured(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	return p_midi_host->configured;
}

bool MIDIH_IN_FLASH midih_set_config(uint8_t dev_addr, uint8_t itf_num)
{
	(void)itf_num;
	TU_LOG2("Set config dev_addr=%u\r\n", dev_addr);
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	p_midi_host->configured = true;

	TU_LOG2("Requesting poll IN endpoint %d\r\n", p_midi_host->ep_in);
	TU_ASSERT(usbh_edpt_xfer(p_midi_host->dev_addr, p_midi_host->ep_in, p_midi_host->epin_buf, p_midi_host->ep_in_max), 0);
	if (tuh_midi_mount_cb)
	{
		tuh_midi_mount_cb(dev_addr, p_midi_host->ep_in, p_midi_host->ep_out, p_midi_host->num_cables_rx, p_midi_host->num_cables_tx);
	}
	usbh_driver_set_config_complete(dev_addr, itf_num);
	return true;
}

//--------------------------------------------------------------------+
// Stream API
//--------------------------------------------------------------------+
static uint32_t MIDIH_IN_FLASH write_flush(uint8_t dev_addr, midih_interface_t *midi)
{
	// No data to send
	if (!tu_fifo_count(&midi->tx_ff)) return 0;
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	if (p_midi_host->last_xfer_result != XFER_RESULT_SUCCESS) return 0;

	// skip if previous transfer not complete
	TU_VERIFY(usbh_edpt_claim(dev_addr, midi->ep_out));

	uint16_t count = tu_fifo_read_n(&midi->tx_ff, midi->epout_buf, midi->ep_out_max);

	if (count)
	{
		TU_ASSERT(usbh_edpt_xfer(dev_addr, midi->ep_out, midi->epout_buf, count), 0);
		return count;
	}
	else
	{
		// Release endpoint since we don't make any transfer
		usbh_edpt_release(dev_addr, midi->ep_out);
		return 0;
	}
}

bool tuh_midi_can_write_stream(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	return (tu_fifo_remaining(&p_midi_host->tx_ff) >= 4);
}

uint16_t MIDIH_IN_FLASH tuh_midi_get_tx_free(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	return p_midi_host ? (uint16_t)tu_fifo_remaining(&p_midi_host->tx_ff) : 0;
}

uint32_t MIDIH_IN_FLASH tuh_midi_stream_write(uint8_t dev_addr, uint8_t cable_num, uint8_t const *buffer, uint32_t bufsize)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	TU_VERIFY(cable_num < p_midi_host->num_cables_tx);
	TU_VERIFY(cable_num < midih_limits.max_cables);
	midi_stream_t *stream = &p_midi_host->stream_write[cable_num];

	uint32_t i = 0;
	uint8_t const CN_ = cable_num << 4;

	while ((i < bufsize) && (tu_fifo_remaining(&p_midi_host->tx_ff) >= 4))
	{
		uint8_t const data = buffer[i];
		i++;

		if (data >= MIDI_STATUS_SYSREAL_TIMING_CLOCK)
		{
			// real-time messages need to be sent right away
			midi_stream_t streamrt;
			streamrt.buffer[0] = CN_ + MIDI_CIN_1BYTE_DATA;
			streamrt.buffer[1] = data;
			streamrt.buffer[2] = 0;
			streamrt.buffer[3] = 0;

			uint16_t const count = tu_fifo_write_n(&p_midi_host->tx_ff, streamrt.buffer, 4);
			// FIFO overflown, since we already check fifo remaining. It is probably race condition
			TU_ASSERT(count == 4, i);
		}
		else if (stream->index == 0)
		{
			//------------- New event packet -------------//

			uint8_t const msg = data >> 4;
			uint8_t const _msg = (stream->buffer[0]) & 0x0F;
			stream->index = 2;
			// stream->buffer[1] = data; //first check if its a running status byte, then update
			stream->total = 4;

			// Check to see if we're still in a SysEx transmit.
			if (_msg == MIDI_CIN_SYSEX_START)
			{
				stream->buffer[1] = data;

				if (data == MIDI_STATUS_SYSEX_END)
				{
					stream->buffer[0] = CN_ + MIDI_CIN_SYSEX_END_1BYTE;
					stream->total = 2;
				}
			}
			else if (msg < 0x8 && _msg >= 0x8 && _msg < 0xF) // Running Status ?
			{
				// stream->buffer[0] leave;
				// stream->buffer[1] leave;
				stream->buffer[2] = data;

				if (_msg < 0xC || _msg == 0xE)
				{
					stream->index = 3;
				}
				else // if (_msg < 0xF)
				{
					stream->index = 3;
					stream->total = 3;
				}
			}
			else if ((msg >= 0x8 && msg <= 0xB) || msg == 0xE)
			{
				// Channel Voice Messages
				stream->buffer[1] = data;
				stream->buffer[0] = CN_ + msg;
			}
			else if (msg == 0xC || msg == 0xD)
			{
				// Channel Voice Messages, two-byte variants (Program Change and Channel Pressure)
				stream->buffer[1] = data;
				stream->buffer[0] = CN_ + msg;
				stream->total = 3;
			}
			else if (msg == 0xf)
			{
				// System message
				stream->buffer[1] = data;

				if (data == MIDI_STATUS_SYSEX_START)
				{
					stream->buffer[0] = CN_ + MIDI_CIN_SYSEX_START;
				}
				else if (data == MIDI_STATUS_SYSCOM_TIME_CODE_QUARTER_FRAME || data == MIDI_STATUS_SYSCOM_SONG_SELECT)
				{
					stream->buffer[0] = CN_ + MIDI_CIN_SYSCOM_2BYTE;
					stream->total = 3;
				}
				else if (data == MIDI_STATUS_SYSCOM_SONG_POSITION_POINTER)
				{
					stream->buffer[0] = CN_ + MIDI_CIN_SYSCOM_3BYTE;
				}
				else // for example, MIDI_STATUS_SYSCOM_TUNE_REQUEST
				{
					stream->buffer[0] = CN_ + MIDI_CIN_1BYTE_DATA;
					stream->total = 2;
				}
			}
			else
			{
				// Pack individual bytes if we don't support packing them into words.
				stream->buffer[1] = data;
				stream->buffer[0] = CN_ + 0xF;
				stream->index = 2;
				stream->total = 2;
			}
		} // End of: if (stream->index == 0)
		else
		{
			//------------- On-going (buffering) packet -------------//

			TU_ASSERT(stream->index < 4, i);
			stream->buffer[stream->index] = data;
			stream->index++;
			// See if this byte ends a SysEx.
			if (stream->buffer[0] == CN_ + MIDI_CIN_SYSEX_START && data == MIDI_STATUS_SYSEX_END)
			{
				stream->buffer[0] = CN_ + MIDI_CIN_SYSEX_START + (stream->index - 1); // END +1/+2/+3 Bytes
				stream->total = stream->index;
			}
		}

		// Send out packet
		if (stream->index >= 2 && stream->index >= stream->total)
		{
			// zeroes unused bytes
			for (uint8_t idx = stream->total; idx < 4; idx++) stream->buffer[idx] = 0;
			TU_LOG3_MEM(stream->buffer, 4, 2);

			uint16_t const count = tu_fifo_write_n(&p_midi_host->tx_ff, stream->buffer, 4);

			stream->index = 0;

			// FIFO overflown, since we already check fifo remaining. It is probably race condition
			TU_ASSERT(count == 4, i);
		}
	}

	return i;
}


bool tuh_midi_packet_write(uint8_t dev_addr, uint8_t const packet[4])
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);

	if (tu_fifo_remaining(&p_midi_host->tx_ff) < 4)
	{
		return false;
	}

	tu_fifo_write_n(&p_midi_host->tx_ff, packet, 4);

	return true;
}

uint32_t MIDIH_IN_FLASH tuh_midi_stream_flush(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);

	uint32_t bytes_flushed = 0;
	if (!usbh_edpt_busy(p_midi_host->dev_addr, p_midi_host->ep_out))
	{
		bytes_flushed = write_flush(dev_addr, p_midi_host);
	}
	return bytes_flushed;
}
//--------------------------------------------------------------------+
// Helper
//--------------------------------------------------------------------+
uint8_t tuh_midih_get_num_tx_cables(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	TU_VERIFY(p_midi_host->ep_out != 0); // returns 0 if fails
	return p_midi_host->num_cables_tx;
}

uint8_t tuh_midih_get_num_rx_cables(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	TU_VERIFY(p_midi_host->ep_in != 0); // returns 0 if fails
	return p_midi_host->num_cables_rx;
}

bool MIDIH_IN_FLASH tuh_midi_packet_read(uint8_t dev_addr, uint8_t packet[4])
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	TU_VERIFY(tu_fifo_count(&p_midi_host->rx_ff) >= 4);
	return tu_fifo_read_n(&p_midi_host->rx_ff, packet, 4) == 4;
}

uint32_t tuh_midi_stream_read(uint8_t dev_addr, uint8_t *p_cable_num, uint8_t *p_buffer, uint16_t bufsize)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	uint32_t bytes_buffered = 0;
	TU_ASSERT(p_cable_num);
	TU_ASSERT(p_buffer);
	TU_ASSERT(bufsize);
	uint8_t one_byte;
	if (!tu_fifo_peek(&p_midi_host->rx_ff, &one_byte))
	{
		return 0;
	}
	*p_cable_num = (one_byte >> 4) & 0xf;
	uint32_t nread = tu_fifo_read_n(&p_midi_host->rx_ff, p_midi_host->stream_read.buffer, 4);
	static uint16_t cable_sysex_in_progress; // bit i is set if received MIDI_STATUS_SYSEX_START but not MIDI_STATUS_SYSEX_END
	while (nread == 4 && bytes_buffered < bufsize)
	{
		*p_cable_num = (p_midi_host->stream_read.buffer[0] >> 4) & 0x0f;
		uint8_t bytes_to_add_to_stream = 0;
		if (*p_cable_num < p_midi_host->num_cables_rx)
		{
			// ignore the CIN field; too many devices out there encode this wrong
			uint8_t status = p_midi_host->stream_read.buffer[1];
			uint16_t cable_mask = (uint16_t)(1 << *p_cable_num);
			if (status <= MIDI_MAX_DATA_VAL || status == MIDI_STATUS_SYSEX_START)
			{
				if (status == MIDI_STATUS_SYSEX_START)
				{
					cable_sysex_in_progress |= cable_mask;
				}
				// only add the packet if a sysex message is in progress
				if (cable_sysex_in_progress & cable_mask)
				{
					++bytes_to_add_to_stream;
					uint8_t idx;
					for (idx = 2; idx < 4; idx++)
					{
						if (p_midi_host->stream_read.buffer[idx] <= MIDI_MAX_DATA_VAL)
						{
							++bytes_to_add_to_stream;
						}
						else if (p_midi_host->stream_read.buffer[idx] == MIDI_STATUS_SYSEX_END)
						{
							++bytes_to_add_to_stream;
							cable_sysex_in_progress &= (uint16_t)~cable_mask;
							idx = 4; // force the loop to exit; I hate break statements in loops
						}
					}
				}
			}
			else if (status < MIDI_STATUS_SYSEX_START)
			{
				// then it is a channel message either three bytes or two
				uint8_t fake_cin = (status & 0xf0) >> 4;
				switch (fake_cin)
				{
				case MIDI_CIN_NOTE_OFF:
				case MIDI_CIN_NOTE_ON:
				case MIDI_CIN_POLY_KEYPRESS:
				case MIDI_CIN_CONTROL_CHANGE:
				case MIDI_CIN_PITCH_BEND_CHANGE:
					bytes_to_add_to_stream = 3;
					break;
				case MIDI_CIN_PROGRAM_CHANGE:
				case MIDI_CIN_CHANNEL_PRESSURE:
					bytes_to_add_to_stream = 2;
					break;
				default:
					break; // Should not get this
				}
				cable_sysex_in_progress &= (uint16_t)~cable_mask;
			}
			else if (status < MIDI_STATUS_SYSREAL_TIMING_CLOCK)
			{
				switch (status)
				{
				case MIDI_STATUS_SYSCOM_TIME_CODE_QUARTER_FRAME:
				case MIDI_STATUS_SYSCOM_SONG_SELECT:
					bytes_to_add_to_stream = 2;
					break;
				case MIDI_STATUS_SYSCOM_SONG_POSITION_POINTER:
					bytes_to_add_to_stream = 3;
					break;
				case MIDI_STATUS_SYSCOM_TUNE_REQUEST:
				case MIDI_STATUS_SYSEX_END:
					bytes_to_add_to_stream = 1;
					break;
				default:
					break;
					cable_sysex_in_progress &= (uint16_t)~cable_mask;
				}
			}
			else
			{
				// Real-time message: can be inserted into a sysex message,
				// so do don't clear cable_sysex_in_progress bit
				bytes_to_add_to_stream = 1;
			}
		}
		uint8_t idx;
		for (idx = 1; idx <= bytes_to_add_to_stream; idx++)
		{
			*p_buffer++ = p_midi_host->stream_read.buffer[idx];
		}
		bytes_buffered += bytes_to_add_to_stream;
		nread = 0;
		if (tu_fifo_peek(&p_midi_host->rx_ff, &one_byte))
		{
			uint8_t new_cable = (one_byte >> 4) & 0xf;
			if (new_cable == *p_cable_num)
			{
				// still on the same cable. Continue reading the stream
				nread = tu_fifo_read_n(&p_midi_host->rx_ff, p_midi_host->stream_read.buffer, 4);
			}
		}
	}

	return bytes_buffered;
}

uint8_t tuh_midi_get_num_rx_cables(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	uint8_t num_cables = 0;
	if (p_midi_host)
	{
		num_cables = p_midi_host->num_cables_rx;
	}
	return num_cables;
}

uint8_t tuh_midi_get_num_tx_cables(uint8_t dev_addr)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	uint8_t num_cables = 0;
	if (p_midi_host)
	{
		num_cables = p_midi_host->num_cables_tx;
	}
	return num_cables;
}

#if CFG_MIDI_HOST_DEVSTRINGS
static uint8_t find_string_index(midih_interface_t *ptr, uint8_t jack_id)
{
	uint8_t index = 0;
	uint8_t assoc;
	for (assoc = 0; index == 0 && assoc < ptr->next_in_jack; assoc++)
	{
		if (jack_id == ptr->in_jack_info[assoc].jack_id)
		{
			index = ptr->in_jack_info[assoc].string_index;
		}
	}
	for (assoc = 0; index == 0 && assoc < ptr->next_out_jack; assoc++)
	{
		if (jack_id == ptr->out_jack_info[assoc].jack_id)
		{
			index = ptr->out_jack_info[assoc].string_index;
		}
	}
	return index;
}
#endif

#if CFG_MIDI_HOST_DEVSTRINGS
uint8_t tuh_midi_get_rx_cable_istrings(uint8_t dev_addr, uint8_t *istrings, uint8_t max_istrings)
{
	uint8_t nstrings = 0;
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	nstrings = p_midi_host->num_cables_rx;
	if (nstrings > max_istrings)
	{
		nstrings = max_istrings;
	}
	uint8_t jack;
	for (jack = 0; jack < nstrings; jack++)
	{
		uint8_t jack_id = p_midi_host->ep_in_associated_jacks[jack];
		istrings[jack] = find_string_index(p_midi_host, jack_id);
	}
	return nstrings;
}

uint8_t tuh_midi_get_tx_cable_istrings(uint8_t dev_addr, uint8_t *istrings, uint8_t max_istrings)
{
	uint8_t nstrings = 0;
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	nstrings = p_midi_host->num_cables_tx;
	if (nstrings > max_istrings)
	{
		nstrings = max_istrings;
	}
	uint8_t jack;
	for (jack = 0; jack < nstrings; jack++)
	{
		uint8_t jack_id = p_midi_host->ep_out_associated_jacks[jack];
		istrings[jack] = find_string_index(p_midi_host, jack_id);
	}
	return nstrings;
}

uint8_t tuh_midi_get_all_istrings(uint8_t dev_addr, const uint8_t **istrings)
{
	midih_interface_t *p_midi_host = get_midi_host(dev_addr);
	TU_VERIFY(p_midi_host != NULL);
	uint8_t nstrings = p_midi_host->num_string_indices;
	if (nstrings)
		*istrings = p_midi_host->all_string_indices;
	return nstrings;
}
#endif
#endif
