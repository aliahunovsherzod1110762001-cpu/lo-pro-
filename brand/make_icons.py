# Собирает все значки программы: app.ico, значки трея и логотип Lo Pro для «О программе».
import sys, io; sys.path.insert(0, '.')
import icon
from PIL import Image
def to_pil(surf):
    b = io.BytesIO(); surf.write_to_png(b); b.seek(0); return Image.open(b).convert('RGBA')
def save_ico(path, imgs):
    imgs = sorted(imgs, key=lambda i: -i.width)
    imgs[0].save(path, format='ICO', sizes=[(i.width, i.height) for i in imgs], append_images=imgs[1:])
save_ico('../app.ico', [to_pil(icon.draw(s, 'idle')) for s in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
for name, pal in (('tray_rec', 'listen'), ('tray_load', 'load')):
    save_ico('../%s.ico' % name, [to_pil(icon.draw(s, pal)) for s in (16, 20, 24, 32, 40, 48)])
fox = Image.open('lopro-fox.png').convert('RGBA')
save_ico('../lopro.ico', [fox.resize((s, s), Image.LANCZOS) for s in (56, 70, 84, 112, 128)])
to_pil(icon.draw(512, 'idle')).save('icon-512.png')
print('ok')
