#!/bin/zsh
# Runs the film with a Bloodshot 0.1.1 source folder: BLOODSHOT=… ./film.sh verify | stills | render OUT.mp4
# The film is kept as .film, or the app would be built with it.
set -eu
D="${0:A:h}"; cd "${BLOODSHOT:?the folder of Bloodshot}"; export PARCEL_FILM_ART="$D/art"
rm -f src/examples/flagship/parcel_blood.blood; cp "$D/parcel_blood.film" src/examples/flagship/parcel_blood.blood
case "${1:-verify}" in
  verify) ./scripts/bloodshot verify parcel_blood ;;
  # Its check takes the words that land larger than the frame for a mistake; they are meant to.
  render) ./scripts/bloodshot render parcel_blood "${2:?where to}" --no-verify ;;
  *) ./scripts/bloodshot build parcel_blood && ./target/parcel_blood "$@" ;;
esac
