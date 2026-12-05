#include "pse/mono.hpp"

#include "pse/draw2d.hpp"
#include "pse/text.hpp"

#include "pse_font.hpp"

namespace pse {
namespace {

// Cohen-Sutherland outcodes against the canvas.
constexpr int k_in = 0, k_left = 1, k_right = 2, k_top = 4, k_bottom = 8;

int outcode(int32_t x, int32_t y) {
    int code = k_in;
    if (x < 0) code |= k_left;
    else if (x >= k_mono_width) code |= k_right;
    if (y < 0) code |= k_top;
    else if (y >= k_mono_height) code |= k_bottom;
    return code;
}

// Clip a segment to the canvas in place. False when nothing is left. 64 bit
// intermediates because the ends can be a long way off.
bool clip(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1) {
    int c0 = outcode(x0, y0);
    int c1 = outcode(x1, y1);
    for (int guard = 0; guard < 8; guard++) {
        if ((c0 | c1) == 0) return true;
        if (c0 & c1) return false;
        const int out = c0 ? c0 : c1;
        const int64_t dx = static_cast<int64_t>(x1) - x0;
        const int64_t dy = static_cast<int64_t>(y1) - y0;
        int64_t x = 0, y = 0;
        if (out & k_bottom) {
            y = k_mono_height - 1;
            x = x0 + dx * (y - y0) / dy;
        } else if (out & k_top) {
            y = 0;
            x = x0 + dx * (y - y0) / dy;
        } else if (out & k_right) {
            x = k_mono_width - 1;
            y = y0 + dy * (x - x0) / dx;
        } else {
            x = 0;
            y = y0 + dy * (x - x0) / dx;
        }
        if (out == c0) {
            x0 = static_cast<int32_t>(x);
            y0 = static_cast<int32_t>(y);
            c0 = outcode(x0, y0);
        } else {
            x1 = static_cast<int32_t>(x);
            y1 = static_cast<int32_t>(y);
            c1 = outcode(x1, y1);
        }
    }
    return false;
}

inline int slot_of(char c) {
    const unsigned char code = static_cast<unsigned char>(c);
    if (code >= 128) return -1;
    const int slot = font::k_index[code];
    return slot == 0 ? -1 : slot - 1;
}

}  // namespace

void MonoCanvas::clear(bool on) {
    const uint8_t value = on ? 0xFF : 0x00;
    for (int i = 0; i < k_mono_bytes; i++) bytes_[i] = value;
}

void MonoCanvas::set(int x, int y, bool on) {
    if (x < 0 || y < 0 || x >= k_mono_width || y >= k_mono_height) return;
    uint8_t& byte = bytes_[(y >> 3) * k_mono_width + x];
    const uint8_t bit = static_cast<uint8_t>(1u << (y & 7));
    if (on) byte |= bit;
    else byte &= static_cast<uint8_t>(~bit);
}

bool MonoCanvas::get(int x, int y) const {
    if (x < 0 || y < 0 || x >= k_mono_width || y >= k_mono_height) return false;
    return (bytes_[(y >> 3) * k_mono_width + x] >> (y & 7)) & 1;
}

void MonoCanvas::line(int x0, int y0, int x1, int y1, bool on,
                      uint8_t pattern) {
    int32_t ax = x0, ay = y0, bx = x1, by = y1;
    if (!clip(ax, ay, bx, by)) return;
    int dx = bx > ax ? bx - ax : ax - bx;
    int dy = by > ay ? ay - by : by - ay;  // negative
    const int sx = ax < bx ? 1 : -1;
    const int sy = ay < by ? 1 : -1;
    int err = dx + dy;
    // Dashes are counted from the unclipped start, so a dotted line does not
    // crawl as its end slides off the edge of the screen.
    // Bresenham takes one step per pixel along the major axis, so that is
    // how far along the line the clipped start is.
    const int skip_x = ax > x0 ? ax - x0 : x0 - ax;
    const int skip_y = ay > y0 ? ay - y0 : y0 - ay;
    unsigned step = static_cast<unsigned>(skip_x > skip_y ? skip_x : skip_y);
    for (;;) {
        if (pattern & (1u << (step++ & 7))) set(ax, ay, on);
        if (ax == bx && ay == by) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; ax += sx; }
        if (e2 <= dx) { err += dx; ay += sy; }
    }
}

void MonoCanvas::fill_rect(int x, int y, int w, int h, bool on) {
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) set(xx, yy, on);
}

void MonoCanvas::rect(int x, int y, int w, int h, bool on) {
    if (w <= 0 || h <= 0) return;
    line(x, y, x + w - 1, y, on);
    line(x, y + h - 1, x + w - 1, y + h - 1, on);
    line(x, y, x, y + h - 1, on);
    line(x + w - 1, y, x + w - 1, y + h - 1, on);
}

int mono_text_width(const char* text) { return text_width(text, 1); }

void mono_text(MonoCanvas& canvas, const char* text, int x, int y, bool on) {
    if (text == nullptr) return;
    int pen_x = x;
    for (const char* p = text; *p != '\0'; p++, pen_x += k_glyph_advance) {
        const int slot = slot_of(*p);
        if (slot < 0) continue;
        const uint8_t* rows = font::k_rows[slot];
        for (int gy = 0; gy < k_glyph_h; gy++) {
            const uint8_t bits = rows[gy];
            for (int gx = 0; gx < k_glyph_w; gx++) {
                if (bits & (1 << (k_glyph_w - 1 - gx)))
                    canvas.set(pen_x + gx, y + gy, on);
            }
        }
    }
}

void mono_text_centred(MonoCanvas& canvas, const char* text, int centre_x,
                       int y, bool on) {
    mono_text(canvas, text, centre_x - mono_text_width(text) / 2, y, on);
}

void present_mono(const MonoCanvas& canvas, const RenderTarget& target,
                  uint8_t on_r, uint8_t on_g, uint8_t on_b, uint8_t off_r,
                  uint8_t off_g, uint8_t off_b) {
    int scale = target.width / k_mono_width;
    const int scale_y = target.height / k_mono_height;
    if (scale_y < scale) scale = scale_y;
    if (scale < 1) scale = 1;
    const int ox = (target.width - k_mono_width * scale) / 2;
    const int oy = (target.height - k_mono_height * scale) / 2;
    for (int y = 0; y < k_mono_height; y++) {
        for (int x = 0; x < k_mono_width; x++) {
            const bool on = canvas.get(x, y);
            fill_rect(target, ox + x * scale, oy + y * scale, scale, scale,
                      on ? on_r : off_r, on ? on_g : off_g,
                      on ? on_b : off_b);
        }
    }
}

}  // namespace pse
