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
# Keep all 8 bits of alpha. Intern repeated four-pixel blocks so the firmware
# can still sample any pixel directly, without unpacking a glyph into RAM.
blocks = {}
indices = []
for i in range(0, len(data), 4):
    block = bytes(data[i:i+4]).ljust(4, b"\0")
    indices.append(blocks.setdefault(block, len(blocks)))
if len(blocks) > 65536:
    raise SystemExit("Glyph coverage needs more than 16 bits per block index")
payload = ["static const glyph_t typeface[]={",*rows,"};","static const uint8_t glyph_blocks[][4]={"]
for block in blocks:
    payload.append("{"+",".join(map(str, block))+"},")
payload.extend(["};","static const uint16_t glyph_block_ids[]={"])
for i in range(0, len(indices), 32):
    payload.append(",".join(map(str,indices[i:i+32]))+",")
payload.append("};")
content="\n".join(payload)+"\n"
destination.parent.mkdir(exist_ok=True)
if not destination.exists() or destination.read_text()!=content:
    destination.write_text(content,encoding='ascii')
