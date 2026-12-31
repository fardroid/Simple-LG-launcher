// The plate over the screen saver, in the bottom right corner, made as the widgets are (their glass, colour, shadow, rim and font;
// no plate at all when they have none): the time, big; beside it, smaller, the weekday and the date (when the clock widget shows
// them), the weather now (when its widget is on) and what is left of the sleep timer (while it runs). With the
// pixel shift on (Settings → Appearance) it glides a few px on every minute, so that on an OLED it does not stay on one place.
#pragma once

#include "data/config.h"
#include "gfx/gfx.h"
#include "ui/plates.h"
#include "ui/wallpaper.h"

#include <ctime>
#include <string>

struct SaverPlate {
	std::tm now{};
	std::string lang;
	bool h24 = true;
	int sleep = 0;                                       // minutes left of the sleep timer (0: off)
	std::string weather_icon, weather_temp, weather_text;      // no icon: no weather
	long long wall = 0;                                  // the time in ms, for where it stands
	bool shift = false;                                  // the pixel shift is on (Home::pixel_shift)
};

/** The corner the plate is in, wherever it stands and however wide it is: what its colour is chosen for (Home::plates_for). */
constexpr Rect SAVER_PLATE_AREA{1160, 780, 704, 244};
/** How far the plate is from its corner at this time by the pixel shift (px), and whether it is on its way now. */
void saver_shift (long long wall, float &left, float &up);
bool saver_shifting (long long wall);
/** Where a plate of this size is at this time (`wall`: ms). With `shift` it glides 8 px on as each minute begins, and stands on whole
 *  pixels for the rest of it: along 4 rows of 5 places, and the same way back, so it never jumps. Without, it stays in its corner. */
Rect saver_plate_box (long long wall, bool shift, float w, float h);
/** Over the wallpaper as the screen saver shows it (`view`: where it has drifted to; the glass is the widgets' own, made once for each picture). `look` / `old_look`: the
 *  widgets' colour for the picture and for the one before it, `fade` how far the change has come; `opacity`: how far the screen saver
 *  has come on (0-1). */
void draw_saver_plate (const SaverPlate &p, const UserConfig &cfg, const Wallpaper &wallpaper, const PlateLook &look, const PlateLook &old_look, float fade, const gfx::GlassView &view, float opacity);
