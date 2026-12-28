# MLRws — Launchpad quick guide

This guide describes the dedicated 8×8 interface built for MLRws on the
**Novation Launchpad Mini MK3**. The Launchpad X, Pro MK3 and MK2 use the same
layout. Other Launchpads, including the Mini MK1 and Mini MK2, aren't supported.
This guide is separate from the main MLRws
documentation and covers only the compact layout, its colours and its
gestures. The layout is used only when a Launchpad is connected: monome-style grids of
any size, including 8×8, keep the layout in the [grid docs](https://github.com/TomWhitwell/Workshop_Computer/blob/main/releases/15_MLRws/panels/grid.md).

![The TRACK, CUT and RECALLS pages on a Launchpad, with a colour key](launchpad-8x8-layout.svg)

### Reading the diagram

The diagram shows the three pages side by side. You see one at a time, and
switch with the first three pads of the top row (or the round buttons above
them).

- **TRACK** edits one track: pick it on the second row, then set its input,
  level, speed, pan, filter and playback on the rows below. The bottom row
  cuts and loops that track.
- **CUT** is for playing: one row per track, and each pad jumps to that part
  of the recording.
- **RECALLS** has four saved states down the left side, and a column for each
  track showing what it's doing now.

It's a map of what each pad does and which colour it uses, so TRACK and
CUT are drawn fully lit. On the Launchpad, most pads are dim or off until they're selected
or active. On CUT, for example, you see each track's playhead and loop rather
than solid rows.

Some labels are shortened: **TRK** is TRACK, **SCN** and **RCL** are both the
RECALLS page, **CPY** is COPY, **CLR** is CLEAR, **UNI** is unity level and
**GRP** is GROUP.

## Physical mapping

- The 8×8 pad grid maps 1:1 to the MLRws grid.
- The **top pad row** is the shared page row. The **bottom pad row** is row 7.
- The Launchpad's **8 round buttons above the grid** mirror the top pad row.
- The **8 round buttons on the right** are an independent master-volume fader on every page: bottom = silent, top = full.
- MLRws switches the Launchpad to Programmer mode automatically (Session layout on a MK2).
- On a Pro MK3 the left-hand and bottom buttons are not used.

## Three tools, three jobs

These are easy to mix up, so keep them separate:

| Tool | What it is |
|---|---|
| **Patterns P1–P4** | Timed motion loops. They record what you do with timing and play it back in a loop. They latch on/off, can run together, and keep repeating. |
| **Recalls R1–R4** | Saved states. They capture how everything is set right now and jump back to that arrangement in one tap. They do not repeat or carry timing. |
| **Groups** | Live choke relationships between tracks. They decide which member of a group is allowed to sound; they do not store moves or timing. |

They combine: group tracks into a choke voice, record a pattern that switches
between the group members, then save a recall of the whole setup.

## Colour language

| Colour | Meaning |
|---|---|
| White | selection, COPY, FLIP, active recall, RECALLS page |
| Grey | empty or unavailable |
| Blue-grey | controls that are off, such as ALT when it isn't held |
| Red | recording, delete/CLEAR, errors, ALT |
| Orange | armed capture, groups, track 5 |
| Amber | track level, volume, track 4 |
| Green | playback, CUT page, track 3 |
| Teal | pan |
| Cyan | speed, track 2 |
| Blue | reverse, TRACK page, track 1 |
| Indigo | filter |
| Violet | patterns (idle/stopped) |
| Magenta | gate, track 6 |
| Pink | recalls, input selection |

Track identity colours are used on CUT playheads/loops and on the TRACK
track-select row:

```text
track 1 blue · track 2 cyan · track 3 green ·
track 4 amber · track 5 orange · track 6 magenta
```

## Shared top row

```text
col 0     col 1     col 2     col 3   col 4   col 5   col 6   col 7
TRACK     CUT       RECALLS   P1      P2      P3      P4      ALT
blue      green     white     violet  violet  violet  violet  red
```

- The active page is full brightness; the other two are dim in their own colours.
- Patterns are violet when idle/stopped, orange when armed, red while
  recording, and green while playing.
- ALT is red while held. It is the delete/dissolve/reset modifier.

## TRACK page

TRACK edits one selected track at a time.

```text
row 1   T1      T2      T3      T4      T5      T6      COPY    CLEAR
row 2   ARM     IN1     IN2     input level meter (cols 3-7)
row 3   +3 dB   unity   unity   -6 dB   -6 dB   -12 dB  -12 dB  mute
row 4   1/4x    1/2x    2/3x    1x      3/2x    2x      4x      REV
row 5   pan L   2 left  1 left  centre  1 right 2 right pan R   FLIP
row 6   250 Hz  600 Hz  1.5 kHz 4 kHz   open    GATE    PLAY    GROUP
row 7   selected track's scrub strip
```

### Row 1 — track select, copy and clear

- Selected + populated: full track colour.
- Selected + empty: pulsing grey.
- Unselected + populated: dim track colour.
- Unselected + empty: dark grey.
- Touching a CUT row also selects that track here.
- **COPY** is at col 6: hold it, tap a populated source track, tap empty
  destination tracks, then release. Sources show white, valid destinations
  blink white, occupied destinations show red. Invalid gestures flash COPY red.
- **CLEAR** is at col 7: hold it, then tap any populated track to delete its
  audio. Populated tracks show red while CLEAR is held. The deleted track
  flashes red and becomes a pulsing grey empty track. Deleting also removes
  the track from any choke group.

### Row 2 — record and input meter

- **ARM** arms the selected track without changing its input.
- **IN 1 / IN 2** choose the input and arm the selected track.
- Cols 3-7 are an **input meter** for the selected track's record source:
  green for low levels, amber as it gets hot, red near clipping.
- During recording, row 2 becomes the red recording-progress bar.
- `ALT + ARM` remains an alternative delete shortcut.

### Row 3 — level

A full-width eight-key fader: full volume at col 0 through to mute at col 7.
The five real settings (+3 dB, unity, −6 dB, −12 dB, mute) are spread across
the row. Tap a key to snap to the nearest setting; the whole zone for that
setting lights bright amber. Mute is a grey marker at the far right.

### Row 4 — speed and reverse

Seven speeds, with 1× at column 3. The selected speed is cyan. REV is blue when
reverse is active.

### Row 5 — pan

Seven direct positions, shown in teal. FLIP swaps sides without changing the
distance from centre. Recalls and CV may contain the wide grid's intermediate
pan values; they play normally and display on the nearest compact position.

### Row 6 — tone and transport

- Five filter cutoffs, shown in indigo.
- **GATE**: toggles gated playback for the selected track (magenta).
- **PLAY**: toggles playback (green).
- **GROUP**: hold GROUP and select two or more populated tracks on row 1 to
  create a choke group (orange).

### Row 7 — selected-track scrub strip

This replaces the master-volume row on TRACK:

- **Tap**: cut to that position and start/resume the track.
- **Hold two or more keys**: set a loop.
- **ALT + key**: stop the track or clear its loop.
- Loop region: dim track colour.
- Playhead: bright while sounding, dim while stopped or gate-paused.
- Direction: a fading trail sits behind the playhead — left for forward,
  right for reverse.
- Empty track: the row acts as a CV/pulse keyboard.

Master volume remains available from the Main knob and on CUT/RECALLS.

## CUT page

Six track rows, each in its own colour, with eight cutting positions per row.

- **Tap** a row to cut and start the track.
- **Hold two or more keys** on a row to define a loop.
- **ALT + key** stops the track or clears its loop.
- Empty track rows act as CV/pulse keyboards.
- Row 7 is master volume.

## RECALLS page

```text
col 0   col 1   col 2   col 3   col 4   col 5   col 6   col 7
R1      T1      T2      T3      T4      T5      T6      (free)
R2      live track overview columns
R3
R4
rows 5-6 free
row 7   master volume
```

Recalls are vertical in column 0:

- Tap an **empty** recall to capture the current state immediately. It turns
  pink.
- Tap a **saved** recall to jump to that state. It turns white while active.
- Tap the **active** recall to return to the state before the recall.
- Any change turns it pink again, whether you make it, a playing pattern makes
  it, or a playhead moves on to another column. The next tap then recalls it again.
- `ALT + recall` clears it.

The six track columns show live state in each track's column: green for
playing, magenta for gate mode, blue for reverse, and an amber level bar.
Tap a column to play/stop that track; `ALT + tap` toggles its gate mode.

Patterns are not duplicated on this page: P1–P4 remain on the shared top row,
available on every page.

## Grouping — choke groups

A group links several populated tracks into a **single choke voice**. Only one
member can sound at a time. Starting a member immediately cuts off whichever
sibling was playing; tapping the playing member again stops the whole group.

Think of drum-machine choke groups: an open hi-hat cutting a closed one, or a
kick/snare/hat set where one sound always replaces the last.

A group only controls **which member is speaking**. It does **not** share speed,
reverse, pan, filter or level, and it does not loop or sync the members. Each
track keeps its own settings.

### Create

1. Hold **GROUP** (TRACK page, row 6 col 7).
2. Tap two or more populated tracks on row 1.
3. Release GROUP.

Members pulse orange while you select and flash orange on commit. Empty tracks
cannot join, and selecting only one track does nothing.

### Play

- Tap a stopped member: it starts and chokes whichever sibling was playing.
- Tap the playing member: the whole group stops.
- GATE mode is still per track. Holding a gated member’s cut key pauses a
  playing sibling and restores it when the gate ends.

### Dissolve

Hold **ALT** (top row, col 7), then tap any member track on row 1. The former
members flash orange and become independent. Audio and settings are untouched.

Groups are saved with the scene and survive a power cycle.

On a 16-wide grid the same choke behaviour is created by holding several
play-column keys at once; the compact layout gives it an explicit GROUP key.

## Gate and play

- **PLAY mode**: PLAY starts continuous looping playback.
- **GATE mode**: the track sounds only while a CUT key is held, either on its
  CUT row or on the TRACK scrub strip.
- GATE is per track. Groups still choke normally.
- Pressing PLAY while GATE is on turns gate mode off and stops the track.

## Recording

1. Select the track on row 1.
2. Tap **IN 1** or **IN 2** (or ARM for automatic input selection).
3. Move the front switch **Up or Down** to start recording.
4. Return the switch to **Middle** to stop.

With the switch already Up/Down and nothing armed, **hold ARM/IN** to
quick-record. Pulse In 2 gates recording for an armed track. Recording is
speed-linked up to 1× and writes to flash when it stops.

## Copy and clear summary

| Action | Gesture | Result |
|---|---|---|
| Copy | hold COPY + source + destinations | clones audio into empty tracks |
| Clear | hold CLEAR + populated track | deletes that track's audio |
| Delete shortcut | ALT + ARM/IN | deletes selected track |
| Dissolve group | ALT + member track on row 1 | ungroups without deleting audio |
| Stop/clear loop | ALT + cut key | playback/loop action only |
