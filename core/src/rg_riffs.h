// Internal: renders the starter riffs.
#pragma once

#include <stdint.h>

#include "rg_kit.h"
#include "rg_room.h"

int rg_riff_has_notes(int32_t riff, const rg_kit *kit); // whether the kit has all that it is played on

// Fills `lr` (total * 2 zeroed floats) with riff 1..RG_RIFFS. The first `body`
// frames are the loop; the rest holds the ring-out. Starts and ends at silence.
// `early`: the reflections of its place in the room, or NULL.
// `step_frames`: a sixteenth; in double time it need not be a whole number.
// Returns 0 if out of memory or a recorded note is missing from the kit.
int rg_render_riff(int32_t riff, const rg_kit *kit, double sample_rate, double step_frames, float *lr,
                   uint32_t body, uint32_t total, const rg_early *early);
