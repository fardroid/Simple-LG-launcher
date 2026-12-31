// The home screen (screens/Home.tsx with components/Row.tsx and Tile.tsx): the clock and the cards in columns, and the tiles along
// the bottom. Left/Right move along a row, Up/Down change row (two rows), OK opens, Back goes to the first tile.
#pragma once

#include "data/config.h"
#include "data/rows.h"
#include "data/weather.h"
#include "ui/calendar_card.h"
#include "ui/news_card.h"
#include "ui/anim.h"
#include "ui/arrange.h"
#include "ui/boardlayout.h"
#include "ui/tile.h"
#include "ui/wallpaper.h"

#include <ctime>
#include <optional>
#include <functional>
#include <string>
#include <vector>

class Home {
public:
	std::function<void(const TileModel &)> on_activate;
	/** OK held on a tile of the row (its move and app actions). */
	std::function<void(const TileModel &)> on_long_press;
	/** Down from the (last) row of apps: the quick settings. */
	std::function<void()> on_quick;
	/** OK or a click on the clock: the sleep timer. */
	std::function<void()> on_clock;
	// Moving a tile (after a long press the app calls lift): ← → move it along the row, OK keeps the place, Back puts it back;
	// ↑ goes to the available actions over it (close, hide, or uninstall).
	std::function<void(const std::vector<std::string> &keys)> on_reorder;     // every tile's key, in the new order
	std::function<void(const std::string &key)> on_hide, on_uninstall, on_force_close;
	void lift (bool can_uninstall, bool can_close, double now);

	// The remote's edit mode of the widgets (ui/arrange.h). OK held on a widget picks that one up at once: arrows move it, OK
	// sizes it (arrows), OK puts it down and the mode ends; Back puts it back and ends. From Settings → Widgets → Arrange the
	// widgets, arrows first choose which one, OK picks it up.
	/** `held`: the widget OK was held on, picked up at once; none: choose one first. */
	void start_arrange (double now, std::optional<CardId> held = std::nullopt);
	bool arranging () const { return ar_.on; }
	/** Home, or the launcher sent to the back: what is in hand goes back (gliding there when `glide`), the edit mode ends. */
	void end_arrange (double now, bool glide);
	/** A widget put down: where the widgets stand now and the sizes that changed with them, to be saved. */
	std::function<void(const Placement &, const Area &, const CardSizes &)> on_arranged;
	void end_lift (double now);
	bool lifting () const { return lifting_; }

	void set_items (const std::vector<TileModel> &items);
	void set_config (const UserConfig &c) { cfg_ = c; set_current_theme(c.theme); set_icon_style(c.iconStyle); board_dirty_ = true; }
	void set_lang (const std::string &lang, bool h24) { lang_ = lang; h24_ = h24; board_dirty_ = true; }
	void set_wallpaper (const Wallpaper *w) { wp_ = w; }
	/** The weather, when it is on and known (null otherwise). */
	void set_weather (const std::optional<WeatherData> &w) { weather_ = w; board_dirty_ = true; }
	/** The calendar card's data (null while nothing has been read) and whether it is being read. */
	void set_calendar (const std::optional<CalendarData> &c, bool loading) { calendar_ = c; cal_loading_ = loading; board_dirty_ = true; }
	void set_news (const std::optional<NewsData> &n, bool loading) { news_ = n; news_loading_ = loading; board_dirty_ = true; }
	void set_quote (const std::optional<Quote> &q, bool loading) { quote_ = q; quote_loading_ = loading; board_dirty_ = true; }
	/** A line of its own over the row, with a green round icon: a new version of the launcher (`note`: dimmer words after it);
	 *  empty: none. While the line is there, the row makes room for it. */
	void set_notice (const std::string &text, const std::string &note = "") { notice_ = text; notice_note_ = note; board_dirty_ = true; }
	/** The same with a red one, first on the line (the TV needs a restart); empty: none. */
	void set_alert (const std::string &text) { alert_ = text; board_dirty_ = true; }
	/** The plates' colour for the picture on screen and the one before it (the banners are drawn in it too). */
	const PlateLook &plates () const { return look_; }
	const PlateLook &old_plates () const { return old_look_; }
	/** The plates' colour over a picture with this brightness grid (empty: the theme's), by the cards' places: what the banners
	 *  take, for the picture on the screen now even while the board is not drawn (behind Settings, plates() is the look from
	 *  when it was drawn last, and a banner cross-fading with the wallpaper went from dark to light). */
	PlateLook plates_for (const BrightnessMap &map, const Rect *also = nullptr) const;
	/** Minutes left of the sleep timer, on the clock (0: off). */
	void set_sleep (int minutes) { if (minutes != sleep_) { sleep_ = minutes; board_dirty_ = true; } }
	/** The launcher is in front (the news pages turn by themselves only then). */
	void set_front (bool front) { front_ = front; }
	/** OLED care: the clock, the cards and the apps move a few pixels once a minute (pixelShift "auto" follows this). */
	void set_oled (bool oled) { oled_ = oled; board_dirty_ = true; }
	/** Whether it is on: here and for the plate over the screen saver. */
	bool pixel_shift () const { return cfg_.pixelShift == "on" || (cfg_.pixelShift == "auto" && oled_); }
	/** ms until something on the screen changes by itself (the news page), -1: nothing. */
	double next_event (double now) const;
	/** Turns the news page when its time came; true when it did. */
	bool tick (double now);
	/** Home was pressed (the launcher came to the front): the cards go back to today, the app row keeps its place. */
	void wake ();

	/** A key: true when it was used. */
	bool key (int scancode, bool repeat, double now);
	/** A key let go: OK on a tile acts on its release, so holding it opens the menu instead (useOkPress). */
	bool key_up (int scancode, double now);
	void pointer (float x, float y, double now);
	void pointer_left ();
	/** The pointer's button: pressed on a tile it is held as OK is (let go: the tile opens; held: the tile lifts); elsewhere a
	 *  click. `release` is its letting go (true: the screen changed). */
	void click (float x, float y, double now);
	bool release (float x, float y, double now);
	void wheel (int dy, double now);

	/** true while something moves */
	bool animating (double now) const;
	void draw (double now, const std::tm &clock);
	// Drawn in parts: the board (the clock, the cards and their plates) changes rarely and is kept in a picture; the app row and
	// the headline over the screen are drawn every frame.
	/** The board has to be drawn again (something on it changed, or it moves). While cards are arranged it also works out their
	 *  places for this frame. */
	bool board_needed (double now);
	void mark_board () { board_dirty_ = true; }
	void draw_board (double now, const std::tm &clock);
	/** The cards the remote is on, over the picture of the board (drawn every frame they change). */
	void draw_live (double now, const std::tm &clock);
	void draw_row (double now);
	void draw_overlay (double now);
	/** The tile whose app opens or closes: the row keeps its place and its name, and draw_open draws it (ui/passage.h); empty: none. */
	/** `picture`: the app's (ui/pictures.h), which the icon fades into; null: the card is of the icon's colour, the icon on it. */
	void set_open (const std::string &key, TexturePtr picture = nullptr) { open_ = key; open_picture_ = picture; }
	/** Between the tile in its place (`p` 0; `grow`: pressed, it grows round its middle) and the card over the whole screen (1). */
	void draw_open (double now, float p, float grow = 1);
	/** That tile is on the row, all of it on the screen. */
	bool in_sight (const std::string &key, double now) const;
	std::string selected_key () const { int i = selected_index(); return i >= 0 ? items_[i].key : ""; }

	/** Where the focus is, as text: compared before and after a key, to know whether it moved (the navigation sound). */
	std::string focus_mark () const;

private:
	enum class Zone { dock, weather, calendar, news, clock, quote };
	struct TileAnim { Tween focus, slide; };     // slide: px it is drawn away from its place, going to 0 (a tile moved)
	struct RowView { Tween offset; double last_step = -1e9; int anchor = 0; bool fast = false; };

	int tile_size () const;
	int tile_gap () const;
	int label_font () const;
	float label_area () const;
	std::vector<int> sizes () const;
	float row_top (int r) const;
	float row_x0 () const { return (float)(cfg_.sideMargin + shift_x_); }
	float viewport_w () const { return 1920.f - 2 * cfg_.sideMargin; }
	double target_offset (int r, int anchor) const;
	void moved (double now);
	int tile_at (float x, float y, int &row) const;
	/** `art`: its box too, not only its name. */
	void draw_tile (const TileModel &m, float x, float y, float f, double now, bool label_on, bool art = true);
	Rect tile_frame (float x, float y, float f) const;
	/** Where the tile stands now, unfocused (its index; -1: not on the row). */
	int place_of (const std::string &key, double now, float &x, float &y) const;
	/** The plate under the row (Settings → Row background): around every tile of the rows, as long as they are, where they are
	 *  scrolled to now (past the screen's edges where they go on); none when it is off. */
	std::optional<Rect> row_plate (double now) const;
	bool row_plate_on () const { return cfg_.rowPlate && !items_.empty(); }
	/** `drop`: how far the row goes down to make room for the line over it (null: not asked). */
	BoardLayout layout (int *drop = nullptr) const;
	bool card_on (CardId id) const;
	/** Steps onto a card (false when it cannot be stepped onto). */
	bool enter (std::optional<CardId> id, double now);
	void enter_above (CardId from, double now);
	void leave_down (CardId from, double now);
	void leave_side (CardId from, int step, double now);
	void set_zone (Zone z, double now);
	float selected_tile_x () const;

	UserConfig cfg_;
	std::string lang_ = "en";
	bool h24_ = true;
	std::vector<TileModel> items_;
	std::vector<TileAnim> anim_;
	RowsPosition pos_;
	bool used_ = false;          // a key or the pointer since the start
	RowView rows_[2];
	std::string open_;
	TexturePtr open_picture_;
	bool pointing_ = false;
	// the pointer resting near an end of a row with more beyond it: the row glides on by itself (Row.tsx's edge scroll)
	float px_ = 0, py_ = 0;
	int edge_row_ = -1, edge_dir_ = 0;
	float edge_depth_ = 0;           // 0 where the zone begins, 1 at the very end: the speed between the two
	double edge_since_ = 0, edge_last_ = 0;
	void edge_zone (double now);
	void pointer_card (float x, float y, double now);
	bool click_card (float x, float y, double now);
	int weather_days () const;
	void edge_glide (double now);
	const Wallpaper *wp_ = nullptr;
	Zone zone_ = Zone::dock;
	std::optional<WeatherData> weather_;
	int weather_day_ = 0;
	std::optional<CalendarData> calendar_;
	bool cal_loading_ = false;
	CalendarState cal_;
	std::optional<NewsData> news_;
	bool news_loading_ = false;
	int news_page_ = 0, news_sel_ = 0;
	std::optional<FeedItem> detail_;
	double detail_at_ = -1e9, next_page_at_ = -1;
	std::optional<Quote> quote_;
	bool quote_loading_ = false, front_ = true, oled_ = false;
	int shift_x_ = 0, shift_y_ = 0;
	bool board_dirty_ = true;
	std::string notice_, notice_note_, alert_;
	// the line over the row: how far the row has gone down to make room for it (px), and how much it shows (0-1)
	Tween lane_drop_, lane_show_;
	float row_base (int r) const;     // row_top without the room for the line
	float lane_px () const { return (float)std::round(lane_drop_.at(now_ms())); }
	void draw_lane (double now);
	std::string lane_alert_, lane_notice_, lane_note_;     // what the line says (kept while it fades out)
	bool lifting_ = false, lift_trash_ = false, lift_close_ = false;
	int lift_btn_ = -1;          // -1: on the tile; other values: the buttons over it
	std::vector<TileModel> lift_original_;
	int lift_original_index_ = 0;
	Tween lift_;
	int movable_count () const;
	bool lift_key (int scancode, double now);
	void lift_ok (double now);
	std::vector<std::string> lift_buttons () const;
	std::vector<Rect> lift_button_bounds_;
	int lift_button_at (float x, float y) const;
	void draw_lift (float x, float top_y, double now);
	bool ok_armed_ = false, ok_fired_ = false;
	bool ok_pointer_ = false;         // armed by the pointer's button, not the OK key
	double ok_down_at_ = 0;
	// OK on a widget acts on its release, as on a tile; held, the widget's edit mode opens (on that widget)
	int sleep_ = 0;
	std::optional<CardId> press_card_;      // the pointer's button pressed on this card (none: on a tile, or the OK key)
	float press_x_ = 0, press_y_ = 0;
	void card_ok (double now);
	std::optional<CardId> card_at (float x, float y) const;
	std::optional<CardId> zone_card () const;
	int selected_index () const;
	bool board_animating (double now) const;
	int news_per_page () const;
	bool news_key (bool left, bool right, bool up, bool down, bool back, bool ok, double now);
	bool calendar_key (bool left, bool right, bool up, bool down, bool back, bool ok, double now);
	std::string logged_plates_;   // the plates' colour last written to the log
	Tween row_dim_;          // 0: the row has the focus, 1: the remote is on the cards (.row__viewport opacity 0.55)
	Tween card_focus_[5];    // the weather, the calendar, the news, the clock, the quote: their focus layer
	Tween card_grow_[5];     // and their growth by 1.02
	BoardLayout board_;
	PlateLook look_{}, old_look_{};
	PlateLook row_look_{}, row_old_look_{};      // the row's plate and its glass tiles: the cards' look, or their own with the cards' plates off
	int drawn_live_ = 0;
	PlateLook drawn_look_{}, drawn_old_look_{};      // the plates and the fade in the picture of the board
	float drawn_fade_ = 0;
	int live_mask (double now) const;
	void draw_board_card (const BoardCard &c, double now, const std::tm &clock, bool live);
	bool card_resizing (CardId id, double now) const;
	void prepare_board (double now);
	/** `live`: over the picture of the board, every frame (draw_live). */
	void draw_card (const BoardCard &c, double now, const std::tm &clock, bool live);

	// the edit mode
	struct Arranging {
		bool on = false;
		enum class Mode { choose, move, size } mode = Mode::choose;
		CardId id = CardId::clock;
		Placement now, picked;           // where the widgets stand, and where they stood when the chosen one was picked up
		CardSizes sizes, picked_sizes;
		Area area;
		bool can[4] = {true, true, true, true};     // ← → ↑ ↓: a step that way is possible (the arrows over the widget)
	} ar_;
	struct CardTween { Tween x, y, w, h; };
	std::map<CardId, CardTween> card_tw_;     // the cards glide to their places while they are arranged, and back after
	bool glide_ = false;
	Tween arrange_fade_;                      // 0-1: everything but the chosen widget fades
	double nope_at_ = -1e9;                   // a refused step: the widget shakes that way
	int nope_dx_ = 0, nope_dy_ = 0;
	Area current_area () const;
	Area saved_area () const;       // the area the saved places were made in
	CardSizes current_sizes () const;
	Placement saved_placement () const;
	bool arrange_key (int scancode, bool repeat, double now);
	void arrange_moved (double now);
	bool arrange_animating (double now) const;
	void draw_arrange (double now);
};
