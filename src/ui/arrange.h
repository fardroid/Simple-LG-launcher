// The widgets placed by hand (Settings → Widgets → Arrange the widgets): where each card stands on the widgets' area, and the
// moves of the remote's edit mode. Pure logic, as on the mockup (LG/mockups/layout). One grid for everything, cells of 40 px
// (BOARD_CELL): the area, the launcher's own layout, the cards' places and sizes and the gaps between them are whole cells, and a
// step is always one cell, so cards always line up and nothing is ever cut short. Cards stay at least a cell apart. A step into
// other cards swaps them as a block (the ones in the way go behind the picked-up card, with whatever they would land on going along
// with it), else the one in the way trades places with it, else there is no step.
#pragma once

#include "ui/boardlayout.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

constexpr int ARRANGE_GAP = BOARD_GAP, ARRANGE_STEP = BOARD_CELL;
/** The area's sides: those of the automatic layout in three columns (80 … 1840). */
constexpr int AREA_SIDE = 2 * BOARD_CELL;

struct ARect {
	int x = 0, y = 0, w = 0, h = 0;
	bool operator== (const ARect &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
	bool operator!= (const ARect &o) const { return !(*this == o); }
};
using Placement = std::map<CardId, ARect>;

/** The widgets' area on the 1920 x 1080 screen, in whole cells. */
struct Area { int x = AREA_SIDE, y = 0, w = 1920 - 2 * AREA_SIDE, h = 0; };
/** For a row whose top is `row_top` (focus_top): the automatic layout's block (board_top) and as many cells above and under it as
 *  leave a cell free at the screen's top and over the row, the same above as under. */
Area widget_area (int row_top);

/** What the settings decide about the cards' sizes: the clock's usual size (where it gets a place of its own; placed by hand its
 *  digits fit the card), the weather's detail (its height). */
struct CardSizes {
	ClockShape clock{160, true, 100, false};
	int weatherDetail = 2;
	int cardSize = 100;
};
int min_width (CardId id);
int min_height (CardId id, const CardSizes &s);
/** The weather card's height for each detail when placed by hand, in whole cells (2: with the hours, as small as it can be; it may
 *  be taller). */
int arranged_weather_height (int detail, int card_size);

/** Inside the area (a pixel of rounding allowed). */
bool inside (const ARect &r, const Area &a);
/** Closer than the gap. */
bool near (const ARect &a, const ARect &b);
/** Every card inside the area, none closer than the gap to another. */
bool valid (const Placement &p, const Area &a);
/** The nearest place on the grid: each edge goes to its nearest line, so cards a gap apart stay a gap apart. */
ARect on_grid (const ARect &r, const Area &a);
/** The cards of the automatic layout (board_layout) as placed cards, where they stand: they are on the grid already. Only where the
 *  area is shorter than they are (big tiles in two rows) they move up as a whole, then are made shorter. */
Placement placement_of (const BoardLayout &l, const Area &a);
/** What was saved, for the cards on now: on the grid of the area (a different area height scales it), the weather's height by its
 *  detail, and a card turned on with no place (or whose place is taken) put where there is room. `was`: the area then. */
Placement resolve (const Placement &saved, const Area &was, const std::vector<CardId> &on, const Area &a, const CardSizes &s);
/** The weather's detail its card's height has room for (the most that fits). */
int weather_detail_for (int height, int card_size);
/** A free place for a card: its usual size first, then smaller, scanning the grid from the top left; none: under the others. */
ARect place_card (const Placement &others, CardId id, const Area &a, const CardSizes &s);
/** A card turned on in a layout made by hand: the places of all of them with it, none on another. Its place in the automatic layout
 *  (`usual`: that layout's, of all the cards on now) or the free one nearest to it; else the others move over; else the card gets
 *  smaller, down to its smallest; else the others beside it do, as little as they can; and where even that does not fit, `usual`. */
struct Added { Placement placement; int weatherDetail; };
Added add_card (const Placement &others, CardId id, const Placement &usual, const Area &a, const CardSizes &s);
/** The board of placed cards: they become columns (cards whose widths overlap share one, top to bottom), so that the remote steps
 *  between them as between the automatic layout's columns. */
BoardLayout layout_of (const Placement &p);

/** One step of the picked-up card `id`: a cell that way; with a card right there, the swap. The new places of everything that
 *  moves, or none (no step). */
std::optional<Placement> arrange_step (const Placement &p, CardId id, int dx, int dy, const Area &a);
/** A size step: → wider ← narrower ↓ taller ↑ shorter, by a cell, the clock as any card (its digits fit the card). The weather's
 *  detail is a step of its own: brief, usual, full; taller than full by cells. A card that grows into others pushes them on that way when they have room; at the area's edge it grows the other way. `placement`:
 *  everything after the step. */
struct Resized { std::optional<Placement> placement; CardSizes sizes; };
Resized arrange_resize (const Placement &p, CardId id, int dx, int dy, const Area &a, const CardSizes &s);
/** The nearest card that way from `id` (by their centres), or none. */
std::optional<CardId> card_toward (const Placement &p, CardId id, int dx, int dy);

/** For the settings file: "clock" "weather" "calendar" "news" "quote". */
const char *card_name (CardId id);
std::optional<CardId> card_named (const std::string &name);
