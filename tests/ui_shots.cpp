// Every Our64 screen drawn on a PC, with the console's own drawing code
// (player/source/ui_draw.cpp), libgui and the console's system font, into
// PNGs; and every text checked against the box it sits in.
//
//   make -C tests shots   (needs results/font/system-font.ttf from the
//                          console's sd:/wiiu/our64/debug/system-font.ttf)
//
// Writes results/shots/<screen>.png and prints each text that does not fit:
// past the edge of its box (with PAD of room), past the screen, cut short
// by fit() or wrap_fit(). Exit status 1 when any did.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include <png.h>
#include <turbojpeg.h>

#include "ui_draw.h"
#include "covers.h"
#include "fixes.h"
#include "gameopt.h"
#include "theme.h"
#include "update.h"
extern "C" {
#include "states.h"
#include "romzip.h"
#include "cheatsearch.h"
}

using namespace our64ui;

namespace {

int K = 2;              // PNG pixels per canvas pixel
float g_ui_scale = 2.25f; // the console's text scale for a 1080p TV (1.5 at 720p)
const float PAD = 8;    // room a text keeps from the edge of its box

// ---- a canvas in software ----

std::vector<float> g_px; // RGB, 0..1, UI_W*K x UI_H*K

void blend(int x, int y, float r, float g, float b, float a)
{
	if (x < 0 || y < 0 || x >= UI_W * K || y >= UI_H * K || a <= 0)
		return;
	float * p = &g_px[(size_t(y) * UI_W * K + x) * 3];
	a = a > 1 ? 1 : a;
	p[0] += (r - p[0]) * a;
	p[1] += (g - p[1]) * a;
	p[2] += (b - p[2]) * a;
}

struct Tex {
	int w, h, ch; // ch 4: RGBA; 1: coverage
	std::vector<uint8_t> px;
	float at(float u, float v, int c) const // bilinear, u v in texels
	{
		u -= 0.5f; v -= 0.5f;
		int x0 = int(floorf(u)), y0 = int(floorf(v));
		float fx = u - x0, fy = v - y0;
		auto get = [&](int x, int y) {
			x = x < 0 ? 0 : x >= w ? w - 1 : x;
			y = y < 0 ? 0 : y >= h ? h - 1 : y;
			return px[(size_t(y) * w + x) * ch + c] / 255.0f;
		};
		return (get(x0, y0) * (1 - fx) + get(x0 + 1, y0) * fx) * (1 - fy) +
		       (get(x0, y0 + 1) * (1 - fx) + get(x0 + 1, y0 + 1) * fx) * fy;
	}
};

void draw_tex(const Tex * t, float x, float y, float w, float h, float alpha, const PixelColor * tint)
{
	if (t == nullptr || w <= 0 || h <= 0)
		return;
	for (int py = int(floorf(y * K)); py < int(ceilf((y + h) * K)); py++)
		for (int px = int(floorf(x * K)); px < int(ceilf((x + w) * K)); px++) {
			float u = ((px + 0.5f) / K - x) / w * t->w, v = ((py + 0.5f) / K - y) / h * t->h;
			if (u < 0 || v < 0 || u > t->w || v > t->h)
				continue;
			if (t->ch == 1)
				blend(px, py, tint->r / 255.0f, tint->g / 255.0f, tint->b / 255.0f, t->at(u, v, 0) * tint->a / 255.0f);
			else
				blend(px, py, t->at(u, v, 0), t->at(u, v, 1), t->at(u, v, 2), t->at(u, v, 3) * alpha);
		}
}

class Images : public ImageRenderer
{
public:
	void * createTexture(int w, int h) override { return new Tex{ w, h, 4, std::vector<uint8_t>(size_t(w) * h * 4) }; }
	void loadTextureData(void * t, const uint8_t * rgba, int w, int h) override
	{
		Tex * x = static_cast<Tex *>(t);
		x->w = w; x->h = h;
		x->px.assign(rgba, rgba + size_t(w) * h * 4);
	}
	void destroyTexture(void * t) override { delete static_cast<Tex *>(t); }
	void drawTexture(void * t, float x, float y, uint16_t w, uint16_t h, float, float sx, float sy, uint8_t alpha) override
	{
		draw_tex(static_cast<Tex *>(t), x, y, w * sx, h * sy, alpha / 255.0f, nullptr);
	}
	void drawRectangle(float x, float y, float w, float h, PixelColor c) override
	{
		MeshVertex v[6] = { { x, y, c }, { x + w, y, c }, { x + w, y + h, c }, { x, y, c }, { x + w, y + h, c }, { x, y + h, c } };
		drawMesh(v, 6);
	}
	void drawMesh(const MeshVertex * v, size_t n) override
	{
		for (size_t i = 0; i + 2 < n; i += 3)
			triangle(v[i], v[i + 1], v[i + 2]);
	}

private:
	static void triangle(MeshVertex a, MeshVertex b, MeshVertex c)
	{
		const float ax = a.x * K, ay = a.y * K, bx = b.x * K, by = b.y * K, cx = c.x * K, cy = c.y * K;
		const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
		if (fabsf(area) < 1e-6f)
			return;
		int x0 = int(floorf(fminf(ax, fminf(bx, cx)))), x1 = int(ceilf(fmaxf(ax, fmaxf(bx, cx))));
		int y0 = int(floorf(fminf(ay, fminf(by, cy)))), y1 = int(ceilf(fmaxf(ay, fmaxf(by, cy))));
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				const float px = x + 0.5f, py = y + 0.5f;
				float w0 = ((bx - px) * (cy - py) - (cx - px) * (by - py)) / area;
				float w1 = ((cx - px) * (ay - py) - (ax - px) * (cy - py)) / area;
				float w2 = 1 - w0 - w1;
				if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f)
					continue;
				auto mix = [&](uint8_t PixelColor::*ch) { return (w0 * (a.c.*ch) + w1 * (b.c.*ch) + w2 * (c.c.*ch)) / 255.0f; };
				blend(x, y, mix(&PixelColor::r), mix(&PixelColor::g), mix(&PixelColor::b), mix(&PixelColor::a));
			}
	}
};

class Glyphs : public GlyphRenderer
{
public:
	void * createTexture(uint16_t w, uint16_t h) override { return new Tex{ w, h, 1, std::vector<uint8_t>(size_t(w) * h) }; }
	void loadTextureData(void * t, FT_Bitmap * b) override
	{
		Tex * x = static_cast<Tex *>(t);
		const int pitch = b->pitch < 0 ? -b->pitch : b->pitch;
		// just the glyph's own pixels: drawQuad stretches them over the quad
		x->w = b->width > 0 ? int(b->width) : 1;
		x->h = b->rows > 0 ? int(b->rows) : 1;
		std::vector<uint8_t> tight(size_t(x->w) * x->h);
		for (int y = 0; y < x->h; y++)
			for (int i = 0; i < x->w; i++)
				tight[size_t(y) * x->w + i] = int(b->width) > i && int(b->rows) > y ? b->pixel_mode == FT_PIXEL_MODE_MONO
				                              ? ((b->buffer[y * pitch + i / 8] >> (7 - i % 8)) & 1) * 255 : b->buffer[y * pitch + i] : 0;
		x->px = tight;
	}
	void destroyTexture(void * t) override { delete static_cast<Tex *>(t); }
	void drawQuad(void * t, float x, float y, float w, float h, const PixelColor & c) override
	{
		draw_tex(static_cast<Tex *>(t), x, y, w, h, 1, &c);
	}
	// italic: each row of the glyph moved right by slant x its height above the baseline, as the console's leaned quad
	void drawQuadSlanted(void * t, float x, float y, float w, float h, const PixelColor & c, float slant, float baseline) override
	{
		const Tex * tx = static_cast<Tex *>(t);
		if (tx == nullptr || w <= 0 || h <= 0)
			return;
		for (int py = int(floorf(y * K)); py < int(ceilf((y + h) * K)); py++) {
			const float row = (py + 0.5f) / K, shift = slant * (baseline - row), v = (row - y) / h * tx->h;
			if (v < 0 || v > tx->h)
				continue;
			for (int px = int(floorf((x + shift) * K)); px < int(ceilf((x + shift + w) * K)); px++) {
				const float u = ((px + 0.5f) / K - x - shift) / w * tx->w;
				if (u < 0 || u > tx->w)
					continue;
				blend(px, py, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, tx->at(u, v, 0) * c.a / 255.0f);
			}
		}
	}
	void drawFeature(int16_t x, int16_t y, uint16_t w, uint16_t h, const PixelColor & c) override
	{
		MeshVertex v[6] = { { float(x), float(y), c }, { float(x + w), float(y), c }, { float(x + w), float(y + h), c },
		                    { float(x), float(y), c }, { float(x + w), float(y + h), c }, { float(x), float(y + h), c } };
		Images().drawMesh(v, 6);
	}
};

Images g_img_renderer;
Glyphs g_glyph_renderer;

bool write_png(const std::string & path)
{
	std::vector<uint8_t> rgb(g_px.size());
	for (size_t i = 0; i < g_px.size(); i++)
		rgb[i] = uint8_t(lroundf(fminf(fmaxf(g_px[i], 0), 1) * 255));
	png_image im;
	memset(&im, 0, sizeof(im));
	im.version = PNG_IMAGE_VERSION;
	im.width = UI_W * K;
	im.height = UI_H * K;
	im.format = PNG_FORMAT_RGB;
	return png_image_write_to_file(&im, path.c_str(), 0, rgb.data(), 0, nullptr) != 0;
}

std::string read_file(const std::string & path)
{
	std::string s;
	if (FILE * f = fopen(path.c_str(), "rb")) {
		char buf[65536];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
			s.append(buf, n);
		fclose(f);
	}
	return s;
}

Tex * load_image(const std::string & path)
{
	std::string data = read_file(path);
	if (data.empty())
		return nullptr;
	if (path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0) {
		png_image im;
		memset(&im, 0, sizeof(im));
		im.version = PNG_IMAGE_VERSION;
		if (!png_image_begin_read_from_memory(&im, data.data(), data.size()))
			return nullptr;
		im.format = PNG_FORMAT_RGBA;
		Tex * t = new Tex{ int(im.width), int(im.height), 4, std::vector<uint8_t>(PNG_IMAGE_SIZE(im)) };
		png_image_finish_read(&im, nullptr, t->px.data(), 0, nullptr);
		return t;
	}
	tjhandle j = tjInitDecompress();
	int w = 0, h = 0, sub = 0, cs = 0;
	Tex * t = nullptr;
	if (tjDecompressHeader3(j, (const unsigned char *)data.data(), data.size(), &w, &h, &sub, &cs) == 0) {
		t = new Tex{ w, h, 4, std::vector<uint8_t>(size_t(w) * h * 4) };
		tjDecompress2(j, (const unsigned char *)data.data(), data.size(), t->px.data(), w, 0, h, TJPF_RGBA, 0);
	}
	tjDestroy(j);
	return t;
}

// ---- the checks ----

struct Rect { float x, y, w, h; PixelColor c; float stroke; };

struct Checks : draw_checks {
	std::string screen;
	std::vector<Rect> boxes;
	int problems = 0;
	FILE * words = nullptr; // every text drawn, "<screen>\t<text>": words.txt beside the shots
	// Every fill since the last whole-screen opaque one, for what is under a
	// text: contrast.txt lists each text under 4.5:1 against it.
	std::vector<Rect> fills;
	FILE * low = nullptr;
	int lows = 0;
	void box(float x, float y, float w, float h, PixelColor c, float stroke) override
	{
		if (w >= UI_W && h >= UI_H)
			boxes.clear(); // a whole-screen fill or dim: what was under it is out of play
		if (w > 0 && h > 0 && (c.a > 0 || stroke > 0))
			boxes.push_back(Rect{ x, y, w, h, c, stroke });
		if (w >= UI_W && h >= UI_H && c.a == 255)
			fills.clear();
		if (w > 0 && h > 0 && c.a > 0)
			fills.push_back(Rect{ x, y, w, h, c, stroke });
	}
	static double lum(double r, double g, double b)
	{
		double v[3] = { r / 255, g / 255, b / 255 };
		for (double & k : v)
			k = k <= 0.03928 ? k / 12.92 : pow((k + 0.055) / 1.055, 2.4);
		return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
	}
	// The color under x,y: the fills that hold it, blended in order from the
	// last opaque one. False when no opaque fill holds it (a picture, or the
	// frozen game, which the shots don't see as fills).
	bool under(float x, float y, double out[3])
	{
		int from = -1;
		for (int i = 0; i < int(fills.size()); i++) {
			const Rect & b = fills[i];
			if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h && b.c.a == 255)
				from = i;
		}
		if (from < 0)
			return false;
		out[0] = fills[from].c.r, out[1] = fills[from].c.g, out[2] = fills[from].c.b;
		for (int i = from + 1; i < int(fills.size()); i++) {
			const Rect & b = fills[i];
			if (!(x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h))
				continue;
			const double a = b.c.a / 255.0;
			out[0] = out[0] * (1 - a) + b.c.r * a, out[1] = out[1] * (1 - a) + b.c.g * a, out[2] = out[2] * (1 - a) + b.c.b * a;
		}
		return true;
	}
	void text(float x, float y, const char * s, int px, int width, uint32_t justify, PixelColor c) override
	{
		if (words)
			fprintf(words, "%s\t%s\n", screen.c_str(), s);
		{
			float tx = x;
			if (justify & GUI_TEXT_JUSTIFY_CENTER)
				tx = x - width / 2.0f;
			else if (justify & GUI_TEXT_JUSTIFY_RIGHT)
				tx = x - width;
			double bg[3];
			if (low && under(tx + width / 2.0f, y + px * 0.6f, bg)) {
				const double a = lum(c.r, c.g, c.b) + 0.05, b = lum(bg[0], bg[1], bg[2]) + 0.05;
				const double ratio = a > b ? a / b : b / a;
				if (ratio < 4.5) {
					lows++;
					fprintf(low, "%s\t%.2f\t%s\t%d,%d,%d on %.0f,%.0f,%.0f\n", screen.c_str(), ratio, s, c.r, c.g, c.b, bg[0],
					        bg[1], bg[2]);
				}
			}
		}
		float x0 = x;
		if (justify & GUI_TEXT_JUSTIFY_CENTER)
			x0 = x - width / 2.0f;
		else if (justify & GUI_TEXT_JUSTIFY_RIGHT)
			x0 = x - width;
		const float y0 = y, y1 = y + px * 1.15f, x1 = x0 + width;
		const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
		if (x0 < 0 || x1 > UI_W || y0 < 0 || y1 > UI_H) {
			report("off the screen", s, px, x0, y0, x1, y1, nullptr);
			return;
		}
		// the smallest box drawn so far that holds the text's middle
		const Rect * in = nullptr;
		for (const Rect & b : boxes)
			if (cx >= b.x && cx <= b.x + b.w && cy >= b.y && cy <= b.y + b.h && b.w * b.h < UI_W * UI_H * 0.9f &&
			    (in == nullptr || b.w * b.h < in->w * in->h))
				in = &b;
		if (in == nullptr)
			return; // on the screen's background
		const float pad_x = in->w < 120 ? 4 : PAD, pad_y = in->h < 40 ? 1 : 3;
		if (x0 < in->x + pad_x || x1 > in->x + in->w - pad_x || y0 < in->y + pad_y || y1 > in->y + in->h - pad_y)
			report("past its box", s, px, x0, y0, x1, y1, in);
	}
	void too_long(const char * s, int px, int got, int room) override
	{
		problems++;
		printf("  %-22s cut short at %dpx (%d for room %d): \"%s\"\n", screen.c_str(), px, got, room, s);
	}
	void report(const char * what, const char * s, int px, float x0, float y0, float x1, float y1, const Rect * in)
	{
		problems++;
		if (in != nullptr)
			printf("  %-22s %s: \"%s\" %dpx at %.0f,%.0f-%.0f,%.0f in box %.0f,%.0f %.0fx%.0f\n", screen.c_str(), what, s, px,
			       x0, y0, x1, y1, in->x, in->y, in->w, in->h);
		else
			printf("  %-22s %s: \"%s\" %dpx at %.0f,%.0f-%.0f,%.0f\n", screen.c_str(), what, s, px, x0, y0, x1, y1);
	}
};

Checks g_check;
Tex * g_frozen_tex;
std::string g_out;

// A shot's setup that did not reach the state the shot is for stops the run.
void need(bool ok, const char * what)
{
	if (!ok) {
		printf("SHOT SETUP FAILED: %s\n", what);
		exit(1);
	}
}

void shot(const char * name, const ui_view & v)
{
	g_px.assign(size_t(UI_W) * K * UI_H * K * 3, 0.0f);
	g_check.screen = name;
	g_check.boxes.clear();
	g_check.fills.clear();
	draw_screen(v);
	if (!write_png(g_out + "/" + name + ".png"))
		printf("  could not write %s.png\n", name);
}

// A made-up game picture: sky, hills and a sun, so the frozen frame and thumbnails look like something.
uint16_t g_thumb[CARDS + 1][THUMB_W * THUMB_H];
void fake_picture(uint16_t * out, int seed)
{
	for (int y = 0; y < THUMB_H; y++)
		for (int x = 0; x < THUMB_W; x++) {
			float hill = 70 + 14 * sinf(x * 0.05f + seed) + 8 * sinf(x * 0.13f + seed * 2);
			int r, g, b;
			if (y > hill) { r = 40 + seed * 20; g = 140; b = 50; }
			else { r = 90; g = 150 + y / 2; b = 230; }
			if ((x - 120 + seed * 25) * (x - 120 + seed * 25) + (y - 30) * (y - 30) < 140) { r = 250; g = 220; b = 60; }
			out[y * THUMB_W + x] = uint16_t((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
		}
}

Tex * frozen_from_thumb()
{
	Tex * t = new Tex{ THUMB_W, THUMB_H, 4, std::vector<uint8_t>(THUMB_W * THUMB_H * 4) };
	for (int i = 0; i < THUMB_W * THUMB_H; i++) {
		uint16_t c = g_thumb[CARDS][i];
		t->px[i * 4] = uint8_t((c >> 11) << 3);
		t->px[i * 4 + 1] = uint8_t(((c >> 5) & 63) << 2);
		t->px[i * 4 + 2] = uint8_t((c & 31) << 3);
		t->px[i * 4 + 3] = 255;
	}
	return t;
}

const time_t NOW = 1792242000; // 2026-10-17, a Saturday afternoon

pause_view base_pause()
{
	pause_view pv;
	memset(&pv, 0, sizeof(pv));
	pause_open(&pv.ui, 1);
	snprintf(pv.title, sizeof(pv.title), "Legend of Zelda, The - Majora's Mask");
	pause_autosave a = {};
	a.last_ok = NOW - 40;
	pv.autosave_lines = pause_autosave_lines(&a, NOW, 1, pv.autosave, &pv.autosave_red);
	pv.busy_card = -1;
	pv.now = NOW;
	pv.us = 1;
	pv.glyphs = INPUT_PRO;
	pv.now_thumb = g_thumb[CARDS];
	pv.now_gen = 1;
	const int status[CARDS] = { CARD_FILLED, CARD_EMPTY, CARD_FILLED, CARD_FILLED };
	for (int c = 0; c < CARDS; c++) {
		pv.ui.cards[c].status = status[c];
		pv.ui.cards[c].when = NOW - 3600 * (c + 1) * 7;
		pv.ui.cards[c].slot = c < CARD_SLOTS ? c + 1 : 2;
		pv.ui.cards[c].undo = c == CARD_UNDO ? UNDO_LOAD : 0;
		pv.thumb[c] = status[c] == CARD_FILLED ? g_thumb[c] : nullptr;
		pv.thumb_gen[c] = 1;
	}
	return pv;
}

ui_view base_view(int screen)
{
	static ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = screen;
	snprintf(v.title, sizeof(v.title), "Legend of Zelda, The - Majora's Mask");
	v.glyphs = INPUT_PRO;
	return v;
}

void shots_pause()
{
	static pause_view pv;
	ui_view v = base_view(UI_PAUSE);
	v.pause = &pv;

	pv = base_pause();
	shot("pause-menu", v);
	pv.ui.item = ITEM_EXIT;
	pause_exit_failed(&pv.ui);
	pause_autosave a = {};
	a.last_ok = NOW - 600;
	a.autosave_failed = 1;
	a.ingame_failed = NOW - 30;
	a.exit_failed = 1;
	pv.autosave_lines = pause_autosave_lines(&a, NOW, 1, pv.autosave, &pv.autosave_red);
	pv.ui.failure_shown = pv.autosave_red; // as pause_wiiu.c sets it
	shot("pause-menu-failed", v);
	pv.ui.cheats_on = 12; // the failed layout's third column: This Game's Settings, then Cheats with its count
	pv.ui.item = ITEM_CHEATS;
	shot("pause-menu-failed-cheats", v);

	pv = base_pause(); // cheats on for this game: the item names how many, heading the second column
	pv.ui.cheats_on = 2;
	shot("pause-menu-cheats", v);
	pv.ui.item = ITEM_CHEATS;
	shot("pause-menu-cheats-selected", v);

	pv = base_pause();
	pv.ui.screen = PAUSE_SLOTS;
	pv.ui.mode = SLOTS_SAVE;
	pv.ui.card = 1;
	shot("save-state", v);
	pv.ui.card = 0;
	snprintf(pv.ui.line, sizeof(pv.ui.line), "Saved to Slot 1");
	shot("save-state-saved", v);
	pv.ui.busy = 1;
	pv.busy_card = 2;
	pv.ui.card = 2;
	snprintf(pv.busy, sizeof(pv.busy), "Saving to Slot 3...");
	shot("save-state-busy", v);

	pv = base_pause();
	pv.ui.screen = PAUSE_SLOTS;
	pv.ui.mode = SLOTS_LOAD;
	pv.ui.card = 3;
	pv.ui.cards[1].status = CARD_DAMAGED;
	shot("load-state", v);
	pv.ui.card = 1;
	shot("load-state-damaged", v);

	const struct { const char * name; int ask, from, mode, card; } asks[] = {
		{ "ask-overwrite", ASK_OVERWRITE, PAUSE_SLOTS, SLOTS_SAVE, 0 },
		{ "ask-load", ASK_LOAD, PAUSE_SLOTS, SLOTS_LOAD, 2 },
		{ "ask-load-undo", ASK_LOAD, PAUSE_SLOTS, SLOTS_LOAD, 3 },
		{ "ask-delete", ASK_DELETE, PAUSE_SLOTS, SLOTS_LOAD, 0 },
		{ "ask-reset", ASK_RESET, PAUSE_MENU, SLOTS_SAVE, -1 },
		{ "ask-home", ASK_HOME, PAUSE_MENU, SLOTS_SAVE, -1 },
	};
	for (auto & k : asks) {
		pv = base_pause();
		pv.ui.screen = PAUSE_ASK;
		pv.ui.ask = k.ask;
		pv.ui.ask_from = k.from;
		pv.ui.mode = k.mode;
		pv.ui.ask_card = k.card;
		pv.ui.card = k.card < 0 ? 0 : k.card;
		pv.ui.focus = 1;
		shot(k.name, v);
	}
	pv = base_pause();
	pv.ui.screen = PAUSE_SLOTS;
	pv.ui.mode = SLOTS_SAVE;
	pause_fail(&pv.ui, "Couldn't save to Slot 2",
	           "The SD card is full or locked. Your game is fine and still paused. OUR-0201");
	shot("ask-failed", v);
}

std::vector<library_game> g_games;
std::vector<int> g_shown;
roms_view g_rv;
std::vector<Tex *> g_covers;

// The games: results/roms-ids.txt (file, tab, game id: the card's ROMs) when
// there is one, else a few made up. Covers from results/art.
void load_games()
{
	std::string list = read_file("../results/roms-ids.txt");
	const char * fallback = "Banjo-Kazooie (USA).z64\tBanjo-Kazooie-A4BF9306\nBlast Corps (USA) (Rev 1).z64\tBlast Corps-7C647E65\n"
	                        "Mario Kart 64 (USA).z64\tMARIOKART64-3E5055B6\n1080 Snowboarding (USA).z64\tnone\n";
	if (list.empty())
		list = fallback;
	size_t at = 0;
	while (at < list.size()) {
		size_t end = list.find('\n', at);
		if (end == std::string::npos)
			end = list.size();
		std::string line = list.substr(at, end - at);
		at = end + 1;
		size_t tab = line.find('\t');
		if (tab == std::string::npos)
			continue;
		library_game g;
		library_game_init(&g, line.substr(0, tab).c_str());
		g.readable = 1;
		g.known = 1;
		snprintf(g.rom.id, sizeof(g.rom.id), "%s", line.substr(tab + 1).c_str());
		g_games.push_back(g);
	}
	library_sort(g_games.data(), int(g_games.size()));
	g_covers.assign(g_games.size(), nullptr);
	g_shown.assign(g_games.size() + 1, 0); // and Search's card
	for (size_t i = 0; i < g_games.size(); i++) // a favorite with save states: its badge is the star, not the count
		if (strstr(g_games[i].title, "Banjo-Kazooie")) {
			g_games[i].favorite = 1;
			g_games[i].states = 2;
		}
	for (size_t i = 0; i < g_games.size(); i++)
		if (strstr(g_games[i].title, "Majora")) {
			g_games[i].autosave = NOW - 3600 * 5;
			g_games[i].autosave_ok = 1;
			g_games[i].states = 3;
		}
}

// The art slots as library_wiiu.c fills them: the selection and three each side.
void fill_art()
{
	int k = 0;
	for (int d = -3; d <= 3 && k < ROMS_ART; d++) {
		int at = g_rv.sel + d;
		if (at < 0 || at >= g_rv.count)
			continue;
		int game = g_rv.shown[at];
		if (game < 0) // Search's card
			continue;
		if (g_covers[game] == nullptr)
			g_covers[game] = load_image(std::string("../results/art/") + g_games[game].rom.id + ".png");
		Tex * c = g_covers[game];
		g_rv.art[k].game = c ? game : -1;
		g_rv.art[k].rgba = c ? c->px.data() : nullptr;
		g_rv.art[k].w = c ? c->w : 0;
		g_rv.art[k].h = c ? c->h : 0;
		g_rv.art[k].gen = 1 + game;
		k++;
	}
	for (; k < ROMS_ART; k++)
		g_rv.art[k].game = -1;
}

void roms_shot(const char * name, int category, const char * title, float slide)
{
	ui_view v = base_view(UI_ROMS);
	v.roms = &g_rv;
	g_rv.category = category;
	g_rv.count = library_show(g_games.data(), int(g_games.size()), category, g_shown.data());
	g_rv.sel = 0;
	for (int i = 0; i < g_rv.count; i++)
		if (g_rv.shown[i] >= 0 && strstr(g_games[g_rv.shown[i]].title, title))
			g_rv.sel = i;
	g_rv.pos = g_rv.sel - slide;
	fill_art();
	shot(name, v);
}

void shots_roms()
{
	load_games();
	memset(&g_rv, 0, sizeof(g_rv));
	g_rv.games = g_games.data();
	g_rv.shown = g_shown.data();
	g_rv.total = int(g_games.size());
	g_rv.now = NOW;
	g_rv.us = 1;
	g_rv.glyphs = INPUT_PRO;
	snprintf(g_rv.folder, sizeof(g_rv.folder), "SD card: /wiiu/our64/roms");
	library_categories(g_games.data(), int(g_games.size()), g_rv.has);
	roms_shot("roms-all", LIBRARY_ALL, "Majora", 0);
	{ // the cover beside the portrait while the game loads (Zach, 2026-10-20)
		ui_view v = base_view(UI_LOADING);
		v.roms = &g_rv;
		v.loading.game = -1;
		for (int g = 0; g < int(g_games.size()); g++)
			if (strstr(g_games[g].title, "Majora"))
				v.loading.game = g;
		Tex * c = v.loading.game < 0 ? nullptr :
			load_image(std::string("../results/art/") + g_games[v.loading.game].rom.id + ".png");
		g_rv.art[0].game = c ? v.loading.game : -1;
		g_rv.art[0].rgba = c ? c->px.data() : nullptr;
		g_rv.art[0].w = c ? c->w : 0;
		g_rv.art[0].h = c ? c->h : 0;
		g_rv.art[0].gen = 1000;
		if (v.loading.game >= 0)
			snprintf(v.title, sizeof(v.title), "%s", g_games[v.loading.game].title);
		snprintf(v.loading.step, sizeof(v.loading.step), "Reading the game");
		v.loading.progress = 0.4f;
		shot("loading-cover", v);
	}
	roms_shot("roms-all-sliding", LIBRARY_ALL, "Majora", 0.45f);
	roms_shot("roms-all-first", LIBRARY_ALL, "007", 0);
	roms_shot("roms-all-long-title", LIBRARY_ALL, "Master Quest", 0);
	roms_shot("roms-all-favorite", LIBRARY_ALL, "Banjo-Kazooie", 0);
	roms_shot("roms-favorites", LIBRARY_FAVORITES, "Banjo-Kazooie", 0);
	roms_shot("roms-letter-b", library_category_of("B"), "Banjo-Tooie", 0);
	g_rv.bar_focus = 1; // up from the covers: left/right move along the bar
	roms_shot("roms-bar", library_category_of("B"), "Banjo-Tooie", 0);
	g_rv.bar_focus = 0;
	// Search (2026-11-12): its card before a search, after one that found games, and after one that found none
	library_search_set("");
	g_rv.searched = 0;
	roms_shot("roms-search-card", LIBRARY_SEARCH, "\x01", 0);
	library_search_set("usa b");
	g_rv.searched = 1;
	roms_shot("roms-search-found", LIBRARY_SEARCH, "Blast", 0);
	roms_shot("roms-search-found-card", LIBRARY_SEARCH, "\x01", 0);
	library_search_set("xyzzy");
	roms_shot("roms-search-none", LIBRARY_SEARCH, "\x01", 0);
	theme_use_layout(LAYOUT_LIST);
	roms_shot("roms-list-search-none", LIBRARY_SEARCH, "\x01", 0);
	library_search_set("usa b");
	roms_shot("roms-list-search-found", LIBRARY_SEARCH, "Blast", 0);
	roms_shot("roms-list-search-found-card", LIBRARY_SEARCH, "\x01", 0);
	theme_use_layout(LAYOUT_COVERS);
	library_search_set("");
	g_rv.searched = 0;
	theme_use_layout(LAYOUT_LIST); // Settings > Theme > Our ROMs: List, as it was
	roms_shot("roms-list", LIBRARY_ALL, "Majora", 0);
	roms_shot("roms-list-sliding", LIBRARY_ALL, "Majora", 0.45f);
	roms_shot("roms-list-long-title", LIBRARY_ALL, "Master Quest", 0);
	g_rv.usb = 1; // the folder on a USB drive: Delete greyed, and X says why
	snprintf(g_rv.notice, sizeof(g_rv.notice), "On a USB drive: delete it on a computer");
	roms_shot("roms-list-delete-usb", library_category_of("M"), "Mario Kart", 0);
	g_rv.notice[0] = 0;
	g_rv.usb = 0;
	theme_use_layout(LAYOUT_COVERS);
	{ // HOME on Our ROMs asks first (Zach, 2026-10-19)
		ui_view v = base_view(UI_ROMS);
		v.roms = &g_rv;
		v.exit_ask = 1;
		v.exit_glyphs = INPUT_PRO;
		shot("roms-exit-ask", v);
		// a start-up check found a version: three buttons, Cancel focused (Zach, 2026-11-15)
		snprintf(v.ask_title, sizeof(v.ask_title), "Our64 1.3.0 is available");
		snprintf(v.ask_body, sizeof(v.ask_body), "Our64 restarts when it is done.");
		snprintf(v.ask_other, sizeof(v.ask_other), "Release notes");
		snprintf(v.ask_action, sizeof(v.ask_action), "Update");
		shot("roms-update-ask", v);
		v.exit_focus = 1;
		shot("roms-update-ask-notes", v);
		v.exit_focus = 0;
		v.ask_other[0] = 0;
		// X on a game: the same question box asks before it goes to the trash (Zach, 2026-10-25)
		snprintf(v.ask_title, sizeof(v.ask_title), "Delete Banjo-Kazooie?");
		snprintf(v.ask_body, sizeof(v.ask_body), "Its saves and save states stay.");
		snprintf(v.ask_action, sizeof(v.ask_action), "Delete");
		shot("roms-delete-ask", v);
	}
	g_games[0].readable = 0; // the first # game
	roms_shot("roms-unreadable", library_category_of("#"), "", 0);
	g_games[0].zip_r = ROMZIP_METHOD; // a zip Our64 can't open, the longest reason: says why, A stays on (OUR-0107)
	roms_shot("roms-zip-cant-open", library_category_of("#"), "", 0);
	g_games[0].zip_r = 0;
	theme_use_layout(LAYOUT_LIST); // in the list, and under a title on two lines
	for (library_game & g : g_games)
		if (strstr(g.title, "Mario Kart")) {
			const library_game keep = g;
			g.readable = 0;
			g.zip_r = ROMZIP_METHOD;
			roms_shot("roms-list-zip-cant-open", library_category_of("M"), "Mario Kart", 0);
			snprintf(g.title, sizeof(g.title), "Mario Kart 64 - Every Cup Unlocked (Hack)");
			roms_shot("roms-list-zip-cant-open-long-title", library_category_of("M"), "Mario Kart", 0);
			theme_use_layout(LAYOUT_COVERS);
			roms_shot("roms-zip-cant-open-long-title", library_category_of("M"), "Mario Kart", 0);
			g = keep;
		}
	theme_use_layout(LAYOUT_COVERS);
	g_rv.total = 0;
	roms_shot("roms-empty", LIBRARY_ALL, "", 0);
	g_rv.usb = 1; // an empty folder on a USB drive
	snprintf(g_rv.folder, sizeof(g_rv.folder), "USB drive OUR64 EXFAT: /ROMs/N64");
	roms_shot("roms-empty-usb", LIBRARY_ALL, "", 0);
	g_rv.missing = ROMS_NO_DRIVE; // the drive not plugged in: named by the label kept as it was picked; A opens the picker
	snprintf(g_rv.folder, sizeof(g_rv.folder), "USB drive OUR64 EXFAT: /ROMs/N64");
	roms_shot("roms-usb-missing", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_LIST);
	roms_shot("roms-list-usb-missing", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_COVERS);
	snprintf(g_rv.folder, sizeof(g_rv.folder), "USB drive: /ROMs/N64"); // a settings.cfg from before the label was kept
	roms_shot("roms-usb-missing-no-label", LIBRARY_ALL, "", 0);
	// a path of 120 characters, few spaces: whole, wrapped after its slashes
	snprintf(g_rv.folder, sizeof(g_rv.folder),
	         "USB drive OUR64 EXFAT: /Emulation/Nintendo64/No-Intro_2026-10/Every_cartridge_we_own_by_year/USA_and_Europe/Complete");
	roms_shot("roms-usb-missing-long", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_LIST);
	roms_shot("roms-list-usb-missing-long", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_COVERS);
	g_rv.usb = 0;
	g_rv.missing = ROMS_NO_FOLDER; // an SD folder deleted on a computer: its full path, whole
	snprintf(g_rv.folder, sizeof(g_rv.folder), "SD card: /Games/Nintendo 64/Every cartridge we own, by year/USA and Europe");
	roms_shot("roms-folder-missing", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_LIST);
	roms_shot("roms-list-folder-missing", LIBRARY_ALL, "", 0);
	theme_use_layout(LAYOUT_COVERS);
	g_rv.missing = ROMS_FOUND;
}

// A search's state as find_ui is told it, the hint and "every place" by
// cheatsearch's own rules (a Find a code shot never shows flags a search can't have).
const uint32_t RDRAM_8MB = 0x800000;
find_search search_of(int wide, int known, int can_undo, uint32_t count, int nmatch = 0, const find_match * m = nullptr)
{
	static csearch s;
	memset(&s, 0, sizeof(s));
	s.size = RDRAM_8MB;
	s.started = 1;
	s.wide = wide;
	s.known = known;
	s.can_undo = can_undo;
	s.count = count;
	return find_search{ 1, wide, known, can_undo, csearch_every(&s), csearch_hint(&s), count, nmatch, m };
}

// The cheats pages, in every state.
void shots_cheats()
{
	static cheats_view cv;
	static cheat_list l;
	static cheat_state st[16];
	memset(&cv, 0, sizeof(cv));
	cheats_free(&l);
	static const char db[] = "crc 635A2BFF-8B022326-C:45\ngn Super Mario 64 (U)\n cn Laps of Race\\Player 1\n"
	                         "  cd Picks how many laps\n  80000000 ???? 0001:\"1 Lap\",0002:\"2 Laps\",0003:\"3 Laps\",0005:\"5 Laps\",0009:\"9 Laps\",0063:\"99 Laps\"\n"
	                         " cn Start With Everything\n  F0000318 0040\n";
	static const char user[] = "Infinite Lives\n8033B21D 0064\n"
	                           "Have All 120 Stars And Every Key For The Castle Doors And The Big Star Door Too\n8020770B 00FF\n"
	                           "Moon Jump\n8833B1BD 0040\n"
	                           "Laps\n80000000 0001\n"
	                           "Broken\n80000000 00\n";
	cheats_db_game(&l, db, 0x635A2BFF, 0x8B022326, 0x45);
	cheats_user_parse(&l, user);
	st[0].on = 1; // Laps of Race: 5 Laps
	st[0].var = 3;
	st[2].on = 1;
	ui_view v = base_view(UI_CHEATS);
	v.cheats = &cv;
	snprintf(cv.game, sizeof(cv.game), "Super Mario 64");
	cv.glyphs = INPUT_PRO;
	cheats_ui_from from = { &l, st, "Super Mario 64 (USA).z64", "sd:/wiiu/our64/cheats/", 1, 1, 2314, 0, 0, 0 };
	cheats_ui_open(&cv.cheats, &from); // a search is open: on Find a new code..., the path under it
	shot("cheats-find-row", v);
	from.search_open = 0;
	cheats_ui_open(&cv.cheats, &from); // the first row: a variant at the right; in the panel its note and its choices, 5 Laps ringed
	shot("cheats", v);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1); // a game-start code
	shot("cheats-boot", v);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1); // a long name of the player's
	shot("cheats-long-name", v);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1); // a button code with no GameShark button set
	shot("cheats-button", v);
	cheats_ui_event(&cv.cheats, PEV_OK, -1);
	cheats_ui_done(&cv.cheats, CUF_CONFIG);
	shot("cheats-red", v);
	cheats_ui_open(&cv.cheats, &from);
	need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_NONE && cv.cheats.screen == CUS_VARIANT,
	     "cheats-variant: A puts the selection in the panel's choices"); // on 5 Laps, the row's mark quieter
	shot("cheats-variant", v);
	cheats_ui_open(&cv.cheats, &from);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
	cheats_ui_event(&cv.cheats, PEV_DOWN, -1); // the long name of the player's
	cheats_ui_event(&cv.cheats, PEV_DELETE, -1);
	shot("cheats-delete-ask", v);
	cheat_list none;
	memset(&none, 0, sizeof(none));
	cheats_ui_from empty = { &none, nullptr, "Legend of Zelda, The - Ocarina of Time (USA) (Rev 2).z64", "sd:/wiiu/our64/cheats/", 0, 0, 0, 0, 0, -1 };
	cheats_ui_open(&cv.cheats, &empty);
	snprintf(cv.game, sizeof(cv.game), "Legend of Zelda, The - Ocarina of Time"); // the game the file is named for
	shot("cheats-empty", v);
	snprintf(cv.game, sizeof(cv.game), "Super Mario 64");
	cv.page = CHEATS_PAGE_FIND;
	find_ui_from ff = { &l, 0, -1, nullptr };
	find_ui_open(&cv.find, &ff);
	shot("find", v);
	static find_match m[3] = { { 0x33B21D, 4, 5 }, { 0x33B400, 4, 4 }, { 0x3F0000, 99, 3 } };
	find_search fs = search_of(0, 1, 1, 3, 3, m);
	find_ui_status(&cv.find, &fs);
	cv.count_dim = 1;
	shot("find-during-blink", v);
	cv.count_dim = 0;
	find_ui_event(&cv.find, PEV_UP, -1);
	shot("find-resume-row", v);
	{ // before a step: Undo last step dimmed, selected, flashing after an A
		find_search first = fs;
		first.can_undo = 0;
		find_ui_status(&cv.find, &first);
		cv.find.row = FR_UNDO;
		cv.find.top = FR_DURING - CHEATS_SHOWN; // scrolled as far as it goes, Undo in view
		shot("find-undo-dimmed", v);
		find_ui_status(&cv.find, &fs);
	}
	cv.find.row = FR_SHOW;
	find_ui_event(&cv.find, PEV_OK, -1);
	shot("matches", v);
	find_ui_event(&cv.find, PEV_OK, -1);
	shot("matches-items", v);
	find_ui_event(&cv.find, PEV_DOWN, -1);
	find_ui_event(&cv.find, PEV_OK, -1);
	cv.find.runs = 1;
	shot("make-code", v);
	{ /* a 95-byte name (the keyboard's most): the row's value is cut, never over its label */
		const find_ui keep = cv.find;
		memset(cv.find.name, 0, sizeof(cv.find.name));
		snprintf(cv.find.name, sizeof(cv.find.name), "%s",
		         "Infinite Health For Player One In Every Level Of The Game Including The Bosses At The Very End!");
		cv.find.krow = MR_NAME;
		shot("make-code-long-name", v);
		cv.find = keep;
	}
	find_ui_event(&cv.find, PEV_BACK, -1);
	shot("make-code-discard", v);
	cv.page = CHEATS_PAGE_LIST;
	cheats_ui_open(&cv.cheats, &from);
	snprintf(cv.game, sizeof(cv.game), "Conker's Bad Fur Day (USA) Our Own Long Title");
	shot("cheats-long-title", v);
	snprintf(cv.game, sizeof(cv.game), "Super Mario 64");

	// Each panel line. A row is moved to by its index, as a player's presses would.
	auto select = [&](int row) {
		for (int i = 0; i < cheats_ui_rows(&cv.cheats) && cv.cheats.row != row; i++)
			cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
		need(cv.cheats.row == row, "Cheats: the row to select");
	};
	cheats_ui_open(&cv.cheats, &from);
	select(1); // a game-start code turned on mid-game
	need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_TOGGLE, "cheats-reset: A toggles");
	st[1].on = 1; // as the caller does once the write worked
	cheats_ui_done(&cv.cheats, CUF_OK);
	shot("cheats-reset", v);
	st[1].on = 0;
	cheats_ui_open(&cv.cheats, &from);
	select(2); // a code that was on, turned off mid-game
	need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_TOGGLE, "cheats-stays: A toggles");
	st[2].on = 0;
	cheats_ui_done(&cv.cheats, CUF_OK);
	shot("cheats-stays", v);
	st[2].on = 1;
	cheats_ui_open(&cv.cheats, &from);
	select(3); // 512 cheats on across the games: this one stays off
	need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_TOGGLE, "cheats-full: A toggles");
	cheats_ui_done(&cv.cheats, CUF_FULL);
	shot("cheats-full", v);
	cheats_ui_open(&cv.cheats, &from);
	select(5); // Delete when the player's file can't be written: the row stays, OUR-0207
	cheats_ui_event(&cv.cheats, PEV_DELETE, -1);
	cheats_ui_event(&cv.cheats, PEV_RIGHT, -1);
	need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_DELETE, "cheats-red-codes: the confirm's Delete");
	cheats_ui_done(&cv.cheats, CUF_CODES);
	shot("cheats-red-codes", v);
	cheats_ui_open(&cv.cheats, &from);
	select(6); // a code line the file can't read
	shot("cheats-bad-line", v);
	{ // Save code on Make a code, as the glue does: appended to the player's file, the list read again, the new code On
		static cheat_list al;
		static cheat_state ast[16];
		cheats_free(&al);
		cheats_db_game(&al, db, 0x635A2BFF, 0x8B022326, 0x45);
		cheats_user_parse(&al, (std::string(user) + "New code 1\n8033B21D 0004\n").c_str());
		memcpy(ast, st, sizeof(ast));
		ast[al.n - 1].on = 1;
		cheats_ui_from af = from;
		af.list = &al;
		af.state = ast;
		cheats_ui_open(&cv.cheats, &af);
		cheats_ui_added(&cv.cheats, &al, ast, al.n - 1);
		shot("cheats-added", v);
		cheats_free(&al);
	}
	{ // from Our ROMs (no Find a new code...): the last cheat's path, a standalone app's folder and a long file name, on two lines
		static cheat_list rl; // the last cheat readable, so its line is the path
		cheats_free(&rl);
		cheats_db_game(&rl, "crc 5354631C-03A2DEF0-C:45\ngn Legend of Zelda, The - Majora's Mask (U)\n cn Infinite Health\n  811EF6A6 0140\n"
		                    " cn Infinite Magic\n  801EF6A9 0060\n", 0x5354631C, 0x03A2DEF0, 0x45);
		cheats_user_parse(&rl, "Moon Jump\n8840A1F0 0040\nAll Masks\n801EF72C 003E\n");
		cheats_ui_from roms = from;
		roms.list = &rl;
		roms.paused = 0;
		roms.file = "Legend of Zelda, The - Majora's Mask (USA) (GameCube Edition) (Collector's Edition Disc).z64";
		roms.codes_dir = "sd:/wiiu/our64-apps/majoras-mask-collectors-edition/cheats/";
		cheats_ui_open(&cv.cheats, &roms);
		select(cheats_ui_rows(&cv.cheats) - 1);
		snprintf(cv.game, sizeof(cv.game), "Legend of Zelda, The - Majora's Mask");
		shot("cheats-path-roms", v);
		snprintf(cv.game, sizeof(cv.game), "Super Mario 64");
		cheats_free(&rl);
	}
	{ // a long name with both tags, and a cheat with 140 choices (Mupen's longest lists): the panel's choices scroll
		static cheat_list big;
		static cheat_state bst[4];
		cheats_free(&big);
		// a long note over the choices: cut at a word with "..." in the room they leave (R35)
		std::string db = "crc 635A2BFF-8B022326-C:45\ngn Super Mario 64 (U)\n cn Level Select\\Pick The Course To Start In\n"
		                 "  cd Starts the game in the course and star picked here, the next time a file is loaded from the castle. "
		                 "Turn it off before saving, or the save may start there every time. Some stars need others first.\n"
		                 "  80000000 ????";
		char one[48];
		for (int i = 1; i <= CHEATS_VARIANTS_MAX; i++) {
			snprintf(one, sizeof(one), "%s%04X:\"Course %d, Star %d\"", i == 1 ? " " : ",", i, (i - 1) / 7 + 1, (i - 1) % 7 + 1);
			db += one;
		}
		db += "\n";
		cheats_db_game(&big, db.c_str(), 0x635A2BFF, 0x8B022326, 0x45);
		cheats_user_parse(&big, "Moon Jump Anywhere In The Castle Grounds And Every Course\n8833B1BD 0040\nF0000318 0040\n");
		memset(bst, 0, sizeof(bst));
		bst[0].on = 1;
		bst[0].var = 69; // Course 10, Star 7
		cheats_ui_from bf = { &big, bst, "Super Mario 64 (USA).z64", "sd:/wiiu/our64/cheats/", 1, 0, 0, 1, 0, -1 };
		cheats_ui_open(&cv.cheats, &bf);
		select(1);
		shot("cheats-long-name-tags", v);
		select(0); // on the list: the panel's choices show the saved one (Course 10, Star 7) in view
		shot("cheats-variant-value", v);
		cheats_ui_event(&cv.cheats, PEV_OK, -1);
		need(cv.cheats.screen == CUS_VARIANT && cv.cheats.pick.count == CHEATS_VARIANTS_MAX + 1, "cheats-variant-long: the choices");
		shot("cheats-variant-long", v);
		for (int i = 0; i < 30; i++)
			cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
		shot("cheats-variant-long-scrolled", v);
		for (int i = 0; i < cv.cheats.pick.count && cv.cheats.pick.row < cv.cheats.pick.count - 1; i++)
			cheats_ui_event(&cv.cheats, PEV_DOWN, -1);
		need(cv.cheats.pick.row == cv.cheats.pick.count - 1, "cheats-variant-long-end: the last variant");
		shot("cheats-variant-long-end", v);
		cheats_free(&big);
	}
	{ // Mario Kart 64's "Have Bonus Mode and All Gold Cups" (0000:"Off",00FF:"On"): a plain cheat, On/Off with A, no choices
		static cheat_list mk;
		static cheat_state mst[4];
		cheats_free(&mk);
		cheats_db_game(&mk, "crc 3E5055B6-2E92DA52-C:45\ngn Mario Kart 64 (U)\n cn Have Bonus Mode and All Gold Cups\n"
		                    "  50000401 0000\n  8018ED10 ???? 0000:\"Off\",00FF:\"On\"\n cn Always Have Lap 1 Time\n  8118CB9C 0000\n",
		                    0x3E5055B6, 0x2E92DA52, 0x45);
		memset(mst, 0, sizeof(mst));
		cheats_ui_from mf = { &mk, mst, "Mario Kart 64 (USA).z64", "sd:/wiiu/our64/cheats/", 1, 0, 0, 0, 0, -1 };
		cheats_ui_open(&cv.cheats, &mf);
		snprintf(cv.game, sizeof(cv.game), "Mario Kart 64");
		char value[CHEATS_VALUE_MAX];
		cheats_ui_row(&cv.cheats, 0, nullptr, 0, nullptr, 0, value, sizeof(value));
		need(cv.cheats.row == 0 && cv.cheats.pick.count == 0 && !strcmp(value, "Off"), "cheats-bonus-plain: Off, no choices");
		need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_VARIANT && cv.cheats.act.on == 1, "cheats-bonus-plain: A turns it on");
		mst[0].on = 1; // as the caller does once the write worked
		mst[0].var = cv.cheats.act.var;
		cheats_ui_done(&cv.cheats, CUF_OK);
		cheats_ui_row(&cv.cheats, 0, nullptr, 0, nullptr, 0, value, sizeof(value));
		need(!strcmp(value, "On") && cv.cheats.screen == CUS_LIST, "cheats-bonus-plain: On");
		shot("cheats-bonus-plain", v);
		snprintf(cv.game, sizeof(cv.game), "Super Mario 64");
		cheats_free(&mk);
	}
	{ // Hexen 64's "Always Have\\Quietus,Wraithverge,Bloodscourge\\Player 1": a word wider than the panel, broken after a ","
		static cheat_list hx;
		static cheat_state hst[2];
		cheats_free(&hx);
		cheats_db_game(&hx, "crc 9CAB6AEA-87C61C00-C:45\ngn Hexen (U)\n cn Always Have\\Quietus,Wraithverge,Bloodscourge\\Player 1\n"
		                    "  8013DB7B 00FF\n", 0x9CAB6AEA, 0x87C61C00, 0x45);
		memset(hst, 0, sizeof(hst));
		cheats_ui_from hf = { &hx, hst, "Hexen (USA).z64", "sd:/wiiu/our64/cheats/", 1, 0, 0, 0, 0, -1 };
		cheats_ui_open(&cv.cheats, &hf);
		snprintf(cv.game, sizeof(cv.game), "Hexen");
		shot("cheats-long-word", v);
		// a ROM named with underscores, from Our ROMs: its file name has no space, broken after a "_" or "-", never cut (R35)
		hf.paused = 0;
		hf.file = "Legend_of_Zelda_The_-_Majoras_Mask_(USA)_(GameCube_Edition).z64";
		cheats_ui_open(&cv.cheats, &hf);
		need(cv.cheats.row == cheats_ui_rows(&cv.cheats) - 1, "cheats-path-underscore: the last row, its line the path");
		snprintf(cv.game, sizeof(cv.game), "Legend of Zelda, The - Majora's Mask");
		shot("cheats-path-underscore", v);
		snprintf(cv.game, sizeof(cv.game), "Super Mario 64");
		cheats_free(&hx);
	}
	{ // a long title, a note, a two-line line ("What it changed stays ...") and the choices: the title gives up a line so the note keeps one
		static cheat_list sq;
		static cheat_state sst[2];
		cheats_free(&sq);
		cheats_db_game(&sq, "crc 635A2BFF-8B022326-C:45\ngn Super Mario 64 (U)\n cn Laps of Race For Every Player In The Grand Prix\\Player 1\n"
		                    "  cd Picks how many laps each race of the Grand Prix runs, for every player\n"
		                    "  80000000 ???? 0001:\"1 Lap\",0002:\"2 Laps\",0003:\"3 Laps\",0005:\"5 Laps\",0009:\"9 Laps\"\n",
		                    0x635A2BFF, 0x8B022326, 0x45);
		memset(sst, 0, sizeof(sst));
		sst[0].on = 1;
		sst[0].var = 3; // 5 Laps
		cheats_ui_from sf = { &sq, sst, "Super Mario 64 (USA).z64", "sd:/wiiu/our64/cheats/", 1, 0, 0, 0, 0, -1 };
		cheats_ui_open(&cv.cheats, &sf);
		cheats_ui_event(&cv.cheats, PEV_OK, -1);
		for (int i = 0; i < 8 && cv.cheats.pick.row > 0; i++)
			cheats_ui_event(&cv.cheats, PEV_UP, -1);
		need(cheats_ui_event(&cv.cheats, PEV_OK, -1) == CUA_VARIANT && cv.cheats.act.on == 0, "cheats-note-squeezed: Off from the choices");
		sst[0].on = 0;
		cheats_ui_done(&cv.cheats, CUF_OK);
		char line[CHEATS_LINE_MAX];
		need(cheats_ui_line(&cv.cheats, line, sizeof(line), nullptr) == CUL_STAYS, "cheats-note-squeezed: the stays line");
		shot("cheats-note-squeezed", v);
		cheats_free(&sq);
	}

	// Find a code's states
	cv.page = CHEATS_PAGE_FIND;
	find_ui_open(&cv.find, &ff);
	find_ui_done(&cv.find, CUF_MEMORY); // the search could not get its memory: the page as before a search
	shot("find-no-memory", v);
	find_ui_open(&cv.find, &ff);
	find_ui_keyboard_failed(&cv.find);
	shot("find-keyboard-failed", v);
	find_ui_open(&cv.find, &ff);
	cv.find.row = FR_KNOWN;
	need(find_ui_event(&cv.find, PEV_OK, -1) == FUA_TYPE, "find-refused-small: the keyboard"); // a number past Small's limit
	need(find_ui_typed(&cv.find, "300") == FUA_TYPE, "find-refused-small: refused, the keyboard again");
	shot("find-refused-small", v);
	const struct { const char * name; int wide, known, hint; } nones[] = { // no matches: the hint by how the search started
		{ "find-none-large", 0, 1, CSH_LARGE }, { "find-none-unknown", 1, 1, CSH_UNKNOWN }, { "find-none-start-over", 0, 0, CSH_START_OVER } };
	for (auto & k : nones) {
		find_search z = search_of(k.wide, k.known, 1, 0);
		need(z.hint == k.hint, k.name);
		find_ui_open(&cv.find, &ff);
		find_ui_status(&cv.find, &z);
		shot(k.name, v);
	}
	{
		find_search z = search_of(0, 0, 1, 0);
		find_ui_open(&cv.find, &ff);
		find_ui_status(&cv.find, &z);
		cv.find.row = FR_SHOW; // Show matches at 0: dimmed
		cv.find.top = FR_SHOW - (CHEATS_SHOWN - 1);
		shot("find-show-dimmed-none", v);
		find_search many = search_of(1, 0, 1, RDRAM_8MB / 2); // a Large search after a step that kept every place: past 50
		find_ui_status(&cv.find, &many);
		cv.find.row = FR_SHOW;
		cv.find.top = FR_SHOW - (CHEATS_SHOWN - 1);
		shot("find-show-dimmed-many", v);
		find_search every = search_of(1, 0, 0, RDRAM_8MB / 2); // started without a value, no step yet
		need(every.every, "find-every: every place matches");
		find_ui_status(&cv.find, &every);
		shot("find-every", v);
		static find_match one_m[1] = { { 0x33B21D, 4, 5 } };
		find_search one = search_of(0, 1, 1, 1, 1, one_m);
		find_ui_status(&cv.find, &one);
		shot("find-one", v);
	}
	find_ui_open(&cv.find, &ff); // Matches: Set it now, then the line
	find_ui_status(&cv.find, &fs);
	cv.find.row = FR_SHOW;
	find_ui_event(&cv.find, PEV_OK, -1);
	find_ui_event(&cv.find, PEV_OK, -1); // the first match's items, Set it now
	need(find_ui_event(&cv.find, PEV_OK, -1) == FUA_TYPE && find_ui_typed(&cv.find, "99") == FUA_SET, "matches-set: Set it now 99");
	{
		static find_match set_m[3] = { { 0x33B21D, 99, 5 }, { 0x33B400, 4, 4 }, { 0x3F0000, 99, 3 } };
		find_search after = fs;
		after.match = set_m;
		find_ui_status(&cv.find, &after);
		shot("matches-set", v);
	}
	find_ui_open(&cv.find, &ff); // Make a code: a refused name, the SD card's failure
	find_ui_status(&cv.find, &fs);
	cv.find.row = FR_SHOW;
	find_ui_event(&cv.find, PEV_OK, -1);
	find_ui_event(&cv.find, PEV_OK, -1);
	find_ui_event(&cv.find, PEV_DOWN, -1);
	find_ui_event(&cv.find, PEV_OK, -1);
	need(cv.find.screen == FS_MAKE, "make-code-red: Make a code");
	cv.find.krow = MR_SAVE;
	need(find_ui_event(&cv.find, PEV_OK, -1) == FUA_SAVE, "make-code-red: Save code");
	find_ui_done(&cv.find, CUF_CODES);
	shot("make-code-red", v);
	cv.find.krow = MR_SAVE;
	need(find_ui_event(&cv.find, PEV_OK, -1) == FUA_SAVE, "make-code-name-refused: Save code again");
	find_ui_done(&cv.find, CUF_OK);
	need(find_ui_name_refused(&cv.find) == FUA_TYPE, "make-code-name-refused: refused");
	shot("make-code-name-refused", v);
	cv.page = CHEATS_PAGE_LIST;
}

void shots_setup()
{
	static setup_view sv;
	ui_view v = base_view(UI_SETUP);
	v.setup = &sv;
	memset(&sv, 0, sizeof(sv));
	sv.glyphs = INPUT_PRO;
	sv.screen = SETUP_SETTINGS;
	settings_open(&sv.settings);
	shot("settings", v);
	sv.settings.row = SET_GAMES;
	shot("settings-games", v);
	sv.settings.row = SET_UPDATE; // a start-up check found a version: the row says so
	snprintf(sv.settings.update, sizeof(sv.settings.update), "1.3.0");
	shot("settings-update-available", v);
	sv.settings.row = SET_CONTROLLERS;
	shot("settings-update-available-elsewhere", v);
	sv.settings.update[0] = 0;
	sv.screen = SETUP_UPDATE; // Settings > Update
	upd_open(&sv.update, 1, 0);
	shot("update", v); // before a check: notes and shaders greyed
	sv.update.state = UPS_CHECKING;
	shot("update-checking", v);
	upd_found(&sv.update, "", 0, 0, 0, 1);
	shot("update-current", v);
	upd_found(&sv.update, "1.3.0", 5035712 + 80000, 1, 12000000, 1);
	shot("update-available", v);
	sv.update.row = UPD_NOTES;
	shot("update-notes-row", v);
	sv.update.row = UPD_SHADERS;
	shot("update-shaders-off", v);
	{ // A on it: the warning first, with about how long (Zach, 2026-11-15)
		v.exit_ask = 1;
		v.exit_glyphs = INPUT_PRO;
		snprintf(v.ask_title, sizeof(v.ask_title), "Include shaders?");
		upd_shaders_warning(&sv.update, v.ask_body, sizeof(v.ask_body));
		snprintf(v.ask_action, sizeof(v.ask_action), "Include");
		shot("update-shaders-ask", v);
		v.exit_ask = 0;
		v.ask_title[0] = 0;
	}
	upd_shaders_on(&sv.update);
	shot("update-shaders-on", v);
	sv.update.row = UPD_AUTO;
	shot("update-auto", v);
	sv.update.row = UPD_SHADERS;
	upd_found(&sv.update, "1.3.0", 5035712 + 80000, 0, 0, 1); // no new shaders: greyed and off
	shot("update-shaders-none", v);
	sv.update.row = UPD_ACTION;
	upd_found(&sv.update, "", 0, 1, 12000000, 1); // the app is the newest, its shaders are not on the card
	upd_shaders_on(&sv.update);
	shot("update-shaders-alone", v);
	snprintf(sv.line, sizeof(sv.line), "Check the console's date and time. OUR-0413");
	upd_open(&sv.update, 1, 0);
	shot("update-failed", v);
	snprintf(sv.line, sizeof(sv.line), "Couldn't save to the SD card: check its lock switch or free space. OUR-0206");
	shot("update-failed-card", v);
	sv.line[0] = 0;
	upd_open(&sv.update, 1, 1); // from a paused game: the action is off
	upd_found(&sv.update, "1.3.0", 5035712, 0, 0, 1);
	snprintf(sv.game, sizeof(sv.game), "Super Mario 64");
	shot("update-paused", v);
	sv.game[0] = 0;
	{ // Release notes: a 1.3.1 made up over 1.3.0's draft, as update_release_notes makes them for 1.3.0
		static const char notes[] =
			"\x01""Our64 1.3.1\n"
			"Bug Fixes\n"
			"\n"
			"\xE2""\x80""\xA2"" Fighting Force: the health bar no longer fills the screen in level\n"
			"  1.3.\n"
			"\xE2""\x80""\xA2"" Example Game: a second fix, long enough to take two lines on the\n"
			"  page.\n"
			"\n"
			"\x02""You have 1.3.0\n"
			"\x01""Our64 1.3.0\n"
			"New Fantastic Amazing Features\n"
			"\n"
			"Auto Update from inside Our64. Settings > Update checks GitHub for a\n"
			"newer Our64 and installs it. Our64 restarts by itself when it is done.\n"
			"\n"
			"\xE2""\x80""\xA2"" Release notes: read what the new version changes before you\n"
			"  update.\n"
			"\xE2""\x80""\xA2"" Include shaders: also download the new version's pre-built\n"
			"  shaders. It is off each time, because it takes several minutes and\n"
			"  isn't always necessary. Our64 tells you about how long before it\n"
			"  starts.\n"
			"\xE2""\x80""\xA2"" Check automatically: on by default. Our64 checks quietly when it\n"
			"  starts and asks once per new version. Turn it off and Our64 checks\n"
			"  only when you ask.\n"
			"\n"
			"1.3.0 is the first version with the updater, so this time install it\n"
			"from the zip (see Install below). From 1.3.0 on, Settings > Update\n"
			"does it.\n"
			"\n"
			"Native resolution. Game options > Resolution has a third choice,\n"
			"Native: the game draws at the N64's own resolution, most often\n"
			"320x240, and the picture is enlarged after. Some games look right only\n"
			"this way, such as Automobili Lamborghini's letters and F-1 World Grand\n"
			"Prix's menus (#40).\n"
			"\n"
			"Fixes for ROM hacks. Game options > Fixes lets you select specific\n"
			"base game fixes to apply to any other ROM. This allows ROM hacks that\n"
			"are not identified by the system to apply their necessary specific\n"
			"fixes.\n"
			"\n"
			"Covers for changed ROMs. Covers are now also looked up by game code\n"
			"and by title, so more translated, patched and differently dumped ROMs\n"
			"get one (#41). Settings > Games > Match changed ROMs (off by default)\n"
			"applies to your entire library of hacks and translations with the\n"
			"original game's cover, and Game options > Cover > Original game's\n"
			"cover does it for just the selected game.\n"
			"\n"
			"Bug Fixes\n"
			"\n"
			"\xE2""\x80""\xA2"" Turok: Rage Wars saves to its Controller Pak and still rumbles\n"
			"  (#33).\n"
			"\xE2""\x80""\xA2"" Rayman 2 no longer freezes (#43).\n"
			"\xE2""\x80""\xA2"" Donkey Kong 64 runs at the N64's speed in the DK Rap and speeds up\n"
			"  gameplay in general (#28).\n"
			"\xE2""\x80""\xA2"" Yoshi's Story runs at full speed on its stages (#25).\n"
			"\xE2""\x80""\xA2"" Fighting Force: the floors are drawn right (#42).\n"
			"\xE2""\x80""\xA2"" Castlevania & Legacy of Darkness: the menus, torches, and other\n"
			"  texel issues are fixed, and the cursor on Player Select no longer\n"
			"  hides the portrait under it.\n"
			"\xE2""\x80""\xA2"" Dr. Mario 64: the screen no longer flashes black at each pill\n"
			"  throw (#46).\n"
			"\xE2""\x80""\xA2"" Pokemon Stadium: no more constant static in the sound (#48).\n"
			"\xE2""\x80""\xA2"" Nightmare Creatures runs smoothly now (#39).\n"
			"\n"
			"\tGame\t1.2.0\t1.3.0\n"
			"\tDK64, DK Rap\t20-26 fps\t30 fps\n"
			"\tYoshi's Story\t42-55 fps\t57-60 fps\n"
			"\tNightmare Creatures\t8-11 fps\t37-40 fps\n";
		sv.screen = SETUP_NOTES;
		notes_open(&sv.notes, "1.3.1", notes);
		shot("notes", v);
		notes_event(&sv.notes, NEV_OLDER, -1);
		shot("notes-yours", v);
		notes_event(&sv.notes, PEV_DOWN, -1);
		notes_event(&sv.notes, PEV_RIGHT, -1);
		shot("notes-scrolled", v);
		for (int i = 0; i < 8; i++)
			notes_event(&sv.notes, PEV_RIGHT, -1);
		shot("notes-end", v);
	}
	{ // Release notes from Markdown, as update_release_notes makes them from 1.3.1 on: headings, bold, italic, code
		static const char json[] =
			"[{\"tag_name\":\"v1.3.2\",\"body\":\"New Features\\n---\\n\\n"
			"**Styled release notes.** Bold, *italic* and `code` show on this page.\\n\\n"
			"Bug Fixes\\n---\\n\\n"
			"- **GoldenEye X**: the 3rd and 4th player screens are no longer black (#23).\\n"
			"- **Paper Mario**: _see-through_ textures fixed; log in `sd:/wiiu/our64/player-log.txt`.\\n"
			"- **Armorines**: full speed (59-60 VI/s, was 36-57), and a line long enough to wrap **in bold across the cut** here.\\n\"},"
			"{\"tag_name\":\"v1.3.1\",\"body\":\"Bug Fixes\\n---\\n\\n- **Goldfinger 64**: levels load quickly.\\n\"},"
			"{\"tag_name\":\"v1.3.0\",\"body\":\"Bug Fixes\\n---\\n\\n- **Rayman 2** no longer freezes (#43).\\n\"}]";
		static char notes[8192];
		update_release_notes(json, "1.3.2", notes, sizeof(notes), 600); // paragraphs whole, as update_wiiu.c; the page cuts them
		sv.screen = SETUP_NOTES;
		notes_open(&sv.notes, "1.3.2", notes);
		shot("notes-styled", v);
		notes_event(&sv.notes, PEV_RIGHT, -1);
		shot("notes-styled-next", v);
	}
	upd_open(&sv.update, 1, 0);
	upd_found(&sv.update, "1.3.0", 5035712, 1, 12000000, 1);
	upd_shaders_on(&sv.update);
	sv.update.running = 1;
	sv.screen = SETUP_UPDATING; // A on Update to 1.3.0: its own screen, like Fetch covers
	upd_progress(&sv.update, USTEP_APP, 0, 0);
	shot("updating-connecting", v);
	upd_progress(&sv.update, USTEP_APP, 3250586, 5035712);
	shot("updating-app", v);
	upd_progress(&sv.update, USTEP_SHADERS, 6000000, 12000000);
	shot("updating-shaders", v);
	upd_progress(&sv.update, USTEP_UNPACK, 120, 440);
	shot("updating-unpack", v);
	upd_progress(&sv.update, USTEP_INSTALL, 0, 0);
	shot("updating-install", v);
	sv.update.running = 0;
	sv.screen = SETUP_SETTINGS;
	sv.screen = SETUP_PICTURE; // Settings > Picture
	picture_open(&sv.picture, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	shot("picture", v);
	sv.picture.row = PIC_SHADER;
	sv.picture.pick[PIC_SHADER] = SHADER_CRT;
	shot("picture-shader-crt", v);
	picture_open(&sv.picture, MODE_GAMEPAD, PICTURE_43, SHADER_OFF, 0, 480, 1);
	sv.picture.row = PIC_SHADER;
	sv.picture.pick[PIC_SHADER] = SHADER_SCANLINES; // greyed: TV only
	shot("picture-shader-gamepad-only", v);
	picture_open(&sv.picture, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	sv.picture_own = 1; // from a game with picture settings of its own: the warning, over what A did
	snprintf(sv.line, sizeof(sv.line), "Shape: 4:3");
	shot("picture-own", v);
	sv.picture_own = 0;
	sv.line[0] = 0;
	sv.picture.row = PIC_RES; // Resolution (2026-11-27): the fifth row, 720p picked asks first
	sv.picture.pick[PIC_RES] = 2;
	shot("picture-resolution-pick", v);
	v.exit_ask = 1;
	v.exit_glyphs = INPUT_PRO;
	snprintf(v.ask_title, sizeof(v.ask_title), "Use 720p by default?");
	snprintf(v.ask_body, sizeof(v.ask_body), "Many games slow down or stutter with it.");
	snprintf(v.ask_action, sizeof(v.ask_action), "Use 720p");
	shot("picture-resolution-ask", v);
	v.exit_ask = 0;
	v.ask_title[0] = 0;
	picture_applied(&sv.picture);
	snprintf(sv.line, sizeof(sv.line), "Resolution: 720p");
	shot("picture-resolution", v);
	sv.line[0] = 0;
	{ // This Game's Settings (X on a game, or the pause menu) and its pages of choices
		static const char * const cover[3] = { "Fetched cover", "Choose an image", "Original game's cover" };
		snprintf(sv.game, sizeof(sv.game), "Super Mario 64");
		sv.screen = SETUP_OPTIONS;
		options_open(&sv.options, 0, COVER_FETCHED, 1, 0, 0);
		options_cheats(&sv.options, 7, 2);
		shot("options", v);
		sv.options.fixes = "Super Smash Bros.";
		sv.options.row = OPT_FIXES;
		shot("options-fixes", v);
		sv.options.fixes = nullptr; // Super Mario 64's own: Auto
		sv.options.row = OPT_CHEATS; // the Cheats row selected: how many are on
		shot("options-cheats", v);
		options_cheats(&sv.options, 0, 0);
		shot("options-cheats-none", v);
		options_open(&sv.options, 1, COVER_CUSTOM, 1, 1, 0);
		sv.options.row = OPT_DELETE;
		shot("options-usb-delete", v);
		options_open(&sv.options, 1, COVER_NONE, 0, 0, 1);
		options_cheats(&sv.options, 7, 0);
		shot("options-paused", v);
		sv.options.row = OPT_FIXES;
		shot("options-paused-fixes", v);
		sv.screen = SETUP_GAMEPIC; // This Game's Settings > Picture: Default first in each row
		gamepic_open(&sv.gamepic, -1, PICTURE_WIDE, -1, SHADER_CRT, GAMEOPT_DEFAULT, 1, 0);
		shot("options-picture", v);
		sv.gamepic.row = PIC_SCREEN;
		sv.gamepic.pick[PIC_SCREEN] = 2;
		shot("options-picture-pick", v);
		gamepic_open(&sv.gamepic, -1, PICTURE_WIDE, -1, SHADER_CRT, GAMEOPT_NATIVE, 1, 0);
		sv.gamepic.row = PIC_RES; // its own Resolution: Default, Native, 480p, 720p
		sv.gamepic.pick[PIC_RES] = 3;
		shot("options-picture-resolution", v);
		v.exit_ask = 1; // in a running game: 720p's warning and the restart
		snprintf(v.ask_title, sizeof(v.ask_title), "Use 720p for this game?");
		snprintf(v.ask_body, sizeof(v.ask_body), "Many games slow down or stutter with it. The game restarts now.");
		snprintf(v.ask_action, sizeof(v.ask_action), "Use 720p");
		shot("options-picture-resolution-ask", v);
		v.exit_ask = 0;
		v.ask_title[0] = 0;
		{ // a game with a widescreen cheat: Shape's 4th column, "16:9 widescreen cheat", in use
			char game[sizeof(sv.game)];
			snprintf(game, sizeof(game), "%s", sv.game);
			snprintf(sv.game, sizeof(sv.game), "Mario Kart 64");
			gamepic_open(&sv.gamepic, -1, GAMEOPT_SHAPE_CHEAT, -1, -1, GAMEOPT_DEFAULT, 1, 1);
			sv.gamepic.row = PIC_SHAPE;
			shot("game-picture-wide-cheat", v);
			// a version without restore codes, Shape put back to Default in a running
			// game: the line run_gamepic's GPACT_SET writes (cheats_wiiu_shape returned 1), in place of the title
			snprintf(sv.game, sizeof(sv.game), "Star Fox 64");
			gamepic_open(&sv.gamepic, -1, -1, -1, -1, GAMEOPT_DEFAULT, 1, 1);
			sv.gamepic.row = PIC_SHAPE;
			snprintf(sv.line, sizeof(sv.line), "Takes effect after Reset game");
			shot("game-picture-wide-cheat-reset", v);
			sv.line[0] = 0;
			snprintf(sv.game, sizeof(sv.game), "%s", game);
		}
		{ // the cover picker: folders, then PNG files, the selected one's picture at the right
			static uint8_t pic[64 * 90 * 4];
			for (unsigned k = 0; k < sizeof(pic); k += 4) { pic[k] = 200; pic[k + 1] = 60; pic[k + 2] = 40; pic[k + 3] = 255; }
			sv.screen = SETUP_BROWSE;
			browse_open(&sv.browse);
			sv.browse.files = 1;
			sv.browse.depth = 2;
			snprintf(sv.browse.path, sizeof(sv.browse.path), "sd:/covers");
			browse_entered(&sv.browse, 0);
			browse_add(&sv.browse, "Hacks", "sd:/covers/Hacks", 0);
			browse_add_file(&sv.browse, "Super Mario 64 - The Green Comet (v1.0.1).png", "sd:/covers/a.png");
			browse_add_file(&sv.browse, "Mario Kart 64 Amped Up.png", "sd:/covers/b.png");
			sv.browse.row = 1;
			sv.preview_rgba = pic; sv.preview_w = 64; sv.preview_h = 90; sv.preview_gen = 1;
			shot("options-cover-picker", v);
			sv.preview_rgba = nullptr;
			sv.browse.files = 0;
		}
		sv.screen = SETUP_CHOICE;
		snprintf(sv.game, sizeof(sv.game), "Super Mario 64");
		choice_open(&sv.choice, "COVER", "A PNG image from the SD card or a USB drive", cover, 3, 0);
		shot("options-cover", v);
		{ // This Game's Settings > Fixes: Auto, then the games A to Z, a list that scrolls
			static const char * names[CHOICES_MAX];
			int n = 0;
			names[n++] = "Auto";
			for (int i = 0; i < fixes_count(); i++)
				names[n++] = fixes_at(i)->title;
			snprintf(sv.game, sizeof(sv.game), "Smash Remix");
			choice_open(&sv.choice, "FIXES", nullptr, names, n, 0);
			shot("options-fixes-auto", v);
			choice_open(&sv.choice, "FIXES", nullptr, names, n, fixes_find("NALE") + 1);
			shot("options-fixes-list", v);
			choice_open(&sv.choice, "FIXES", nullptr, names, n, n - 1);
			shot("options-fixes-end", v);
		}
		sv.game[0] = 0;
	}
	sv.screen = SETUP_THEME; // Settings > Theme
	look_open(&sv.look, theme_comrade() ? THEME_COMRADE : THEME_STANDARD, LAYOUT_COVERS);
	shot("theme", v);
	snprintf(sv.line, sizeof(sv.line), "Colors: Comrade"); // what A just applied, under the header
	shot("theme-applied", v);
	sv.line[0] = 0;
	sv.look.row = LOOK_LAYOUT;
	sv.look.pick[LOOK_LAYOUT] = LAYOUT_LIST;
	shot("theme-layout", v);
	sv.screen = SETUP_GAMES; // Settings > Games: no game read as it opens
	games_open(&sv.games, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	shot("games", v);
	// one line: a long path loses its middle, the drive and the last folder stay
	games_open(&sv.games, "USB drive OUR64 EXFAT: /Emulation/Nintendo64/No-Intro_2026-10/Every_cartridge_we_own_by_year/USA", 1, START_RECENT, 0);
	shot("games-usb-long", v);
	games_open(&sv.games, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	sv.games.row = GAMES_COVERS;
	shot("games-covers", v);
	sv.games.row = GAMES_MATCH; // Match changed ROMs: Off by default, A switches it
	shot("games-match", v);
	sv.games.row = GAMES_RESUME; // Auto-Resume: On or Off, A switches it (off asks first)
	shot("games-auto-resume", v);
	v.exit_ask = 1; // A on it while On: the question first, Cancel focused
	v.exit_glyphs = INPUT_PRO;
	snprintf(v.ask_title, sizeof(v.ask_title), "Are you sure?");
	snprintf(v.ask_body, sizeof(v.ask_body), "You will lose all your current Auto-Saves.");
	snprintf(v.ask_action, sizeof(v.ask_action), "Turn Off");
	shot("games-auto-resume-ask", v);
	v.exit_ask = 0;
	v.ask_title[0] = 0;
	sv.screen = SETUP_DELETING; // Turn Off: the Auto-Saves go, with progress
	sv.deleting_done = 37;
	sv.deleting_total = 94;
	shot("games-auto-resume-deleting", v);
	sv.screen = SETUP_GAMES;
	sv.games.auto_resume = 0;
	snprintf(sv.line, sizeof(sv.line), "Auto-Resume off. Auto-Saves deleted.");
	shot("games-auto-resume-off", v);
	sv.line[0] = 0;
	sv.games.auto_resume = 1;
	sv.games.row = GAMES_START;
	shot("games-start-on", v);
	sv.screen = SETUP_START; // A on Start on: its own page, the tab in use ticked
	start_open(&sv.start, START_RECENT);
	shot("start-on", v);
	sv.start.row = START_FAVORITES;
	shot("start-on-favorites", v);
	sv.screen = SETUP_GAMES;
	sv.games.row = GAMES_COVERS;
	sv.screen = SETUP_FETCH; // A on Fetch covers: its own screen, like the loading screen
	games_reading(&sv.games, 120, 340); // the headers not read yet, first
	shot("games-fetch-reading", v);
	games_fetching(&sv.games, 12, 40);
	shot("games-fetching", v);
	sv.screen = SETUP_GAMES;
	games_fetched(&sv.games); // the fetch ended: what it did, under the header
	covers_summary(COVERS_OK, 0, 9, 3, 0, sv.line, sizeof(sv.line));
	shot("games-fetched", v);
	covers_summary(COVERS_NO_NETWORK, 0, 0, 0, 0, sv.line, sizeof(sv.line));
	shot("games-no-network", v);
	covers_summary(COVERS_OK, 0, 0, 0, 0, sv.line, sizeof(sv.line)); // no game without a cover: straight back
	shot("games-none-missing", v);
	sv.line[0] = 0;
	sv.screen = SETUP_BROWSE; // Settings > Games > ROM folder
	browse_open(&sv.browse);
	browse_add(&sv.browse, "SD card", "sd:/", 0);
	browse_add(&sv.browse, "USB drive OUR64 EXFAT", "usb1p1:/", 0);
	browse_add(&sv.browse, "USB drive 2: no FAT32 or exFAT partition", "", 1);
	shot("browse-drives", v);
	sv.browse.row = 2;
	shot("browse-drives-greyed", v);
	sv.browse.row = 0;
	browse_event(&sv.browse, PEV_OK, -1); // into the SD card
	browse_entered(&sv.browse, 4);
	const char * folders[8] = { "3ds", "Games", "N64 ROMs", "retroarch", "switch", "wiiu", "Wii U backups", "music" };
	char path[64];
	for (int i = 0; i < 8; i++) {
		snprintf(path, sizeof(path), "sd:/%s", folders[i]);
		browse_add(&sv.browse, folders[i], path, 0);
	}
	sv.browse.row = 3;
	shot("browse-folder", v);
	sv.browse.row = 0;
	shot("browse-folder-use", v);
	browse_entered(&sv.browse, -1); // a folder it couldn't open: Use this folder greyed
	snprintf(sv.line, sizeof(sv.line), "Couldn't open this folder.");
	shot("browse-folder-unreadable", v);
	sv.line[0] = 0;
	browse_entered(&sv.browse, 0);
	char name[32];
	for (int i = 0; i < 30; i++) {
		snprintf(name, sizeof(name), "Folder %02d", i);
		snprintf(path, sizeof(path), "sd:/Folder %02d", i);
		browse_add(&sv.browse, name, path, 0);
	}
	for (int i = 0; i < 20; i++)
		browse_event(&sv.browse, PEV_DOWN, -1);
	shot("browse-long", v);
	sv.screen = SETUP_SETTINGS;

	sv.screen = SETUP_CONTROLLERS;
	controllers_open(&sv.controllers);
	const int types[INPUT_PORTS] = { INPUT_GAMEPAD, INPUT_PRO, INPUT_NUNCHUK, -1 };
	for (int i = 0; i < INPUT_PORTS; i++) {
		sv.controllers.ports[i].type = types[i];
		sv.controllers.ports[i].battery = i == 1 ? 3 : -1;
		sv.controllers.ports[i].charging = i == 0;
		sv.controllers.rumble[i] = i != 2;
	}
	sv.controllers.ports[2].gone = 1;
	shot("controllers", v);
	sv.controllers.in_actions = 1;
	sv.controllers.card = 1;
	sv.controllers.action = CTL_RUMBLE;
	shot("controllers-rumble", v);
	sv.controllers.card = 3;
	sv.controllers.action = CTL_EDIT;
	shot("controllers-edit-off", v);

	sv.screen = SETUP_ORDER;
	order_open(&sv.order, 3);
	order_press(&sv.order, 1);
	shot("change-order", v);

	sv.screen = SETUP_MAPPING;
	input_map m, prof;
	input_default_map(INPUT_PRO, &m);
	mapping_open(&sv.mapping, INPUT_PRO, &m, nullptr, nullptr); // from Our ROMs: no game tab
	shot("edit-buttons", v);
	mapping_open(&sv.mapping, INPUT_PRO, &m, nullptr, "The Legend of Zelda: Majora's Mask");
	shot("edit-buttons-tabs", v);
	sv.mapping.tab = MAP_TAB_GAME; // no profile yet: All games' buttons
	shot("edit-buttons-game-new", v);
	prof = m;
	prof.sources[N64_CRIGHT] = 1u << SRC_X;
	prof.sources[N64_CUP] = 1u << SRC_RSTICK_UP;
	prof.sources[N64_A] |= 1u << SRC_ZR;
	mapping_open(&sv.mapping, INPUT_PRO, &m, &prof, "The Legend of Zelda: Majora's Mask");
	sv.mapping.row = N64_CRIGHT;
	sv.mapping.top = N64_CRIGHT - 2;
	snprintf(sv.mapping.line, sizeof(sv.mapping.line), "X moved from N64 C-Up");
	shot("edit-buttons-game", v);
	sv.mapping.line[0] = 0;
	sv.mapping.can_undo = 1;
	shot("edit-buttons-undo", v);
	sv.mapping.can_undo = 0;
	sv.mapping.screen = MAP_CAPTURE;
	sv.mapping.capture_until = now_us() / 1e6 + 4.2;
	shot("edit-buttons-capture", v);
	sv.mapping.capture_add = 1;
	shot("edit-buttons-capture-add", v);
	sv.mapping.before = sv.mapping.edit; // what the failed write puts back
	mapping_fail(&sv.mapping, "Couldn't save your buttons",
	             "Check the SD card's lock switch or free space, then try again. OUR-0203");
	shot("edit-buttons-failed", v);
	sv.mapping.screen = MAP_LIST;
	sv.mapping.row = MAP_RANGE;
	sv.mapping.top = MAP_ROWS - MAP_SHOWN;
	shot("edit-buttons-end", v);
	sv.mapping.top = 0;
	for (int row : { N64_L, N64_R, N64_Z, N64_STICK_UP, N64_STICK_LEFT }) { // the arrows for the inputs a front photo can't show
		sv.mapping.row = row;
		sv.mapping.top = row > MAP_SHOWN - 1 ? row - (MAP_SHOWN - 1) : 0;
		shot(row == N64_L ? "edit-buttons-l" : row == N64_R ? "edit-buttons-r" : row == N64_Z ? "edit-buttons-z"
		     : row == N64_STICK_UP ? "edit-buttons-stick-up" : "edit-buttons-stick-left", v);
	}
	{ // the GameShark row (cheats): None in gold, the controller's free buttons on the line under the list
		const mapping_ui keep = sv.mapping;
		auto open_gs = [&](int type, const input_map & map, const char * game) { // Edit buttons on the GameShark row
			mapping_open(&sv.mapping, type, &map, nullptr, game);
			sv.mapping.row = MAP_GS;
			sv.mapping.top = MAP_GS - (MAP_SHOWN - 1);
			sv.glyphs = type;
		};
		open_gs(INPUT_PRO, m, "The Legend of Zelda: Majora's Mask");
		shot("edit-buttons-gs", v);
		sv.mapping.edit.gs = 1u << SRC_MINUS; // set: minus is no longer free
		shot("edit-buttons-gs-set", v);
		sv.mapping.screen = MAP_CAPTURE;
		sv.mapping.capture_until = now_us() / 1e6 + 4.2;
		shot("edit-buttons-gs-capture", v);
		sv.mapping.edit.gs = 0;
		sv.mapping.capture_add = 0;
		for (int b = 0; b < SRC_COUNT && !sv.mapping.line[0]; b++) // a button that leaves an N64 input that keeps another: "Moved from ..."
			if ((1u << b) & m.sources[N64_Z]) {
				mapping_capture(&sv.mapping, 1u << b);
				if (strncmp(sv.mapping.line, "Moved", 5)) {
					sv.mapping.line[0] = 0;
					sv.mapping.edit = m;
					sv.mapping.screen = MAP_CAPTURE;
				}
			}
		need(!strncmp(sv.mapping.line, "Moved from ", 11) && strstr(sv.mapping.line, "to GameShark button"), "edit-buttons-gs-moved");
		shot("edit-buttons-gs-moved", v);
		sv.mapping.row = N64_CRIGHT; // the GameShark button captured on an N64 row leaves the GameShark row
		sv.mapping.top = N64_CRIGHT - 2;
		sv.mapping.screen = MAP_CAPTURE;
		mapping_capture(&sv.mapping, sv.mapping.edit.gs);
		need(!strcmp(sv.mapping.line, "Moved from GameShark button to C-Right"), "edit-buttons-gs-moved-off");
		shot("edit-buttons-gs-moved-off", v);
		sv.mapping.line[0] = 0;
		sv.mapping.other_row = -1;
		input_map few = m; // the D-pad unmapped: a free list on two lines
		for (int r : { N64_DUP, N64_DDOWN, N64_DLEFT, N64_DRIGHT })
			few.sources[r] = 0;
		open_gs(INPUT_PRO, few, nullptr);
		shot("edit-buttons-gs-many-free", v);
		for (int r : { N64_CUP, N64_CDOWN, N64_CLEFT, N64_CRIGHT }) // and the C buttons: more names than two lines hold
			few.sources[r] = 0;
		open_gs(INPUT_PRO, few, nullptr);
		shot("edit-buttons-gs-all-free", v);
		input_map full = m; // every button of the controller in use: none is free
		full.sources[N64_START] |= input_type_sources(INPUT_PRO);
		open_gs(INPUT_PRO, full, nullptr);
		shot("edit-buttons-gs-none-free", v);
		input_map nun;
		input_default_map(INPUT_NUNCHUK, &nun); // a Wii Remote and Nunchuk: its defaults use every button
		open_gs(INPUT_NUNCHUK, nun, nullptr);
		shot("edit-buttons-gs-nunchuk", v);
		input_map gp;
		input_default_map(INPUT_GAMEPAD, &gp); // the GamePad's defaults: the Pro Controller's free buttons
		open_gs(INPUT_GAMEPAD, gp, nullptr);
		shot("edit-buttons-gs-gamepad", v);
		sv.glyphs = INPUT_PRO;
		sv.mapping = keep;
	}
	sv.glyphs = INPUT_WIIMOTE;
	sv.mapping.row = N64_A;
	sv.mapping.top = 0;
	shot("edit-buttons-wiimote", v);
	sv.glyphs = -1;
}

void shots_other()
{
	ui_view v = base_view(UI_PROMPT);
	prompt_init(&v.prompt, MODE_BOTH, 1);
	snprintf(v.line, sizeof(v.line), "A: Our ROMs");
	shot("prompt", v);
	prompt_init(&v.prompt, MODE_BOTH, 0);
	snprintf(v.warning, sizeof(v.warning), "Turn on the GamePad to play on it.");
	shot("prompt-no-gamepad", v);

	v = base_view(UI_LOADING);
	snprintf(v.loading.step, sizeof(v.loading.step), "Preparing graphics 12/17");
	v.loading.progress = 0.7f;
	v.loading.game = -1;
	shot("loading", v);
	snprintf(v.loading.stopped, sizeof(v.loading.stopped),
	         "The autosave is from another Our64 version, so it can't be used. Start from the title screen? "
	         "Your in-game saves are kept. OUR-0301");
	shot("loading-stopped", v);

	v = base_view(UI_CLOSING);
	shot("closing", v);

	v = base_view(UI_MESSAGE);
	snprintf(v.headline, sizeof(v.headline), "CAN'T READ THE SD CARD");
	snprintf(v.body, sizeof(v.body), "Our64 needs the SD card for your games and saves. Check that it is in and not "
	                                 "locked, then start Our64 again.");
	snprintf(v.code, sizeof(v.code), "OUR-0102");
	snprintf(v.legend, sizeof(v.legend), "\xee\x81\x84 Wii U Menu");
	v.failure = 1;
	shot("message", v);

	v = base_view(UI_PAUSED);
	lock_notices();
	notices_add(&g_notices, 0, NOTICE_WARN, "Player 1's controller disconnected", "Connect it again to keep playing", 30);
	notices_add(&g_notices, 1, NOTICE_INFO, "Player 2: Pro Controller", "", 30);
	unlock_notices();
	shot("paused-notices", v);

	g_px.assign(size_t(UI_W) * K * UI_H * K * 3, 0.0f);
	g_check.screen = "tv-black"; // GamePad only: the TV's black (the card went, a90aa0f)
	g_check.boxes.clear();
	draw_tv_black();
	write_png(g_out + "/tv-black.png");
}

} // namespace

Platform * platform; // libgui's; no threads here, so its mutexes do nothing

// libgui builds its FreeType from three modules it names, the way the
// console's static FreeType allows. A PC's shared FreeType keeps them
// internal, so they are copied out of a library FreeType set up itself.
extern "C" {
unsigned char tt_driver_class[512], sfnt_module_class[512], ft_smooth_renderer_class[512];
}
#include FT_MODULE_H
static bool copy_freetype_modules()
{
	FT_Library lib;
	if (FT_Init_FreeType(&lib) != 0)
		return false;
	const struct { const char * name; unsigned char * to; } m[] = {
		{ "truetype", tt_driver_class }, { "sfnt", sfnt_module_class }, { "smooth", ft_smooth_renderer_class } };
	for (auto & k : m) {
		FT_Module mod = FT_Get_Module(lib, k.name);
		if (mod == nullptr)
			return false;
		const FT_Module_Class * clazz = *reinterpret_cast<const FT_Module_Class * const *>(mod); // FT_ModuleRec's first field
		memcpy(k.to, clazz, 512);
	}
	return true; // lib stays: the classes point into it
}

namespace our64ui {
notices g_notices;
double now_us() { return 1e12; }
void lock_notices() {}
void unlock_notices() {}
void * frozen_texture() { return g_frozen_tex; }
} // namespace our64ui

int main(int argc, char ** argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	const char * font_path = "../results/font/system-font.ttf";
	g_out = "../results/shots";
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--scale") && i + 1 < argc)
			g_ui_scale = float(atof(argv[++i]));
		else if (!strcmp(argv[i], "--out") && i + 1 < argc)
			g_out = argv[++i];
		else if (!strcmp(argv[i], "--font") && i + 1 < argc)
			font_path = argv[++i];
		else if (!strcmp(argv[i], "--theme") && i + 1 < argc) // Standard unless "comrade"
			theme_use(!strcmp(argv[++i], "comrade") ? THEME_COMRADE : THEME_STANDARD);
	}
	static std::string font = read_file(font_path);
	if (font.empty()) {
		printf("No font at %s: fetch sd:/wiiu/our64/debug/system-font.ttf from the console.\n", font_path);
		return 2;
	}
	std::string mk = "mkdir -p '" + g_out + "'";
	if (system(mk.c_str()) != 0)
		return 2;
	if (!copy_freetype_modules()) {
		printf("FreeType has no truetype, sfnt or smooth module.\n");
		return 2;
	}
	fontSystem = new GuiTextRenderer((const uint8_t *)font.data(), FT_Long(font.size()), &g_glyph_renderer, g_ui_scale);
	g_images = &g_img_renderer;
	g_cat = load_image("../player/data/cat1.jpg");
	Tex * cat2 = load_image("../player/data/cat2.jpg");
	g_cat2 = cat2;
	g_cat2_w = cat2 ? cat2->w : 0;
	g_cat2_h = cat2 ? cat2->h : 0;
	g_pad = load_image("../player/data/n64-controller.png");
	notices_init(&g_notices);
	for (int i = 0; i <= CARDS; i++)
		fake_picture(g_thumb[i], i);
	g_frozen_tex = frozen_from_thumb();
	g_checks = &g_check;
	g_check.words = fopen((g_out + "/words.txt").c_str(), "w");
	g_check.low = fopen((g_out + "/contrast.txt").c_str(), "w");
	printf("Text scale %.2f; %s theme; shots in %s\n", g_ui_scale, theme_comrade() ? "Comrade" : "Standard", g_out.c_str());
	shots_pause();
	shots_roms();
	shots_setup();
	shots_cheats();
	shots_other();
	if (g_check.words)
		fclose(g_check.words);
	if (g_check.low)
		fclose(g_check.low);
	printf("%d text%s under 4.5:1 on what is drawn under %s (contrast.txt)\n", g_check.lows, g_check.lows == 1 ? "" : "s",
	       g_check.lows == 1 ? "it" : "them");
	printf("%d text problem%s\n", g_check.problems, g_check.problems == 1 ? "" : "s");
	return g_check.problems ? 1 : 0;
}
