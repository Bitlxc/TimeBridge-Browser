"""Regenerate the two local-image manual acceptance fixtures (host-only)."""
from pathlib import Path
from PIL import Image, ImageDraw
out = Path(__file__).resolve().parent/'sample'
im = Image.new('RGBA',(1215,479),(0,0,0,0)); d=ImageDraw.Draw(im)
d.rectangle((0,0,1214,59),fill=(22,112,155,255))
for x in range(0,1215,2): d.line((x,60,x,478),fill=(200,34,50,255))
d.line((1214,60,1214,478),fill=(20,200,35,255)); im.save(out/'local-half.png')
im=Image.new('RGB',(4000,3000),'#286795'); d=ImageDraw.Draw(im)
for i in range(0,4000,16): d.line((i,0,0,3000-i//2),fill='#badcd0',width=3)
d.rectangle((1000,1100,3000,1900),fill='#ffad55'); im.save(out/'local-large.jpg',quality=86)
