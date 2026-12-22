// Where the cards stand: a block 680 px tall, moved so that the space above it and the space below it (to the top of the selected
// app icon) are the same; inside it, columns 40 px apart. Everything is whole cells of 40 px (BOARD_CELL): the places, the widths,
// the heights and the gaps, so that the widgets moved by hand (ui/arrange.h) stand on the same lines as the launcher's own layout.
#pragma once

#include <optional>
#include <string>
#include <vector>

constexpr int BOARD_CELL = 40;
constexpr int BOARD_HEIGHT = 17 * BOARD_CELL;
constexpr int BOARD_GAP = BOARD_CELL;
/** The space above the cards (and under them) is never less. */
constexpr int BOARD_MIN_TOP = 16;

struct BoardInput { int iconScale; int bottomMargin; bool showLabels; int rows; bool plate = false; };
int board_top (const BoardInput &a, int item_count);
/** The top of the focused tile of the (first) row, or of the row's plate when it has one: the widgets' area ends a gap above it. */
int focus_top (const BoardInput &a, int item_count);
/** How far the row's plate reaches past the tiles on each side (and above the tiles, the focused one's growth within it). */
int row_plate_pad (int icon_scale);

enum class CardId { clock, weather, calendar, news, quote };

struct ClockShape { int size; bool showDate; int dateSize; bool period; };
struct Cards {
	bool weather = false, calendar = false, news = false, quote = false;
	ClockShape clock{160, true, 100, false};
	int weatherDetail = 2;       // Settings → Widgets → Weather → Detail: 0 now only, 1 and the days, 2 and the hours
	int cardSize = 100;          // Settings → Appearance → Text size, %
};

struct BoardCard { CardId id; int x, y, w, h; };
struct BoardColumn { int x, w; std::vector<BoardCard> cards; };
struct BoardLayout {
	bool narrow = false;
	bool weatherFocus = true;    // the weather card has days to choose from (only with the hours); it can be stepped onto anyway
	bool custom = false;         // placed by hand (ui/arrange.h): each card's width decides its own narrow look
	std::vector<BoardColumn> columns;
	std::optional<BoardCard> card (CardId id) const;
};

int narrow_clock_size (const ClockShape &c);
int narrow_date_line (const ClockShape &c);
/** The clock card's height in the launcher's own layout, in whole cells. */
int clock_height (const ClockShape &c, bool narrow);
/** The weather card's height for its detail: the "now" line (0), with the days under it (1); -1 for all of it (2), which takes the
 *  room left in its column. As draw_weather lays them out, up to whole cells. */
int weather_height (int detail, int card_size);
BoardLayout board_layout (const Cards &on, int top);

int column_at (const BoardLayout &l, int x);
std::optional<CardId> entry_card (const BoardLayout &l, int index);
std::optional<CardId> beside_card (const BoardLayout &l, CardId id, int step);
std::optional<CardId> next_in_column (const BoardLayout &l, CardId id, int step);
