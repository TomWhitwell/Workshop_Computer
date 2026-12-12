/**
 * GridColor.h — semantic LED colours for the compact MLRws UI.
 *
 * Launchpad Mini MK3 renders these as RGB. Monochrome grids ignore the
 * colour and keep the brightness value supplied with it.
 */

#ifndef MLR_GRID_COLOR_H
#define MLR_GRID_COLOR_H

#include <stdint.h>

enum class GridColor : uint8_t {
	White = 0,       /* selection, neutral actions */
	Grey,            /* empty / unavailable */
	Inactive,        /* dim blue-grey navigation */
	Red,             /* record, errors, delete */
	Orange,          /* armed capture, groups */
	Amber,           /* track level, volume */
	Green,           /* playback */
	Teal,            /* pan */
	Cyan,            /* speed */
	Blue,            /* track 1, reverse, TRACK page */
	Indigo,          /* filter */
	Violet,          /* patterns, SCENES page */
	Magenta,         /* gate, track 6 */
	Pink,            /* recalls, input selection */
	Lime,            /* spare */
	Spare
};

#endif /* MLR_GRID_COLOR_H */
