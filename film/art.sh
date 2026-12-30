#!/bin/zsh
# Makes the film's pictures: torn capitals from Anton, and the app's own screens with round corners.
# ./art.sh TERMINAL.png CHAT.png PHONE_LIST.png PHONE_CHAT.png
set -eu
cd "${0:A:h}/art"
RED='#DC1E38'; INK='#050607'; PAPER='#F6F4F2'
# name, words, colour, height of the letters in points on a 960 x 540 stage (twice that in dots)
word() {
  magick -background none -fill white -font Anton.ttf -pointsize $(( $4 * 2 )) label:"$2" -trim +repage -bordercolor none -border 14 _a.png
  local z=$(magick identify -format '%wx%h' _a.png)
  # Noise at two sizes pushes the outline about; the cut makes it sharp again.
  magick -size $z -seed ${#2} plasma:grey50-grey50 +noise Random -colorspace Gray -blur 0x3 -auto-level _n.png
  magick _a.png -alpha extract _n.png -compose Displace -define compose:args=9x9 -composite -blur 0x0.8 -level 42%,58% _m.png
  magick -size $z xc:"$3" _m.png -alpha off -compose CopyOpacity -composite "$1.png"
}
# the same on a torn patch
stamp() {
  word _w "$2" "$4" $5
  local w=$(magick identify -format '%w' _w.png) h=$(magick identify -format '%h' _w.png); local W=$((w + 44)) H=$((h + 28))
  magick -size $((W+28))x$((H+28)) xc:black -fill white -draw "rectangle 14,14 $((W+13)),$((H+13))" _p.png
  magick -size $((W+28))x$((H+28)) xc:grey50 -seed 7 +noise Random -colorspace Gray -blur 0x4 -auto-level _n.png
  magick _p.png _n.png -compose Displace -define compose:args=10x10 -composite -blur 0x0.8 -level 42%,58% _m.png
  magick -size $((W+28))x$((H+28)) xc:"$3" _m.png -alpha off -compose CopyOpacity -composite _w.png -gravity center -compose Over -composite "$1.png"
}
word rust 'RUST' $PAPER 420; word blood 'BLOOD' $INK 420
word sameapp 'SAME APP' $PAPER 250; word newblood 'NEW BLOOD' $RED 250
word git 'GIT' $INK 420; word servers 'SERVERS' $PAPER 330; word deploys 'DEPLOYS' $INK 330; word limits 'LIMITS' $RED 360
word x2 '2×' $INK 380
word parcel 'PARCEL' $PAPER 260
stamp terminals 'TERMINALS' $PAPER $INK 60; stamp chat 'CHAT' $PAPER $INK 60; stamp phone 'ON THE PHONE TOO' $PAPER $INK 60
stamp smaller '7× SMALLER' $RED $INK 120; stamp less '40% LESS CPU' $RED $INK 104; stamp written 'WRITTEN IN BLOOD' $RED $INK 64
round() { magick "$1" -resize $3 \( +clone -alpha extract -fill black -colorize 100 -fill white -draw "roundrectangle 0,0 %[fx:w-1],%[fx:h-1] $4,$4" \) -alpha off -compose CopyOpacity -composite -fill none -stroke '#4A4A52' -strokewidth 3 -draw "roundrectangle 1,1 $(( ${3%x} - 2 )),$5 $4,$4" "$2.png"; }
round "$1" mac_terminal 1600x 26 992; round "$2" mac_chat 1600x 26 992; round "$3" phone_list 440x 60 950; round "$4" phone_chat 440x 60 950
rm -f _*.png; magick identify -format '%f %w %h\n' *.png
