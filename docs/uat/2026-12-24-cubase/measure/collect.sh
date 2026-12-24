#!/bin/zsh
# collect.sh SONG WHERE : Cubase's newest exports (whichever song's folder it used) moved to that song's own folder
C="$HOME/Documents/Kalibre Share/Cubase tests"; T="$C/$1/$2/Mixdown"; mkdir -p "$T"
for d in "$C"/*/Mixdown(N) "$C"/Reference/*/Mixdown(N); do [[ "$d" == "$C/0 "* ]] && continue; for f in "$d"/*(.N); do mv -n "$f" "$T/"; done; done; ls "$T"
