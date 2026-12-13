# 894 DMG
## Run gameboy roms on your workshop computer
This card implements an emulator for the original gameboy (DMG), capable of running ROM images with relatively accurate sound emulation. It is based on the [peanut_gb.h](https://github.com/deltabeard/Peanut-GB) emulator of the CPU and video unit (as developed by deltabeard), combined with the [Blargg](https://slack.net/~ant/libs/audio.html#Gb_Snd_Emu) audio emulator, a cycle-accurate implementation of the audio processing unit ("APU"). 

Features:
 - Can be used to run chiptune software such as LSDJ (works up to the current version v9.4.2) and the Orca port for DMG
 - In general DMG cartridges up to 1MB and with up to 128KB battery RAM should work and run at full speed with 60fps (in my, admittedly limited, testing) 
 - ROMs and battery save RAM are stored on the card, so a card swap is more or less equivalent to a cartridge swap, which is neat!
 - Headless usage possible
 - USB Keyboard and controller support (only the Legacy16 controller for now), for emulating joypad input
 - Outputs the cartridge sound with the possibility of pitch shifting
 - Outputs CV and triggers for sound channels 1 and 2 will allow you to further integrate the emulator with your workshop system.
 - Disk mode for transferring rom and ram images to/from the workshop computer card.

 **A pre-compiled uf2 file can be found in the uf2/ subdirectory.**

## Using a screen
While the emulator can run headless, it's much more useful with a screen attached. I developed a solution to attach a cheap LCD screen to the workshop computer, but it requires a (simple and cheap) 3-IC circuit to drive it. The schematic is in the repo. 

If you run headless, you will still have access to the "start" button from the workshop computer panel (see under interface), so you can use the card e.g. for simple chiptune playback in many cases.

## Getting roms on your card: disk mode
The pre-compiled uf2 card  doesn't come with a ROM image. You will need a rom image with a ".gb" extension.

To enter **disk mode**, connect the workshop computer to a real computer by USB. Reset the workshop computer while holding its toggle switch in the down position. The LEDs will start flashing in a pattern, with each row lighting up in sequence.

The card will appear as a virtual flash drive. You can do one of the following:
* Copy a ".gb" file to the drive to transfer a ROM image
* Copy a ".SAV" file to the drive to transfer a battery RAM image
* Copy the existing ".SAV" file from the drive to your computer to make a copy of the battery RAM image currently stored on the card.

Eject the virtual flash drive to finish the operation! At this point the workshop computer will convert the file saved on the virtual flash drive to an image stored on the card. The lights on the computer will show a flashing pattern; after a little while, the leds will show "c" if the new file is stored as a cartridge ROM, or "r" if it is stored as battery RAM. Next, the workshop computer will reset. 

(Note, if the file written to the virtual flash drive is unrecognised, the leds may show "?" and in some cases it may also be necessary to reset and rewrite the ROM image to the flash drive, as the conversion may have only partially succeeded.)

## Interface
* Audio 1 and 2: emulator audio output L and R
* Big knob: pitch shift audio output
* CV 1 and 2: track the pitch of audio channels 1 and 2
* Small knobs: transpose the CV of audio channels 1 and 2 by -5 to 0 octaves
* Pulse outputs 1 and 2: fire when the APU envelope is triggered 
* Switch down: emulate "start" on the joypad
* Switch middle: emulator outputs all the sound channels
* Switch up: mutes channels 1 and 2, pan channel 3 left and pan channel 4 right.
* (With a keyboard attached) key z = "A", key x = "B", return = "start", backspace = "select", tab = "select". 
* (With a keyboard attached) ESC saves the content of battery RAM to the workshop computer card. The workshop computer SRAM has no battery (obviously), so if you don't do this the emulator's RAM contents will be lost on restart.

## Implementation
This card runs the computer at 192 MHz. ROM images are stored in the QSPI flash. A copy of the battery RAM is also stored in flash and copied to SRAM on startup. The card uses the ComputerCard.h framework by Chris Johnson. Peanut_gb.h (V1.3.0) runs on core 1 and the Blargg sound APU emulation (V0.2.0, includes zombie mode needed for LSDJ) runs on core 0 together with the audio callback. Video output is off-loaded to DMA. Both peanut_gb.h and the Blargg library have been slightly modified for better performance on the workshop computer hardware, I did my best to document the changes.

The cores exchange sound events through a FIFO channel using an exact audio timestamp. This makes the timing of the audio emulation more or less cycle-accurate and allows, for example, sample playback in LSDJ. Nevertheless, some limitations exist. Peanut_gb.h has a clear focus on speed above accuracy, which means audio timing is in some cases not 100% cycle-accurate. I made some experimental modifications in order to improve the accuracy of the cycle count per video frame, which is important for audio timing.

LLM disclaimer: I did not use AI to write any substantive portion of the code I developed for this project (no "vibe-coding"). I do use AI tools to assist me during development, including for debugging and more quickly understand APIs.   

## License
This project is licensed under the GNU General Public License (GPL). Some individual components may be subject to their own licenses. See the LICENSE files in the project root and its subdirectories for details.

## Version and future
- V0.1 - initial version
- V0.2 - backport blargg Gb_Snd_Emu v0.2.0, which implements APU audio quirks needed for recent LSDJ versions

Future work:
- Allow bigger roms on 16MB cards
- Rewrite the display driver to support interlacing, as this will give a little bit more CPU headroom in the emulation (not sure if needed).
- USB video out over WebSerial (maybe)
- I investigated GBC emulation using walnut_gbc.h but it seems not feasible on the RP2040, though I don't fully understand why. The main bottleneck seems to be QSPI flash speed and, the XIP flash cache doesn't appear to help much.
