#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The user half of scripts/extension-tour.sh: starts a GNOME Shell with the
# extension switched on, and goes through what a person would do to the tiles.
# Prints one line per question and exits 1 if any answer is wrong.

set -uo pipefail

uuid=climat@JowiAoun.github.io
schema=org.gnome.shell.extensions.climat
wrong=0

# The answer to one expression, evaluated inside the shell. gdbus prints
# (true, '"the answer"').
ask() {
  timeout 8 gdbus call --session --dest org.gnome.Shell --object-path /org/gnome/Shell \
    --method org.gnome.Shell.Eval "$1" 2>&1 \
    | sed "s/^(true, '//; s/')\$//; s/^\"//; s/\"\$//"
}

# expect <what it means> <the answer wanted> <command...>
#
# Asks until the answer is the wanted one, for WITHIN seconds.
expect() {
  local what="$1" wanted="$2" got="" tries=0
  shift 2
  while [ "$tries" -lt $((${WITHIN:-8} * 5)) ]; do
    got="$("$@")"
    if [ "$got" = "$wanted" ]; then
      printf 'ok     %s\n' "$what"
      return
    fi
    sleep 0.2
    tries=$((tries + 1))
  done
  printf 'WRONG  %s: wanted "%s", got "%s"\n' "$what" "$wanted" "$got"
  wrong=$((wrong + 1))
}

set_to() {
  gsettings --schemadir "$HOME/.local/share/gnome-shell/extensions/$uuid/schemas" \
    set "$schema" "$1" "$2"
}

picture() {
  timeout 8 gdbus call --session --dest org.gnome.Shell.Screenshot \
    --object-path /org/gnome/Shell/Screenshot \
    --method org.gnome.Shell.Screenshot.Screenshot false false "/out/$1.png" > /dev/null 2>&1
}

hosts() { pgrep -fc '^/climat/widgets/climat-widget'; }
listed() { grep -c . /out/list.log; }
complaints() { grep -c "JS ERROR\|climat: .*could not\|extensions/$uuid" /out/shell.log; }

gsettings set org.gnome.shell enabled-extensions "['$uuid']"
gsettings set org.gnome.shell welcome-dialog-last-shown-version 99
# The pointer starts in the top left corner, which would open the overview.
gsettings set org.gnome.desktop.interface enable-hot-corners false

# --unsafe-mode is what lets `ask` in. --headless is safe here, where there is no
# seat to take: scripts/shell-probe.sh has why it is not on your own machine.
gnome-shell --version
gnome-shell --headless --wayland --no-x11 --virtual-monitor 1500x1300 --unsafe-mode \
  > /out/shell.log 2>&1 &
shell_pid=$!
trap 'kill "$shell_pid" 2> /dev/null; wait "$shell_pid" 2> /dev/null' EXIT

desktop="1 true 0"

WITHIN=30 expect "the shell answers" ready ask "$(cat /tour/tour.js)"
WITHIN=20 expect "the tiles are a desktop window, everywhere, under everything" \
  "$desktop" ask "tour.tiles()"
expect "the extension is on, with no error" 1 ask "tour.state()"
expect "they are 24 px from the top right of the work area" "24 24" ask "tour.gaps('top', 'right')"
expect "they are not in alt-tab" false ask "tour.inAltTab()"
expect "the extension started the weather service, and the top bar has read it" "23°" ask "tour.bar()"
expect "the overview closes" false ask "tour.overview()"
sleep 1
picture 1-tiles

gjs /tour/window.js > /out/window.log 2>&1 &
window_pid=$!
expect "an ordinary window opens over part of them" "400 80 900 500" \
  ask "tour.place('ordinary', 400, 80, 900, 500)"
sleep 0.5
ask "tour.clickTiles()" > /dev/null
expect "a click reaches the tiles" "Climat widgets" ask "tour.focus()"
sleep 0.5
expect "and leaves them under it" "Climat widgets, ordinary" ask "tour.stack()"
picture 2-under-a-window
kill "$window_pid"

pkill -9 -f '^/climat/widgets/climat-widget'
WITHIN=1 expect "tiles that crash are gone at once" "" ask "tour.tiles()"
expect "and come back" "$desktop" ask "tour.tiles()"

set_to show-indicator false
expect "the top bar can be switched off" none ask "tour.bar()"
set_to show-indicator true
expect "and on" "23°" ask "tour.bar()"

set_to anchor bottom-left
expect "the tiles move to another corner" "24 24" ask "tour.gaps('bottom', 'left')"
set_to margin 60
expect "and further from it" "60 60" ask "tour.gaps('bottom', 'left')"

set_to widgets "[]"
WITHIN=1 expect "with every tile switched off there are none" "" ask "tour.tiles()"
set_to widgets "['uv-dial', 'aqi-dial']"
expect "two tiles stand in one column" tall ask "tour.shape()"
set_to columns 2
expect "and lie in two" wide ask "tour.shape()"
expect "still in their corner" "60 60" ask "tour.gaps('bottom', 'left')"
set_to place 1
sleep 0.5
expect "another place does not lose them" "$desktop" ask "tour.tiles()"
expect "one tile program is running" 1 hosts
sleep 0.5
picture 3-two-tiles

# What the lock screen does: extensions are switched off for as long as it is up.
gsettings set org.gnome.shell enabled-extensions "[]"
WITHIN=2 expect "switched off, the tiles go" "" ask "tour.tiles()"
expect "and the program with them" 0 hosts
expect "and the top bar" none ask "tour.bar()"
gsettings set org.gnome.shell enabled-extensions "['$uuid']"
expect "switched on again, they are back" "$desktop" ask "tour.tiles()"

timeout 10 gnome-extensions prefs "$uuid" > /out/prefs.log 2>&1
expect "the settings window opens" "700 60 700 1200" \
  ask "tour.place('Climat weather widgets', 700, 60, 700, 1200)"
expect "and it is given all ten tiles" 10 listed
sleep 1
picture 4-settings

expect "nothing went wrong in the shell's log" 0 complaints

(cd /out && convert 1-tiles.png 2-under-a-window.png 3-two-tiles.png 4-settings.png \
  -resize 50% +append tour.png) 2> /dev/null

[ "$wrong" -eq 0 ]
