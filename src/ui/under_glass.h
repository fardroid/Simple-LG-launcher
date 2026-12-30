// When the glass of the dialogs, the lists and the banners is made: once as the first of them comes, of everything that is under them
// (gfx::begin_under), and again only when something there changed (the wallpaper, the minute on the clock, the weather, a setting).
// It is of the whole screen, so while they move, fade or change their size the same one serves.
#pragma once

struct UnderGlass {
	/** To be made for this frame? `shown`: any of them is on the screen; `changed`: something under them may look different from the
	 *  last frame; `blur`: how much it is to be blurred. */
	bool due (bool shown, bool changed, float blur) {
		if (!shown) { made_ = false; return false; }
		if (made_ && !changed && blur == blur_) return false;
		made_ = true;
		blur_ = blur;
		return true;
	}

private:
	bool made_ = false;
	float blur_ = 0;
};
