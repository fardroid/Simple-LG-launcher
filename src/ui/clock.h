// The clock card (components/Clock.tsx): the time (with AM/PM beside it in 12-hour mode) and, to its right, the day and the
// date; in a narrow column the date goes under the time on one line.
#pragma once

#include "data/config.h"
#include "gfx/text.h"
#include "ui/boardlayout.h"

#include <ctime>
#include <string>

/** The face of a clock font id; the cards use the clock's font too (--widget-font). */
Face clock_face (const std::string &font);

/** Draws the clock into its card. `fit` (placed by hand): the digits as big as the card lets them be, the date beside the time
 *  or under it, whichever lets them be bigger (`narrow` and the size in `cfg` are then not used).
 *  `moving`: the card is changing size, the digits are not made anew for every step.
 *  `sleep`: minutes left of the sleep timer (0: off), after a moon: under the date; in a low card at its right end, or
 *  in the date's place; and with no date either, the digits get a little smaller for it. */
void draw_clock (const BoardCard &card, const std::tm &now, const ClockConfig &cfg, const std::string &lang, bool h24, bool narrow, bool fit = false, bool moving = false, int sleep = 0);
