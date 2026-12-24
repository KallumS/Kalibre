#!/bin/zsh
# all.sh SONG [WHERE]: collect Cubase's exports, then every comparison at once
cd "${0:h}"; w="${2:-Cubase from DAWproject}"; ./collect.sh "$1" "$w" >/dev/null; o=$(mktemp -d)
for s in formats tracks after; do ../23-december/audio-uat/m.sh "$PWD/$s.py" "$1" "$w" > $o/$s 2>&1 & done; wait
ls "../../../../Cubase tests/$1/$w/Mixdown" | tr '\n' ';'; echo; cat $o/formats $o/tracks $o/after
