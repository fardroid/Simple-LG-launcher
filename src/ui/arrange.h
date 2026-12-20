// The widgets placed by hand (Settings → Widgets → Arrange the widgets): where each card stands on the widgets' area, and the
// moves of the remote's edit mode. Pure logic, as on the mockup (LG/mockups/layout): a grid of 24 columns and 16 rows over the
// whole screen less its margins, down to a gap above the focused app tile; cards always 40 px apart. A step into other cards
// swaps them as a block (the ones in the way go behind the picked-up card, with whatever they would land on going along with it),
// else the one in the way trades places with it, else there is no step.
#pragma once

#include "ui/boardlayout.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

constexpr int ARRANGE_GAP = 40, ARRANGE_COLS = 24, ARRANGE_ROWS = 16;
constexpr int AREA_SIDE = 64, AREA_TOP = 48;

struct ARect {
	int x = 0, y = 0, w = 0, h = 0;
	bool operator== (const ARect &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
	bool operator!= (const ARect &o) const { return !(*this == o); }
};
using Placement = std::map<CardId, ARect>;

/** The widgets' area on the 1920 x 1080 screen: from the margins down to `bottom` (40 px above the focused tile). */
struct Area { int x = AREA_SIDE, y = AREA_TOP, w = 1920 - 2 * AREA_SIDE, h = 0; };
Area widget_area (int bottom);
/** One column and one row of the grid, in px (the gap included). */
double col_step (const Area &a);
double row_step (const Area &a);

/** What the settings decide about the cards' sizes: the clock's height (its digits and date), the weather's (its detail). */
struct CardSizes {
	ClockShape clock{160, true, 100, false};
	int weatherDetail = 2;
	int cardSize = 100;
};
/** The clock with its date under the time when narrower than this. */
constexpr int CLOCK_WIDE_FROM = 840;
/** A card's height fixed by the settings (the clock, the weather), or -1: any. */
int fixed_height (CardId id, int width, const CardSizes &s);
int min_width (CardId id);
int min_height (CardId id, const CardSizes &s);
/** The weather card's height for each detail when placed by hand (2: with the hours, as small as it can be). */
int arranged_weather_height (int detail, int card_size);

/** Inside the area (a pixel of rounding allowed). */
bool inside (const ARect &r, const Area &a);
/** Closer than the gap. */
bool near (const ARect &a, const ARect &b);
/** Every card inside the area, none closer than the gap to another. */
bool valid (const Placement &p, const Area &a);
/** A rectangle on the grid lines (its size as whole columns and rows less the gap; fixed heights kept). */
ARect snap (const ARect &r, const Area &a);

/** Every card on the grid lines (heights the settings fix kept), when that leaves them all valid; else as they are. */
Placement snapped (const Placement &p, const Area &a, const CardSizes &s);
/** The cards of the automatic layout (board_layout) as placed cards, inside the area. */
Placement placement_of (const BoardLayout &l, const Area &a);
/** What was saved, for the cards on now: moved inside the area (a different area height scales it), heights the settings fix,
 *  and a card turned on with no place (or whose place is taken) put where there is room. `saved_h`: the area's height then. */
Placement resolve (const Placement &saved, int saved_h, const std::vector<CardId> &on, const Area &a, const CardSizes &s);
/** The weather's detail its card's height has room for (the most that fits). */
int weather_detail_for (int height, int card_size);
/** A free place for a card: its usual size first, then smaller, scanning the grid from the top left; none: under the others. */
ARect place_card (const Placement &others, CardId id, const Area &a, const CardSizes &s);
/** The board of placed cards: they become columns (cards whose widths overlap share one, top to bottom), so that the remote steps
 *  between them as between the automatic layout's columns. */
BoardLayout layout_of (const Placement &p);

/** One step of the picked-up card `id` by a grid cell; the new places of everything that moves, or none (no step). */
std::optional<Placement> arrange_step (const Placement &p, CardId id, int dx, int dy, const Area &a);
/** A size step: → wider ← narrower ↓ taller ↑ shorter, by a grid cell. The weather's height is its detail, the clock's its digits'
 *  size (each a step of their own), so those change with it. */
struct Resized { std::optional<ARect> rect; CardSizes sizes; };
Resized arrange_resize (const Placement &p, CardId id, int dx, int dy, const Area &a, const CardSizes &s);
/** The nearest card that way from `id` (by their centres), or none. */
std::optional<CardId> card_toward (const Placement &p, CardId id, int dx, int dy);

/** For the settings file: "clock" "weather" "calendar" "news" "quote". */
const char *card_name (CardId id);
std::optional<CardId> card_named (const std::string &name);
