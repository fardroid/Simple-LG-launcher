// The navigation sound (Settings → Home screen → Navigation sound): a short soft tick when the arrows move the focus. It is made
// here, no file. The sound device is opened on a thread of its own (it takes a while) and kept open while the launcher is in front:
// the first tick after a pause came at half its loudness on the TV, though it left the launcher whole (the TV's amplifier waking
// up). It is given back when the launcher goes to the back or its screen saver comes, or after 10 minutes without a key.
#pragma once

#include <cstdint>
#include <vector>

namespace sound {
constexpr int RATE = 44100;      // the TV's own mixer runs at it
/** One tick, mono. */
std::vector<int16_t> make_tick ();
/** How loud a tick is, `since` ms after the last move: held arrows tick softer (1 from 350 ms on, 0.45 at 90 ms or less). */
float loudness (double since);

void tick ();
/** Opens the device, for the ticks to come. */
void prepare ();
/** Gives the sound device back. */
void release ();
}  // namespace sound
