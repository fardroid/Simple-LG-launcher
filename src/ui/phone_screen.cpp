#include "ui/phone_screen.h"

#include "data/apps.h"
#include "gfx/image.h"
#include "gfx/text.h"
#include "i18n/i18n.h"
#include "sys/fs.h"
#include "ui/icons.h"
#include "ui/theme.h"

#include <SDL.h>
#include <qrcodegen/qrcodegen.hpp>

#include <algorithm>
#include <cmath>

namespace {

const float X = (1920 - 1600) / 2.f, W = 1600, TOP = 84, QR = 460, PAD = 40;
const Color GREEN = Color::hex("#30D158");

void put (const std::string &s, const TextStyle &st, float x, float top, float line, Color c) {
	const TextLine &l = text::line(s, st);
	text::draw(s, st, std::round(x), std::round(top + (line - l.h) / 2), c, 1);
}

/** The code, each of its squares a whole number of pixels, on white with a margin of four squares. */
TexturePtr qr_picture (const std::string &link) {
	auto qr = qrcodegen::QrCode::encodeText(link.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
	int n = qr.getSize(), k = (int)QR / (n + 8), size = (int)QR, from = (size - n * k) / 2;
	Pixels p;
	p.w = p.h = size;
	p.rgba.assign((size_t)size * size * 4, 255);
	for (int y = 0; y < n * k; y++)
		for (int x = 0; x < n * k; x++)
			if (qr.getModule(x / k, y / k)) {
				unsigned char *o = &p.rgba[((size_t)(from + y) * size + from + x) * 4];
				o[0] = o[1] = o[2] = 0;
			}
	return make_texture(p);
}

}  // namespace

void PhoneScreen::set_address (const std::string &address, const std::string &why) {
	why_ = why;
	if (address == address_) return;
	address_ = address;
	qr_ = address.empty() ? nullptr : qr_picture(address + "/");
}

void PhoneScreen::key_down (int sc) {
	if ((sc == SDL_SCANCODE_WEBOS_BACK || sc == SDL_SCANCODE_ESCAPE) && on_close) on_close();
}

void PhoneScreen::draw () {
	const Theme &t = theme_named(theme_);
	gfx::rect({0, 0, 1920, 1080}, 0, t.screen.with_alpha(t.screen.a * SCREEN_OPACITY));      // the wallpaper a little through it
	TextStyle title{Face::ui, 46, 600, -0.46f}, sub{Face::ui, 21, 400, 0}, step{Face::ui, 29, 400, 0}, big{Face::ui, 40, 600, 0}, small{Face::ui, 22, 400, 0};
	put(tr("Set up from a phone", "Настроить с телефона"), title, X, TOP, 56, t.textPrimary);
	put(tr("Apps, wallpaper, calendars, news and the city, from the phone's browser. Nothing to install.", "Приложения, обои, календари, новости и город из браузера телефона. Ничего ставить не нужно."),
		sub, X, TOP + 66, 28, t.textMuted);
	float y0 = TOP + 66 + 28 + 40, h = QR + 2 * PAD;
	gfx::rect({X, y0, W, h}, 28, {1, 1, 1, 0.075f});
	if (address_.empty()) {
		float y = y0 + PAD;
		for (auto &l : text::wrap(why_, step, (int)(W - 2 * PAD), 4)) { put(l, step, X + PAD, y, 42, t.textPrimary); y += 42; }
		return;
	}
	if (qr_) gfx::image(*qr_, {X + PAD, y0 + PAD, QR, QR}, 1, 24);
	float x = X + PAD + QR + 64, w = X + W - PAD - x, y = y0 + PAD + 14;
	auto lines = [&] (const std::string &s, const TextStyle &st, float line, Color c, int most) {
		for (auto &l : text::wrap(s, st, (int)w, most)) { put(l, st, x, y, line, c); y += line; }
	};
	lines(tr("Scan the code with the phone's camera", "Наведите на код камеру телефона"), step, 42, t.textPrimary, 2);
	y += 22;
	lines(tr("or open this address in its browser:", "или откройте этот адрес в его браузере:"), small, 32, t.textSecondary, 2);
	y += 6;
	lines(address_, big, 54, t.textPrimary, 1);
	y += 26;
	lines(tr("The phone has to be in the same network as the TV.", "Телефон должен быть в одной сети с ТВ."), small, 32, t.textSecondary, 2);
	lines(tr("The page works while this screen is open. Back closes both.", "Страница работает, пока открыт этот экран. «Назад» закрывает и то и другое."), small, 32, t.textSecondary, 3);
	// whether a phone has it open now
	float sy = y0 + PAD + QR - 50;
	if (connected_) {
		if (TexturePtr g = icons::get(join_path(package_dir(), "glyphs/check.png"), 36)) gfx::image(*g, {x, sy + 3, 36, 36}, 1, 0, GREEN);
		put(tr("The phone is connected", "Телефон подключён"), step, x + 50, sy, 42, t.textPrimary);
	} else put(tr("Waiting for a phone…", "Жду телефон…"), step, x, sy, 42, t.textMuted);
}
