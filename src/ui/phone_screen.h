// Settings → Home screen → Set up from a phone: the code to scan and the address of the page the phone opens (data/phone.h). The
// page works while this screen is open; Back closes both.
#pragma once

#include "gfx/gfx.h"

#include <functional>
#include <string>

class PhoneScreen {
public:
	std::function<void()> on_close;

	/** `address`: the page's ("http://192.168.1.20:8788"); empty: there is none, and `why` says so. */
	void set_address (const std::string &address, const std::string &why);
	/** A phone has the page open now. True when that changed. */
	bool set_connected (bool on) { if (on == connected_) return false; connected_ = on; return true; }
	void set_theme (const std::string &theme) { theme_ = theme; }
	void key_down (int scancode);
	void draw ();

private:
	std::string theme_ = "dusk", address_, why_;
	bool connected_ = false;
	TexturePtr qr_;
};
