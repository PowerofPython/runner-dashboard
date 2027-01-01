# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow>=10"]
# ///
"""Render docs/preview.png: what the 800x480 e-paper shows, pixel for pixel.

Uses the same Adafruit GFX bitmap fonts and coordinates as src/screen.cpp, with
sample stats. If you change the layout in screen.cpp, mirror it in draw_stats().

    pio pkg install          # fetches Adafruit GFX (fonts) into .pio/libdeps
    uv run tools/render_preview.py
"""

import glob
import re
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
W, H, M = 800, 480, 40
METERS_PER_MILE = 1609.344
FEET_PER_METER = 3.28084

# Sample data for the picture (not anyone's real stats).
SAMPLE = dict(
    year=2026, today="Sun Dec 13", updated="Updated 7:42 AM", version="v1.3.0",
    # (amount, "mi" or "ft", "this week" / "this month" / "this year", done so far in
    # metres; None = the year's total), or None for no goal
    goal=(75, "mi", "this month", 46.4 * METERS_PER_MILE),
    ytd_meters=1284.6 * METERS_PER_MILE, ytd_elev_m=12896, ytd_count=212,
    recent_meters=96.2 * METERS_PER_MILE,
    month="DECEMBER", month_meters=46.4 * METERS_PER_MILE,  # None if it couldn't be read
    last_meters=6.2 * METERS_PER_MILE, last_elev_m=125.6, last_moving_sec=3646,
    last_day="Sat Dec 12",
)


class GFXFont:
    """Adafruit GFX font parsed from its header (Fonts/<name>.h)."""

    def __init__(self, name: str):
        hits = glob.glob(str(ROOT / ".pio/libdeps/*/Adafruit GFX Library*/**/Fonts" / f"{name}.h"),
                         recursive=True)
        if not hits:
            raise SystemExit(f"{name}.h not found: run `pio pkg install` first")
        src = Path(hits[0]).read_text()
        bmp = re.search(r"Bitmaps\[\][^{]*\{(.*?)\};", src, re.S).group(1)
        self.bitmap = [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", bmp)]
        glyphs = re.search(r"Glyphs\[\][^{]*\{(.*?)\};", src, re.S).group(1)
        self.glyphs = [tuple(map(int, g)) for g in
                       re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}",
                                  glyphs)]
        self.first = int(re.search(r"Glyphs,\s*(0x[0-9A-Fa-f]+)", src).group(1), 16)


def classic_font():
    """Adafruit GFX's built-in 5x7 font (glcdfont.c): 5 column bytes per character."""
    hits = glob.glob(str(ROOT / ".pio/libdeps/*/Adafruit GFX Library*/glcdfont.c"))
    if not hits:
        raise SystemExit("glcdfont.c not found: run `pio pkg install` first")
    src = re.search(r"font\[\][^{]*\{(.*?)\};", Path(hits[0]).read_text(), re.S).group(1)
    return [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", src)]


class Canvas:
    """Just enough of Adafruit_GFX to replay screen.cpp."""

    def __init__(self):
        self.img = Image.new("1", (W, H), 1)
        self.px = self.img.load()
        self.font, self.size = None, 1

    def pixel(self, x, y):
        if 0 <= x < W and 0 <= y < H:
            self.px[x, y] = 0

    def fill_rect(self, x, y, w, h):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.pixel(xx, yy)

    def draw_rect(self, x, y, w, h):
        self.fill_rect(x, y, w, 1)
        self.fill_rect(x, y + h - 1, w, 1)
        self.fill_rect(x, y, 1, h)
        self.fill_rect(x + w - 1, y, 1, h)

    def hline(self, x, y, w):
        self.fill_rect(x, y, w, 1)

    def vline(self, x, y, h):
        self.fill_rect(x, y, 1, h)

    def _glyph(self, ch):
        return self.font.glyphs[ord(ch) - self.font.first]

    def text_width(self, s):
        """Same as screen.cpp's textWidth(): getTextBounds() x1 + w."""
        x, maxx, s_ = 0, -1, self.size
        for ch in s:
            off, gw, gh, xa, xo, yo = self._glyph(ch)
            if gw and gh:
                maxx = max(maxx, x + xo * s_ + gw * s_ - 1)
            x += xa * s_
        return maxx + 1

    def print_at(self, x, y, s):
        s_ = self.size
        for ch in s:
            off, gw, gh, xa, xo, yo = self._glyph(ch)
            bit, bits = 0, 0
            for yy in range(gh):
                for xx in range(gw):
                    if not bit & 7:
                        bits = self.font.bitmap[off]
                        off += 1
                    if bits & 0x80:
                        self.fill_rect(x + (xo + xx) * s_, y + (yo + yy) * s_, s_, s_)
                    bits = (bits << 1) & 0xFF
                    bit += 1
            x += xa * s_

    def print_classic(self, x, y, s, font):
        """Built-in font: (x, y) is the top-left corner, 6 px per character."""
        for ch in s:
            for xx in range(5):
                bits = font[ord(ch) * 5 + xx]
                for yy in range(8):
                    if bits >> yy & 1:
                        self.pixel(x + xx, y + yy)
            x += 6

    def print_right(self, x_right, y, s):
        self.print_at(x_right - self.text_width(s), y, s)


def commas(v, decimals):
    return f"{v:,.{decimals}f}"


def draw_goal(d, f, data):
    amount, unit, when, done_m = data["goal"]
    if done_m is None:
        done_m = data["ytd_elev_m"] if unit == "ft" else data["ytd_meters"]
    done = done_m * FEET_PER_METER if unit == "ft" else done_m / METERS_PER_MILE

    bar_y, bar_h, bar_w = 228, 28, W - 2 * M
    d.draw_rect(M, bar_y, bar_w, bar_h)
    d.draw_rect(M + 1, bar_y + 1, bar_w - 2, bar_h - 2)
    frac = done / amount
    fill_w = int((bar_w - 8) * min(frac, 1.0))
    if fill_w > 0:
        d.fill_rect(M + 4, bar_y + 4, fill_w, bar_h - 8)

    d.font = f["Sans12"]
    d.print_at(M, 288, f"{int(frac * 100)}% of {commas(amount, 0)} {unit} goal {when}")
    left = amount - done
    dec = 1 if unit == "mi" and abs(left) < 10 else 0
    if left > 0:
        d.print_right(W - M, 288, f"{commas(left, dec)} {unit} to go")
    else:
        d.print_right(W - M, 288, f"Goal smashed! +{commas(-left, dec)} {unit}")


def draw_stats(d, f, data):
    year_top = data["month_meters"] is None
    year_miles = data["ytd_meters"] / METERS_PER_MILE
    miles = year_miles if year_top else data["month_meters"] / METERS_PER_MILE
    has_goal = data["goal"] is not None
    picture = data.get("picture")  # 1-bit 200x140 PIL image, or None

    d.font, d.size = f["SansBold12"], 1
    d.print_at(M, 52, f"{data['year'] if year_top else data['month']} MILES")
    d.font = f["Sans12"]
    d.print_right(W - M, 52, data["today"])
    d.fill_rect(M, 66, W - 2 * M, 3)

    big = commas(miles, 1)
    size, big_y = 3, 195 if has_goal else 238
    mi_w = 12 + d.text_width("mi")
    d.font = f["SansBold24"]
    if not has_goal and not picture:
        d.size = 4
        if M - 8 + d.text_width(big) + mi_w <= W - M:
            size, big_y = 4, 255
    d.size = size
    big_x = M - 2 * size
    d.print_at(big_x, big_y, big)
    big_right = big_x + d.text_width(big)
    d.font, d.size = f["Sans12"], 1
    d.print_at(big_right + 12, big_y, "mi")
    pic_x = W - M - 200
    if picture and big_right + mi_w + 8 <= pic_x:
        d.img.paste(picture, (pic_x, 78 if has_goal else 118))

    if has_goal:
        draw_goal(d, f, data)

    d.hline(M, 306, W - 2 * M)
    d.font = f["Sans12"]
    col = (M, 330, 540)
    d.vline(col[1] - 20, 318, 82)
    d.vline(col[2] - 20, 318, 82)
    suffix = "" if year_top else f" in {data['year']}"
    d.print_at(col[0], 342, "Climbed" + suffix)
    d.print_at(col[1], 342, "Runs" + suffix)
    d.print_at(col[2], 342, "Last 4 weeks" if year_top else "Miles" + suffix)
    d.font = f["SansBold24"]
    d.print_at(col[0], 392, f"{commas(data['ytd_elev_m'] * FEET_PER_METER, 0)} ft")
    d.print_at(col[1], 392, str(data["ytd_count"]))
    d.print_at(col[2], 392, f"{commas(data['recent_meters'] / METERS_PER_MILE if year_top else year_miles, 1)} mi")

    d.hline(M, 412, W - 2 * M)
    d.font = f["Sans12"]
    run_mi = data["last_meters"] / METERS_PER_MILE
    pace = round(data["last_moving_sec"] / run_mi)
    d.print_at(M, 445, f"Last run: {commas(run_mi, 1)} mi, "
                       f"{commas(data['last_elev_m'] * FEET_PER_METER, 0)} ft, "
                       f"{pace // 60}:{pace % 60:02d}/mi, {data['last_day']}")
    d.font = f["Sans9"]
    d.print_right(W - M, 466, data["updated"])
    d.print_classic(M, 460, data["version"], f["Classic"])


def main():
    fonts = {
        "Classic": classic_font(),
        "Sans9": GFXFont("FreeSans9pt7b"),
        "Sans12": GFXFont("FreeSans12pt7b"),
        "SansBold12": GFXFont("FreeSansBold12pt7b"),
        "SansBold24": GFXFont("FreeSansBold24pt7b"),
    }
    canvas = Canvas()
    draw_stats(canvas, fonts, SAMPLE)

    # E-paper look: warm paper white, soft black ink, thin bezel.
    paper, ink, bezel = (236, 234, 227), (34, 34, 32), (44, 44, 42)
    rgb = Image.new("RGB", (W, H), paper)
    rgb.paste(Image.new("RGB", (W, H), ink), mask=canvas.img.convert("L").point(lambda p: 255 - p))
    out = Image.new("RGB", (W + 16, H + 16), bezel)
    out.paste(rgb, (8, 8))
    dest = ROOT / "docs" / "preview.png"
    dest.parent.mkdir(exist_ok=True)
    out.save(dest, optimize=True)
    print(f"Wrote {dest.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
