from pathlib import Path
import struct
from PIL import Image, ImageOps
root=Path(__file__).resolve().parents[1]
source=Image.open(root/'assets/os-tan.png').convert('RGB')
# Preserve composition/proportions; this is a VGA asset conversion.
fit=ImageOps.contain(source,(320,178),Image.Resampling.LANCZOS)
canvas=Image.new('RGB',(320,178),'white')
canvas.paste(fit,((320-fit.width)//2,(178-fit.height)//2))
indexed=canvas.quantize(colors=240,method=Image.Quantize.MEDIANCUT)
palette=bytes(c>>2 for c in indexed.getpalette()[:720])
pixels=bytes(p+16 for p in indexed.tobytes())
output=root/'build/WALLPAPR.VGP'
output.write_bytes(b'VGP1'+struct.pack('<HH',320,178)+palette+pixels)
print('VGA wallpaper:',output.name,len(output.read_bytes()))
