// Desktop sim: stands in for the ILI9341_t3n screen driver.
//
// Same API as the parts of ILI9341_t3n that mymenu uses, but it only draws into an
// RGB565 framebuffer in memory.  mymenu's DisplayTranslator_ILI9341_T3N works unchanged,
// and its remote-viewer frame sender reads this framebuffer.
// Text follows the driver's built-in Adafruit 5x7 font rules (6x8 cell per size step).
#pragma once

#include <Arduino.h>

#include <cstdlib>
#include <cstring>

#define ILI9341_TFTWIDTH 240
#define ILI9341_TFTHEIGHT 320

#define ILI9341_BLACK 0x0000
#define ILI9341_NAVY 0x000F
#define ILI9341_DARKGREEN 0x03E0
#define ILI9341_DARKCYAN 0x03EF
#define ILI9341_MAROON 0x7800
#define ILI9341_PURPLE 0x780F
#define ILI9341_OLIVE 0x7BE0
#define ILI9341_LIGHTGREY 0xC618
#define ILI9341_DARKGREY 0x7BEF
#define ILI9341_BLUE 0x001F
#define ILI9341_GREEN 0x07E0
#define ILI9341_CYAN 0x07FF
#define ILI9341_RED 0xF800
#define ILI9341_MAGENTA 0xF81F
#define ILI9341_YELLOW 0xFFE0
#define ILI9341_WHITE 0xFFFF
#define ILI9341_ORANGE 0xFD20
#define ILI9341_GREENYELLOW 0xAFE5
#define ILI9341_PINK 0xF81F

extern const unsigned char desktop_glcdfont[];
extern const unsigned int desktop_glcdfont_size;

class ILI9341_t3n : public Print {
	public:
	ILI9341_t3n(
		uint8_t cs,
		uint8_t dc,
		uint8_t rst = 255,
		uint8_t mosi = 11,
		uint8_t sclk = 13,
		uint8_t miso = 12
	) {}
	~ILI9341_t3n() {
		if (owned_framebuffer)
			free(owned_framebuffer);
	}

	// setup / hardware: nothing to do
	void begin(uint32_t = 0, uint32_t = 0) { ensure_framebuffer(); }
	// Matches the doctea fork of the driver, where rotation 1 stays portrait (240x320)
	// to suit the newer board revision.  Only rotation 3 swaps width and height.
	void setRotation(uint8_t rotation) {
		if (rotation % 4 == 3) {
			screen_width = ILI9341_TFTHEIGHT;
			screen_height = ILI9341_TFTWIDTH;
		} else {
			screen_width = ILI9341_TFTWIDTH;
			screen_height = ILI9341_TFTHEIGHT;
		}
	}
	void setFrameBuffer(uint16_t *buffer) { framebuffer = buffer; }
	uint8_t useFrameBuffer(bool) { ensure_framebuffer(); return 1; }
	uint16_t *getFrameBuffer() { ensure_framebuffer(); return framebuffer; }
	void setFrameRateControl(uint8_t) {}
	void initDMASettings() {}
	void updateChangedAreasOnly(bool) {}
	bool updateScreenAsync(bool = false) { return true; }
	void updateScreen() {}
	bool asyncUpdateActive() { return false; }
	void waitUpdateAsyncComplete() {}
	void setFontAdafruit() {}

	int16_t width() const { return screen_width; }
	int16_t height() const { return screen_height; }

	// text
	void setCursor(int16_t x, int16_t y) { cursor_x = x; cursor_y = y; }
	int16_t getCursorX() const { return cursor_x; }
	int16_t getCursorY() const { return cursor_y; }
	void setTextColor(uint16_t colour) { text_colour = colour; text_background = colour; }
	void setTextColor(uint16_t colour, uint16_t background) { text_colour = colour; text_background = background; }
	void setTextSize(uint8_t size) { setTextSize(size, size); }
	void setTextSize(uint8_t size_x, uint8_t size_y) {
		text_size_x = size_x > 0 ? size_x : 1;
		text_size_y = size_y > 0 ? size_y : 1;
	}
	uint8_t getTextSize() const { return text_size_x; }
	void setTextWrap(bool enable) { wrap = enable; }
	bool getTextWrap() const { return wrap; }

	using Print::write;
	size_t write(uint8_t c) override { return write(&c, 1); }
	size_t write(const uint8_t *buffer, size_t size) override {
		for (size_t i = 0; i < size; i++) {
			const uint8_t c = buffer[i];
			if (c == '\n') {
				cursor_y += text_size_y * 8;
				cursor_x = 0;
			} else if (c == '\r') {
				// skipped, as in the driver
			} else {
				drawChar(cursor_x, cursor_y, c, text_colour, text_background, text_size_x, text_size_y);
				cursor_x += text_size_x * 6;
				if (wrap && cursor_x > screen_width - text_size_x * 6) {
					// the real driver moves down 6 rows here, not 8; copied for identical layout
					cursor_y += text_size_y * 6;
					cursor_x = 0;
				}
			}
		}
		return size;
	}

	void drawChar(
		int16_t x,
		int16_t y,
		unsigned char c,
		uint16_t colour,
		uint16_t background,
		uint8_t size_x,
		uint8_t size_y
	) {
		if (
			x >= screen_width
			|| y >= screen_height
			|| (x + 6 * size_x - 1) < 0
			|| (y + 8 * size_y - 1) < 0
		)
			return;
		const bool opaque = colour != background;
		for (int8_t column = 0; column < 6; column++) {
			uint8_t line = 0;
			const unsigned int font_index = (unsigned int)c * 5 + column;
			if (column < 5 && font_index < desktop_glcdfont_size)
				line = desktop_glcdfont[font_index];
			for (int8_t row = 0; row < 8; row++, line >>= 1) {
				uint16_t pixel_colour;
				if (line & 1)
					pixel_colour = colour;
				else if (opaque)
					pixel_colour = background;
				else
					continue;
				fillRect(x + column * size_x, y + row * size_y, size_x, size_y, pixel_colour);
			}
		}
	}

	// drawing
	void drawPixel(int16_t x, int16_t y, uint16_t colour) {
		if (x < 0 || y < 0 || x >= screen_width || y >= screen_height)
			return;
		ensure_framebuffer();
		framebuffer[y * screen_width + x] = colour;
	}
	void fillScreen(uint16_t colour) { fillRect(0, 0, screen_width, screen_height, colour); }
	void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t colour) {
		if (w < 0) {
			x += w + 1;
			w = -w;
		}
		if (h < 0) {
			y += h + 1;
			h = -h;
		}
		int16_t x_end = x + w;
		int16_t y_end = y + h;
		if (x < 0)
			x = 0;
		if (y < 0)
			y = 0;
		if (x_end > screen_width)
			x_end = screen_width;
		if (y_end > screen_height)
			y_end = screen_height;
		if (x >= x_end || y >= y_end)
			return;
		ensure_framebuffer();
		for (int16_t row = y; row < y_end; row++) {
			uint16_t *pixel = &framebuffer[row * screen_width + x];
			for (int16_t column = x; column < x_end; column++)
				*pixel++ = colour;
		}
	}
	void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t colour) { fillRect(x, y, w, 1, colour); }
	void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t colour) { fillRect(x, y, 1, h, colour); }
	void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t colour) {
		drawFastHLine(x, y, w, colour);
		drawFastHLine(x, y + h - 1, w, colour);
		drawFastVLine(x, y, h, colour);
		drawFastVLine(x + w - 1, y, h, colour);
	}
	void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t colour) {
		// Bresenham
		const int16_t dx = abs(x1 - x0);
		const int16_t dy = -abs(y1 - y0);
		const int16_t step_x = x0 < x1 ? 1 : -1;
		const int16_t step_y = y0 < y1 ? 1 : -1;
		int32_t error = dx + dy;
		for (;;) {
			drawPixel(x0, y0, colour);
			if (x0 == x1 && y0 == y1)
				break;
			const int32_t doubled = 2 * error;
			if (doubled >= dy) {
				error += dy;
				x0 += step_x;
			}
			if (doubled <= dx) {
				error += dx;
				y0 += step_y;
			}
		}
	}
	void drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t colour) {
		drawPixel(x0, y0 + r, colour);
		drawPixel(x0, y0 - r, colour);
		drawPixel(x0 + r, y0, colour);
		drawPixel(x0 - r, y0, colour);
		drawCircleHelper(x0, y0, r, 0xF, colour);
	}
	void fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t colour) {
		drawFastVLine(x0, y0 - r, 2 * r + 1, colour);
		fillCircleHelper(x0, y0, r, 3, 0, colour);
	}
	void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t colour) {
		r = clamp_radius(w, h, r);
		drawFastHLine(x + r, y, w - 2 * r, colour);
		drawFastHLine(x + r, y + h - 1, w - 2 * r, colour);
		drawFastVLine(x, y + r, h - 2 * r, colour);
		drawFastVLine(x + w - 1, y + r, h - 2 * r, colour);
		drawCircleHelper(x + r, y + r, r, 1, colour);
		drawCircleHelper(x + w - r - 1, y + r, r, 2, colour);
		drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, colour);
		drawCircleHelper(x + r, y + h - r - 1, r, 8, colour);
	}
	void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t colour) {
		r = clamp_radius(w, h, r);
		fillRect(x + r, y, w - 2 * r, h, colour);
		fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, colour);
		fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, colour);
	}
	void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t colour) {
		drawLine(x0, y0, x1, y1, colour);
		drawLine(x1, y1, x2, y2, colour);
		drawLine(x2, y2, x0, y0, colour);
	}

	private:
	void ensure_framebuffer() {
		if (framebuffer)
			return;
		owned_framebuffer = (uint16_t*)calloc((size_t)ILI9341_TFTWIDTH * ILI9341_TFTHEIGHT, sizeof(uint16_t));
		framebuffer = owned_framebuffer;
	}
	static int16_t clamp_radius(int16_t w, int16_t h, int16_t r) {
		int16_t max_radius = (w < h ? w : h) / 2;
		if (r > max_radius)
			return max_radius;
		return r;
	}
	// Adafruit-GFX quarter-circle helpers
	void drawCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t corners, uint16_t colour) {
		int16_t f = 1 - r;
		int16_t ddF_x = 1;
		int16_t ddF_y = -2 * r;
		int16_t x = 0;
		int16_t y = r;
		while (x < y) {
			if (f >= 0) {
				y--;
				ddF_y += 2;
				f += ddF_y;
			}
			x++;
			ddF_x += 2;
			f += ddF_x;
			if (corners & 0x4) {
				drawPixel(x0 + x, y0 + y, colour);
				drawPixel(x0 + y, y0 + x, colour);
			}
			if (corners & 0x2) {
				drawPixel(x0 + x, y0 - y, colour);
				drawPixel(x0 + y, y0 - x, colour);
			}
			if (corners & 0x8) {
				drawPixel(x0 - y, y0 + x, colour);
				drawPixel(x0 - x, y0 + y, colour);
			}
			if (corners & 0x1) {
				drawPixel(x0 - y, y0 - x, colour);
				drawPixel(x0 - x, y0 - y, colour);
			}
		}
	}
	void fillCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t corners, int16_t delta, uint16_t colour) {
		int16_t f = 1 - r;
		int16_t ddF_x = 1;
		int16_t ddF_y = -2 * r;
		int16_t x = 0;
		int16_t y = r;
		int16_t previous_x = x;
		int16_t previous_y = y;
		delta++;
		while (x < y) {
			if (f >= 0) {
				y--;
				ddF_y += 2;
				f += ddF_y;
			}
			x++;
			ddF_x += 2;
			f += ddF_x;
			if (x < (y + 1)) {
				if (corners & 1)
					drawFastVLine(x0 + x, y0 - y, 2 * y + delta, colour);
				if (corners & 2)
					drawFastVLine(x0 - x, y0 - y, 2 * y + delta, colour);
			}
			if (y != previous_y) {
				if (corners & 1)
					drawFastVLine(x0 + previous_y, y0 - previous_x, 2 * previous_x + delta, colour);
				if (corners & 2)
					drawFastVLine(x0 - previous_y, y0 - previous_x, 2 * previous_x + delta, colour);
				previous_y = y;
			}
			previous_x = x;
		}
	}

	uint16_t *framebuffer = nullptr;
	uint16_t *owned_framebuffer = nullptr;
	int16_t screen_width = ILI9341_TFTWIDTH;
	int16_t screen_height = ILI9341_TFTHEIGHT;
	int16_t cursor_x = 0;
	int16_t cursor_y = 0;
	uint16_t text_colour = 0xFFFF;
	uint16_t text_background = 0xFFFF;
	uint8_t text_size_x = 1;
	uint8_t text_size_y = 1;
	bool wrap = true;
};
