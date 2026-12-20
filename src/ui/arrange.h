// The widgets placed by hand (Settings → Widgets → Arrange the widgets): where each card stands on the widgets' area, and the
// moves of the remote's edit mode. Pure logic, as on the mockup (LG/mockups/layout). No grid to round to: the cards start where the
// automatic layout puts them, and every step is a whole number of pixels from there (80, or less where an edge of the area or the
// next card is nearer, so that the card stops right there); cards always 40 px apart. Across, the automatic layout's places and
// widths are all multiples of 40 and so is the area, so the cards keep lining up. A step into other cards swaps them as a block
// (the ones in the way go behind the picked-up card, with whatever they would land on going along with it), else the one in the
// way trades places with it, else there is no step.
#pragma once

#include "ui/boardlayout.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

constexpr int ARRANGE_GAP = 40, ARRANGE_STEP = 80;
/** The area's sides: those of the automatic layout in three columns (80 … 1840), a multiple of 40 like all its places. */
constexpr int AREA_SIDE = 80, AREA_TOP = 48;

struct ARect {
	int x = 0, y = 0, w = 0, h = 0;
	bool operator== (const ARect &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
	bool operator!= (const ARect &o) const { return !(*this == o); }
};
using Placement = std::map<CardId, ARect>;

/** The widgets' area on the 1920 x 1080 screen: from the margins down to `bottom` (40 px above the focused tile). */
struct Area { int x = AREA_SIDE, y = AREA_TOP, w = 1920 - 2 * AREA_SIDE, h = 0; };
Area widget_area (int bottom);

/** What the settings decide about the cards' sizes: the clock's usual size (where it gets a place of its own; placed by hand its
 *  digits fit the card), the weather's detail (its height). */
struct CardSizes {
	ClockShape clock{160, true, 100, false};
	int weatherDetail = 2;
	int cardSize = 100;
};
int min_width (CardId id);
int min_height (CardId id, const CardSizes &s);
/** The weather card's height for each detail when placed by hand (2: with the hours, as small as it can be; it may be taller). */
int arranged_weather_height (int detail, int card_size);

/** Inside the area (a pixel of rounding allowed). */
bool inside (const ARect &r, const Area &a);
/** Closer than the gap. */
bool near (const ARect &a, const ARect &b);
/** Every card inside the area, none closer than the gap to another. */
bool valid (const Placement &p, const Area &a);
/** The cards of the automatic layout (board_layout) as placed cards, where they stand. Only where it reaches past the area (its
 *  room above and below kept equal can come closer to the row than the area's gap) it moves as a whole, then is made shorter. */
Placement placement_of (const BoardLayout &l, const Area &a);
/** What was saved, for the cards on now: moved inside the area (a different area height scales it), the weather's height by its detail,
 *  and a card turned on with no place (or whose place is taken) put where there is room. `saved_h`: the area's height then. */
Placement resolve (const Placement &saved, int saved_h, const std::vector<CardId> &on, const Area &a, const CardSizes &s);
/** The weather's detail its card's height has room for (the most that fits). */
int weather_detail_for (int height, int card_size);
/** A free place for a card: its usual size first, then smaller, scanning the area from the top left by 40 px; none: under the
 *  others. */
ARect place_card (const Placement &others, CardId id, const Area &a, const CardSizes &s);
/** The board of placed cards: they become columns (cards whose widths overlap share one, top to bottom), so that the remote steps
 *  between them as between the automatic layout's columns. */
BoardLayout layout_of (const Placement &p);

/** One step of the picked-up card `id`: ARRANGE_STEP px that way, less where the area's edge or a card is nearer (it stops there,
 *  40 px from the card); touching one already, the swap. The new places of everything that moves, or none (no step). */
std::optional<Placement> arrange_step (const Placement &p, CardId id, int dx, int dy, const Area &a);
/** A size step: → wider ← narrower ↓ taller ↑ shorter, by ARRANGE_STEP px (less where only that much is left), the clock as any
 *  card (its digits fit the card). The weather's detail is a step of its own: brief, usual, full; taller than full by steps. A card
 *  that grows into others pushes them on that way when they have room; at the area's edge it grows the other way. `placement`:
 *  everything after the step. */
struct Resized { std::optional<Placement> placement; CardSizes sizes; };
Resized arrange_resize (const Placement &p, CardId id, int dx, int dy, const Area &a, const CardSizes &s);
/** The nearest card that way from `id` (by their centres), or none. */
std::optional<CardId> card_toward (const Placement &p, CardId id, int dx, int dy);

/** For the settings file: "clock" "weather" "calendar" "news" "quote". */
const char *card_name (CardId id);
std::optional<CardId> card_named (const std::string &name);
