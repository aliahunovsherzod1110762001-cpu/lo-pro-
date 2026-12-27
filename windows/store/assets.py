# Картинки пакета Microsoft Store для «Lo Pro Аудиоклавиатура» в фирменном стиле (как значок программы).
import sys, math, os
sys.path.insert(0, '/home/claude/dik2/brand')
import cairocffi as cairo
from icon import draw, hexc, rrect

def grad(c, w, h):
    g = cairo.LinearGradient(0, 0, w, h); g.add_color_stop_rgb(0, *hexc('#0F766E')); g.add_color_stop_rgb(1, *hexc('#22D3EE')); return g

def glyph(c, cx, cy, size):
    """Белый знак (микрофон над клавишами) в квадрате size с центром cx, cy — из того же рисунка, что значок."""
    c.save(); k = size / 108.0; c.translate(cx - size / 2, cy - size / 2); c.scale(k, k)
    c.set_source_rgb(1, 1, 1); c.set_line_cap(cairo.LINE_CAP_ROUND)
    rrect(c, 45, 17, 18, 34, 9); c.fill()
    c.set_line_width(4.6); c.arc(54, 40, 16, 0.08, math.pi - 0.08); c.stroke()
    c.move_to(54, 56); c.line_to(54, 61); c.stroke()
    for x in (31, 49.5, 68): rrect(c, x, 66, 9, 8, 2.4); c.fill()
    c.set_source_rgba(1, 1, 1, .75); rrect(c, 31, 78, 46, 8, 2.4); c.fill()
    c.restore()

def tile(w, h, rel=0.62):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h); c = cairo.Context(s)
    c.rectangle(0, 0, w, h); c.set_source(grad(c, w, h)); c.fill()
    glyph(c, w / 2, h / 2, min(w, h) * rel * 1.25); return s

def icon(size):   # значок целиком (скруглённый квадрат), для маленьких размеров упрощённый
    return draw(size, 'idle')

def save(s, p): os.makedirs(os.path.dirname(p), exist_ok=True); s.write_to_png(p)

if __name__ == '__main__':
    out = sys.argv[1]; A = os.path.join(out, 'Assets')
    for sc in (100, 125, 150, 200, 400):
        f = sc / 100
        save(icon(round(44 * f)), f'{A}/Square44x44Logo.scale-{sc}.png')
        save(tile(round(150 * f), round(150 * f), .5), f'{A}/Square150x150Logo.scale-{sc}.png')
        save(tile(round(310 * f), round(150 * f), .5), f'{A}/Wide310x150Logo.scale-{sc}.png')
        save(icon(round(50 * f)), f'{A}/StoreLogo.scale-{sc}.png')
    for t in (16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256):
        save(icon(t), f'{A}/Square44x44Logo.targetsize-{t}.png')
        save(icon(t), f'{A}/Square44x44Logo.targetsize-{t}_altform-unplated.png')
        save(icon(t), f'{A}/Square44x44Logo.targetsize-{t}_altform-lightunplated.png')
