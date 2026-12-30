#!/bin/zsh
# Draws assets/banner.png: the film's torn capitals under blood running from the top edge. Needs ImageMagick.
set -eu
cd "${0:A:h}"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
FONT=../film/art/Anton.ttf; RED='#DC1E38'; PAPER='#F6F4F2'
word() { # file, words, colour, size
  magick -background none -fill white -font $FONT -pointsize $4 label:"$2" -trim +repage -bordercolor none -border 14 $T/a.png
  local z=$(magick identify -format '%wx%h' $T/a.png)
  magick -size $z -seed ${#2} plasma:grey50-grey50 +noise Random -colorspace Gray -blur 0x3 -auto-level $T/n.png
  magick $T/a.png -alpha extract $T/n.png -compose Displace -define compose:args=9x9 -composite -blur 0x0.8 -level 42%,58% $T/m.png
  magick -size $z xc:"$3" $T/m.png -alpha off -compose CopyOpacity -composite $T/$1.png
}
word parcel PARCEL $PAPER 350; word blood BLOOD $RED 350
python3 -I - > $T/drips.svg <<'P'
import random
random.seed(23); x=-30; d='M-40,-40 L-40,46 '
while x<2600:
    w=random.randint(26,64); far=random.random()>.62
    long=random.randint(150,420) if far and not 980<x<1500 else random.randint(50,120)
    r=w/2; gap=random.randint(26,70)
    d+=f'L{x},46 C{x+6},56 {x+w*.18:.0f},80 {x+w*.18:.0f},{long-r:.0f} C{x-w*.1:.0f},{long+r*1.1:.0f} {x+w*1.1:.0f},{long+r*1.1:.0f} {x+w*.82:.0f},{long-r:.0f} C{x+w*.82:.0f},80 {x+w-6},56 {x+w},46 '
    x+=w+gap
d+='L2620,46 L2620,-40 Z'
print(f'<svg xmlns="http://www.w3.org/2000/svg" width="2560" height="1280"><rect width="2560" height="1280" fill="#000000"/><path d="{d}" fill="#ffffff"/></svg>')
P
sips -s format png ../ParcelBlood.icns --out $T/icon.png >/dev/null
# The drips are cut out of a red that is dark where it leaves the edge.
magick $T/drips.svg -alpha off -colorspace Gray $T/cut.png
magick -size 2560x440 gradient:'#6E0818'-"$RED" -background "$RED" -extent 2560x1280 $T/cut.png -alpha off -compose CopyOpacity -composite $T/drips.png
W=$(magick identify -format %w $T/parcel.png)
magick -size 2560x1280 xc:'#08070A' \( -size 2560x1280 radial-gradient:'#3A0A14'-black \) -compose Screen -composite -compose Over \
  $T/drips.png -composite \
  \( $T/icon.png -resize 360x360 \) -geometry +130+550 -composite \
  $T/parcel.png -geometry +520+550 -composite $T/blood.png -geometry +$(( 520 + W + 30 ))+550 -composite \
  -font $FONT -fill "$PAPER" -pointsize 76 -annotate +532+1050 'CODE, BUILD, SHIP, MANAGE.' \
  -fill '#A79CA0' -pointsize 48 -annotate +534+1132 'One native home for every project, written in Blood.' -depth 8 -strip banner.png
