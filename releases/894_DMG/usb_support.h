#pragma once
#include <cstdint>

extern volatile uint16_t buttons;

constexpr uint16_t WRITE_FLASH_KEY_COMBO = (1u<<12)|0xFF;

#ifndef USB_SUPPORT
#define USB_SUPPORT 1
#endif

#if USB_SUPPORT == 1

extern volatile bool HID_REPORT_RECEIVED;
extern volatile uint32_t HID_REPORT_RECEIVED_addr;
extern volatile uint32_t HID_REPORT_RECEIVED_instance;

#include "tusb.h"

/* Peanutgb Joypad buttons */
#define JOYPAD_A            0x01
#define JOYPAD_B            0x02
#define JOYPAD_SELECT       0x04
#define JOYPAD_START        0x08
#define JOYPAD_RIGHT        0x10
#define JOYPAD_LEFT         0x20
#define JOYPAD_UP           0x40
#define JOYPAD_DOWN         0x80

/* Retrobit buttons */
#define RETROBIT_START      0x02 // report[1]
#define RETROBIT_SELECT     0x01
#define RETROBIT_SM_L       0x20
#define RETROBIT_SM_R       0x10
#define RETROBIT_X          0x08 // report[0]
#define RETROBIT_Y          0x01
#define RETROBIT_A          0x04
#define RETROBIT_B          0x02
#define RETROBIT_L          0x10
#define RETROBIT_R          0x20
#define RETROBIT_ZL         0x40
#define RETROBIT_ZR         0x80

inline void DecodeController(const uint8_t* report, uint16_t len) {
    
    if (report == nullptr || len < 8) return;

    buttons = 0xFFFF;

    if (report[0] & (RETROBIT_A | RETROBIT_X))  buttons &= ~JOYPAD_A; // A / X     
    if (report[0] & (RETROBIT_B | RETROBIT_Y))  buttons &= ~JOYPAD_B; // B / Y      
    if (report[1] & RETROBIT_SELECT)            buttons &= ~JOYPAD_SELECT;     
    if (report[1] & RETROBIT_START)             buttons &= ~JOYPAD_START;
    if (report[4] == 0x00)                      buttons &= ~JOYPAD_UP; 
    if (report[4] == 0xFF)                      buttons &= ~JOYPAD_DOWN;
    if (report[3] == 0x00)                      buttons &= ~JOYPAD_LEFT; 
    if (report[3] == 0xFF)                      buttons &= ~JOYPAD_RIGHT;

    if (report[1] == (RETROBIT_SM_L | RETROBIT_SM_R)) buttons = WRITE_FLASH_KEY_COMBO;
}

inline void ProcessKeyboard(hid_keyboard_report_t const *r)
{
	uint16_t key_pressed = 0;

    for (int i = 0; i < 6; i++)
    {
        switch (r->keycode[i])
        {
            case HID_KEY_NONE:          break;
            case HID_KEY_ARROW_UP:		key_pressed |= JOYPAD_UP;     break;
            case HID_KEY_ARROW_DOWN:	key_pressed |= JOYPAD_DOWN;   break;
            case HID_KEY_ARROW_LEFT:  	key_pressed |= JOYPAD_LEFT;   break;
            case HID_KEY_ARROW_RIGHT:	key_pressed |= JOYPAD_RIGHT;  break;
            case HID_KEY_Z:     		key_pressed |= JOYPAD_A;      break;
            case HID_KEY_X:     		key_pressed |= JOYPAD_B;      break;
            case HID_KEY_BACKSPACE: 	key_pressed |= JOYPAD_SELECT; break;
            case HID_KEY_ENTER: 		key_pressed |= JOYPAD_START;  break;
            case HID_KEY_TAB:     		key_pressed |= JOYPAD_SELECT; break;

            case HID_KEY_ESCAPE:        key_pressed = ~WRITE_FLASH_KEY_COMBO; break;

			default: break;
        }
    }
	buttons = ~key_pressed;	
}

#endif
