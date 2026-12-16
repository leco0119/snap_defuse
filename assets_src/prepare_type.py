"""Pack only font coverage for the C RGB565 renderer. No screen rasterization."""
from pathlib import Path
import os
from PIL import ImageFont
root = Path(__file__).resolve().parents[1]
destination = root / 'build-host' / 'type.inc'
source = root / 'components' / 'app_game_runtime'
path = Path(os.environ.get("SNAP_FONT", "C:/Windows/Fonts/NotoSansSC-VF.ttf"))
if not path.exists():
    raise SystemExit("Set SNAP_FONT to the Noto Sans SC variable TTF.")
chars = set(chr(i) for i in range(32,127))
for file in sorted(source.glob("*.c")):
    chars.update(c for c in file.read_text(encoding='utf-8') if ord(c)>=128)
font = ImageFont.truetype(str(path),40)
font.set_variation_by_axes([750])
data = bytearray()
rows = []
for c in sorted(chars):
    mask, (x,y) = font.getmask2(c, mode="L", anchor="ls")
    w,h = mask.size
    rows.append("{%d,%d,%d,%d,%d,%d,%d},"%(ord(c),len(data),x,y+16,w,h,round(font.getlength(c))))
    data.extend(bytes(mask))
payload = ["static const glyph_t typeface[]={",*rows,"};","static const uint8_t coverage[]={"]
for i in range(0,len(data),64):
    payload.append(",".join(map(str,data[i:i+64]))+",")
payload.append("};")
content="\n".join(payload)+"\n"
destination.parent.mkdir(exist_ok=True)
if not destination.exists() or destination.read_text()!=content:
    destination.write_text(content,encoding='ascii')
