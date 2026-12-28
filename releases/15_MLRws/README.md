# MLRws

![title pic](docs/images/title.jpg)

MLRws is a remix of the classic MLR [grid](https://monome.org/docs/grid/)-based performance-oriented sample-cutting instrument originally developed by [tehn](https://nnnnnnnn.co) at monome as a Max MSP patch and subsequently ported to [norns](https://github.com/tehn/mlr). MLR has had many generations and was one of the original instruments implemented for the grid interface, as evidenced by this great video of tehn [performing on a grid prototype in 2007](https://hyper8.monome.org/tehn-with-monome-prototype/). In a way that is relatively unique to electronic instruments, MLR also has several virtuoso instrumentalists who have spent years learning its ins and outs such as [Daedelus who you can see absolutely shredding in this KEXP video](https://www.youtube.com/watch?v=Z_zIvFYQWig)

MLRws is my own six-track, grid-optional spin on MLR that works within the constraints of the Workshop Computer and also gave me an oppotunity to demonstrate a few things that I hadn't tried yet on the Computer and provide example code for these things, namely:

If you do not have a monome grid, a **Novation Launchpad Mini MK3** plugged into the front USB-C works directly. It gets the compact 8x8 layout, with dedicated CUT, TRACK and RECALLS pages and colour-coded controls. No norns or gridproxy is needed.

- Sample storage, recording, and playback using the on-card flash. This allows busting out of those goldfish-style time limits.

- [ADPCM](https://en.wikipedia.org/wiki/Adaptive_differential_pulse-code_modulation-based) audio encoding, further reducing the number of bits needed to store a sample of audio (technically MLRws stores 4-bits per sample). This is the same tech that Brian Dorsey's excellent [Backyard Rain](https://github.com/TomWhitwell/Workshop_Computer/tree/main/releases/42_backyard_rain) card uses for playback. I also noticed working on this project that ADPCM has additional compression, saturation, and noise-removal characteristics that I kind of love the sound of.

- USB Serial host-mode communication with a monome or DIY grid device via the monome mext [serial protocol](https://monome.org/docs/serialosc/serial.txt). You plug a grid right into the front of the computer. I'm hoping that the code for this problems can be leveraged to create more cards that have grid interfaces. [There is a detailed monome device protocol api doc here for those interested](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/grid-api.md)

## What's new in 1.3.2

- **Older scenes load safely again.** The scene loader now advances past the saved pattern/recall event count even when it is larger than the current 56-event capacity, so scenes saved by earlier firmware with longer patterns load their recalls, groups, gate modes, pan, filter and CV settings correctly. Long patterns are truncated to 56 events.
- The monome event queue is back to its original 128 entries.
- The Launchpad Mini MK3 path is unchanged from 1.3.1.

## What's new in 1.3.1

- **Fixes Launchpad Mini MK3 detection.** The Mini MK3 exposes both a DAW MIDI interface and a standard MIDI interface; the host driver now stops parsing at the start of the next interface instead of failing, and targets the standard MIDI port used by Programmer mode. The LED grid should now appear instead of the Launchpad's built-in Drums/Keys/User modes.
- The firmware reserve and pattern-event limit were trimmed slightly to make room for the larger USB descriptor buffer.

## What's new in 1.3.0

- **Novation Launchpad Mini MK3 support (USB host).** Plug a Launchpad Mini MK3 straight into the front USB-C port. MLRws detects it, puts it into Programmer mode, and drives it over USB MIDI. No norns or gridproxy in between.
- The Launchpad uses the same compact **8x8** layout as an 8x8 grid: the top pad row holds REC/CUT/patterns/ALT, the middle six rows are the tracks, and the bottom row is master volume. The Launchpad's top row of round buttons mirrors the top pad row, and its right-hand column mirrors the volume row.
- The 16-wide-only extras (recalls, pan edit, per-track input selection, filter keys and the tall-grid keyboard) are not available in the 8x8 layout. Pan and filter can still be set in the sample manager.
- The front USB port now supports one device directly. **USB hubs are no longer supported** on that port; plug the grid or Launchpad straight in.

## What's new in 1.2.2

- 40h grids (such as the 2007 40h kits) now work. They are identified on the first key press.
- On grids without variable brightness (40h and series), the master volume row and the REC page mixer now light their full length instead of losing the quiet end.

Thanks to **@jonnymarvellous** for both of these.

## What's new in 1.2.1

- Tracks are stored at 24 kHz, which doubles the maximum time per track. The first time you boot 1.2.1, samples from earlier versions are converted automatically (the LEDs show progress). This is one-way, so don't go back to 1.1.x afterwards or your samples will play at the wrong speed.
- Settings save themselves to the card a few seconds after you change them.
- Fixes for 2021-era grids.
- Per-track pan. Hold both arm keys on a REC page row to place a track anywhere between Audio Out 1 and 2, or tap the other side's arm key to hop a hard-panned track across. Pan moves glide.
- Per-track low-pass filter, a 4-pole ladder in the Moog style. Hold a track's reverse key and use the mixer keys to pick the cutoff. It glides too, and you can hold several rows at once.
- CV In 1 offsets pan and CV In 2 sets the filter cutoff (or rotates the whole recording, if you prefer). Each one can follow the last track you touched or any set of tracks you choose.
- Gridless mode plays every track with the pan and filter you last set on the grid.
- The sample manager gets pan and filter controls, previews them, and has a new settings box for the CV inputs.

Everything is in the [grid docs](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/grid.md) and [sample manager docs](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/sample-manager.md).

## Sample manager web app

You are going to need source materials on your MLRws travels. It is totally possible to record your own sounds via the audio input(s) on the module but you may also want to upload samples from your (non-workshop) computer. For this there is a basic [web app you can find right here](https://dessertplanet.github.io/MLRws-web/).

The web app automatically encodes your audio to the right format for MLRws, and there is a variable resampling/recording speed (equivalent to recording in grid mode at slower-than-1x) allowing you to trade fidelity for more maximum sample time per track: from 26.3 s per track at 1x up to 105.1 s at 0.25x.

Via the grid it is possible to record at faster than 1x but **you will encounter potentially interesting weirdness**- only recommended if you like strange digital noise. The resampling trips over itself and encodes who-knows-what.

[Detailed sample manager docs are here](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/sample-manager.md)

## Modes

MLRws has several modes of operation that are all determined by what is connected to the computer when it powers up. Each one has a subtly different startup LED animation so that you can tell what mode you're in.

Note that MLRws does NOT use [iii](https://monome.org/docs/iii), and any grid device should work. If you find your device does not work then please file a GitHub issue!

### Grid mode (USB host)

![grid_host_mov](docs/images/Grid_host.mov)

[Detailed grid docs are here](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/grid.md)

The primary mode of MLRws is USB host with a grid device connected. This mode will be on you power-on the Workshop Computer (and/or system) with a grid plugged directly into the Computer via the USB-C port. Depending on your grid version you may need a specialized cable for this- older FTDI grids with USB Mini ports were tested using [this cable](https://www.amazon.com/dp/B00UUBS0SS?ref=ppx_pop_mob_ap_share) from amazon.

Note that the Workshop Computer determines whether it is in USB Host or USB Device mode when the module powers-on. so you may need to power-cycle your system to get into USB Host mode so that Computer can communicate with your grid.

### Launchpad Mini MK3 (USB host)

A Novation Launchpad Mini MK3 plugged directly into the front USB-C port works without a monome grid, norns, or gridproxy. MLRws switches it to Programmer mode and uses the compact 8x8 layout described in the [Launchpad 8x8 guide](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/launchpad-8x8.md). The top row selects the TRACK, CUT and RECALLS pages; TRACK edits one selected track at a time with that track's own scrub strip on the bottom row, and RECALLS holds the four recall slots plus a live six-track overview. The Launchpad's top-row buttons mirror the grid header, its right-hand column is a dedicated master-volume fader on every page, and the controls are colour-coded by task.

As with a grid, the Computer chooses USB host mode at power-on, so plug the Launchpad in and power-cycle (or press Reset on the Computer) if it does not appear.

### Grid mode (USB device)

![grid_device_mov](docs/images/Grid_device.mov)

In order to support the broadest-possible range of grid devices, MLRws has a Grid-interaction mode that uses exactly the same protocol as the host-mode but allows a different usb host. The primary use case for this would be using a norns device as a host running the midigrid mod that allows you to use alternative grid controllers. To do this you will also need my purpose-built [gridproxy](https://github.com/dessertplanet/gridproxy) mod, that passes grid device traffic over to the Workshop Computer. install the mod from maiden with `;install https://github.com/dessertplanet/gridproxy` and then restart norns.

Once you have your devices communicating, everything else is identical to the USB host grid mode. [The detailed grid doc applies here too.](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/grid.md)

### Gridless mode (no USB device required)

![gridless_mov](docs/images/Gridless.mov)

I wanted to make MLRws fun even for folks who don't have a grid- and also thought it would be interesting to design an interface for 6 tracks of audio using only the things on the Computer panel. For this I consulted the discord community and some very wild ideas came in! Where this mode landed is something like if a minimal MTM Radio Music (thanks Tom!) and a Make Noise RxMx had a baby. It's weird and modulatable and fun! Oh and of course it has a built in Turing Machine since that is of the Workshop idiom (thanks again Tom!)

[Detailed gridless docs are here](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/gridless.md)

## Credits / Thank yous

A huge thank you to [tehn](https://nnnnnnnn.co) for the original MLR, the norns version of which MLRws is the closest sibling, for open sourcing the serial protocol used by grid and arc devices, and for your encouragement and support on this project.

Thank you to [Tom Whitwell](https://github.com/tomwhitwell) for the Workshop Computer and System, as well as Radio Music and Turing Machine that influenced the gridless mode.

Thank you to **Chris Johnson** for the ComputerCard framework on which this is built as well as explaining many many things to me.

Thank you to **Brian Dorsey** for proving that ADPCM is a cool option with his excellent Backyard Rain card.

The Launchpad support uses [rppicomidi's usb_midi_host](https://github.com/rppicomidi/usb_midi_host) (MIT) as the USB MIDI host driver. The Mini MK3 Programmer-mode details follow Novation's Programmer's Reference Manual and the [lp3](https://github.com/CyberDuck79/lp3) norns mod (MIT).

Thank you to the many members of the Workshop Computer discord for their feedback, testing, time, ideas and patience! In no particular order, thank you to **@emho**, **@q*ben**, **@TSG**, **@philmillman**, **@gnomon**, and **@eclectics**.

Thank you to [Tyler Etters](https://github.com/tyleretters) for his excellent [GridStation](https://tyleretters.github.io/GridStation/) tool that was used heavily in the production of docs for MLRws.

Thank you to [Daedelus](https://www.instagram.com/daedelus/) for fielding my cold-message on instagram and providing some feedback on an early MLRws video. They are also responsible for the cool video in the intro.
