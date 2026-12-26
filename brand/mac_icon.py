# Значок для macOS: тот же знак Lo Pro, но по сетке Apple (квадрат 824 из 1024, мягкая тень).
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cairocffi as cairo, icon
def draw(size):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size); c = cairo.Context(s)
    k = size / 1024.0; inner = icon.draw(max(32, int(824 * k)), 'idle', simple=size <= 32)
    # тень
    for i in range(12, 0, -1):
        c.set_source_rgba(0, 0, 0, 0.018); r = 824 * k; x = 100 * k; y = 100 * k + 10 * k
        icon.rrect(c, x - i * k, y - i * k + 6 * k, r + 2 * i * k, r + 2 * i * k, 185 * k + i * k); c.fill()
    c.save(); c.translate(100 * k, 100 * k); c.scale(824 * k / inner.get_width(), 824 * k / inner.get_height())
    c.set_source_surface(inner, 0, 0); c.paint(); c.restore()
    return s
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
for base in (16, 32, 128, 256, 512):
    draw(base).write_to_png(os.path.join(out, 'icon_%dx%d.png' % (base, base)))
    draw(base * 2).write_to_png(os.path.join(out, 'icon_%dx%d@2x.png' % (base, base)))
print('ok')
