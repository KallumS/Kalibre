#!/bin/zsh
# bwsort.sh : Bitwig's one-file exports, "<song> <dp|hand> <a|b|c> Master.*", each moved to its song's own folder
cd "$HOME/Documents/Kalibre Share/Bitwig tests"
find . -type f \( -name "* a Master.*" -o -name "* b Master.*" -o -name "* c Master.*" \) | while read -r f; do n="${${f:t}%% Master.*}"; p="${n##* }"; n="${n% *}"; w="${n##* }"; n="${n% *}"; [[ -d "$n/$w/$p" ]] && mv -n "$f" "$n/$w/$p/" 2>/dev/null; done; true
