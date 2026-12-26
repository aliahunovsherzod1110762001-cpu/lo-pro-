# Значок «Lo Pro Аудиоклавиатура» в фирменном стиле Lo Pro: скруглённый квадрат с градиентом и белый знак.
import cairocffi as cairo, sys, math
PALETTES = {
    'idle':   ('#0F766E', '#22D3EE'),
    'listen': ('#E11D48', '#F97316'),
    'load':   ('#B45309', '#F59E0B'),
    'A': ('#4338CA', '#06B6D4'), 'B': ('#F97316', '#DB2777'), 'C': ('#4F46E5', '#C026D3'), 'D': ('#0F766E', '#22D3EE'),
}
def hexc(h): return tuple(int(h[i:i+2], 16) / 255 for i in (1, 3, 5))
def rrect(c, x, y, w, h, r):
    c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi/2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi/2)
    c.arc(x + r, y + h - r, r, math.pi/2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5*math.pi); c.close_path()
def draw(size, pal='idle', simple=None, shape='square'):
    if simple is None: simple = size <= 24
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size); c = cairo.Context(s)
    k = size / 108.0; c.scale(k, k)
    a, b = PALETTES[pal]; g = cairo.LinearGradient(0, 0, 108, 108); g.add_color_stop_rgb(0, *hexc(a)); g.add_color_stop_rgb(1, *hexc(b))
    pad = 0 if size <= 24 else 4
    if shape == 'circle': c.arc(54, 54, 54 - pad, 0, 2*math.pi)
    else: rrect(c, pad, pad, 108 - 2*pad, 108 - 2*pad, 24 if size > 24 else 20)
    c.set_source(g); c.fill()
    c.set_source_rgb(1, 1, 1); c.set_line_cap(cairo.LINE_CAP_ROUND)
    if simple:   # маленький значок (трей): только микрофон, крупно
        rrect(c, 42, 16, 24, 46, 12); c.fill()
        c.set_line_width(9); c.arc(54, 46, 25, 0.05, math.pi - 0.05); c.stroke()
        c.move_to(54, 72); c.line_to(54, 88); c.stroke(); c.move_to(40, 90); c.line_to(68, 90); c.stroke()
    else:
        rrect(c, 45, 17, 18, 34, 9); c.fill()                       # капсула микрофона
        c.set_line_width(4.6); c.arc(54, 40, 16, 0.08, math.pi - 0.08); c.stroke()   # дужка
        c.move_to(54, 56); c.line_to(54, 61); c.stroke()            # ножка
        for x in (31, 49.5, 68): rrect(c, x, 66, 9, 8, 2.4); c.fill()        # клавиши
        c.set_source_rgba(1, 1, 1, .75)
        rrect(c, 31, 78, 46, 8, 2.4); c.fill()                       # пробел
    return s
if __name__ == '__main__':
    out = sys.argv[1]; pal = sys.argv[2] if len(sys.argv) > 2 else 'idle'; size = int(sys.argv[3]) if len(sys.argv) > 3 else 256
    draw(size, pal).write_to_png(out)
