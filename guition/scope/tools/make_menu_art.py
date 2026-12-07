"""Generate compact LVGL alpha masks for the Russian labels."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont

labels = {
    'title': 'ЦИФРОВОЙ ОСЦИЛЛОГРАФ', 'scope': 'ОСЦИЛЛОГРАФ',
    'setup': 'НАСТРОЙКИ', 'spare': 'РЕЗЕРВ', 'help': 'ПОМОЩЬ',
    'about': 'О ПРОГРАММЕ', 'hint': 'КОСНИСЬ ПЛИТКИ',
}
font = ImageFont.truetype(sys.argv[1], 25)
chunks = ['#include "menu_art.h"']
head = ['#pragma once', '#include "lvgl.h"']
for key, label in labels.items():
    l, t, r, b = font.getbbox(label)
    w, h = r-l, b-t
    image = Image.new("L", (w, h))
    ImageDraw.Draw(image).text((-l, -t), label, font=font, fill=255)
    pixels = image.tobytes()
    chunks.append(f'static const uint8_t {key}_px[] = {{')
    chunks += [','.join(map(str, pixels[i:i+32])) + ',' for i in range(0, len(pixels), 32)]
    chunks.append('};')
    chunks.append(f'const lv_image_dsc_t art_{key} = {{.header = {{.magic=LV_IMAGE_HEADER_MAGIC,'
                  f'.cf=LV_COLOR_FORMAT_A8,.w={w},.h={h},.stride={w}}},'
                  f'.data_size=sizeof {key}_px,.data={key}_px}};')
    head.append(f'extern const lv_image_dsc_t art_{key};')
p = Path(__file__).resolve().parents[1] / 'main'
(p/'menu_art.c').write_text('\n'.join(chunks)+'\n')
(p/'menu_art.h').write_text('\n'.join(head)+'\n')
