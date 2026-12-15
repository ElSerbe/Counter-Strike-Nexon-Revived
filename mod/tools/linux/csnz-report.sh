#!/usr/bin/env bash
# Makes a problem report on Linux / Steam Deck, for players without the launcher (csnz.sh) or whose launcher doesn't
# start: collects the logs and the system's details (distribution, kernel, graphics card and driver, Proton) into one
# file in mod/logs, and opens GitHub's Linux form (.github/ISSUE_TEMPLATE/linux_report.yml) with them filled in.
#
#     bash ~/csnz/mod/tools/linux/csnz-report.sh [the game's Bin folder]
#
# The game's folder comes from the last csnz.sh start (mod/logs/csnz-linux-game.txt), the argument, or Steam's usual
# libraries. The home folder and the user name are replaced by ~ and <user> in what is collected. Nothing is sent: the
# player drags the file into the form.
set -o nounset -o pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mod="$(cd "$here/../.." && pwd)"
logs="$mod/logs"
mkdir -p "$logs"
repo="https://github.com/ElSerbe/Counter-Strike-Nexon-Revived"
stamp="$(date '+%Y-%m-%d_%H-%M-%S')"
work="$(mktemp -d "${TMPDIR:-/tmp}/csnz-report.XXXXXX")" || exit 1
trap 'rm -rf "$work"' EXIT
dir="$work/linux-report-$stamp"
mkdir -p "$dir"

# ---------------------------------------------------------------- where the game is
game_bin="${1:-}"
if [[ -z "$game_bin" && -f "$logs/csnz-linux-game.txt" ]]; then
    game_bin="$(head -n 1 "$logs/csnz-linux-game.txt")"
fi
if [[ -z "$game_bin" || ! -d "$game_bin" ]]; then
    for steam in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
        vdf="$steam/steamapps/libraryfolders.vdf"
        [[ -f "$vdf" ]] || continue
        while IFS= read -r lib; do
            if [[ -d "$lib/steamapps/common/CSNZ/Bin" ]]; then
                game_bin="$lib/steamapps/common/CSNZ/Bin"
                break 2
            fi
        done < <(sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"/\1/p' "$vdf")
    done
fi
[[ -d "$game_bin" ]] || game_bin=""

# ---------------------------------------------------------------- the system
first() { "$@" 2>/dev/null | head -n 1; }
distro="$(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-${NAME:-unknown}} ${VERSION_ID:-}")"
kernel="$(uname -sr)"
device="Linux"
board="$(cat /sys/devices/virtual/dmi/id/board_name 2>/dev/null)"
product="$(cat /sys/devices/virtual/dmi/id/product_name 2>/dev/null)"
case "$board$product" in *Jupiter* | *Galileo*) device="Steam Deck" ;; esac
cpu="$(first sed -n 's/^model name[[:space:]]*: //p' /proc/cpuinfo)"
ram="$(awk '/MemTotal/ { printf "%.1f GB", $2 / 1048576 }' /proc/meminfo 2>/dev/null)"
gpu="$(first lspci | grep -iE 'vga|3d|display' | sed 's/^[^ ]* //')"
renderer=""
if command -v glxinfo >/dev/null; then
    renderer="$(glxinfo -B 2>/dev/null | sed -n 's/^ *OpenGL renderer string: //p; s/^ *OpenGL version string: /OpenGL /p' | paste -sd ';' -)"
elif command -v vulkaninfo >/dev/null; then
    renderer="$(vulkaninfo --summary 2>/dev/null | sed -n 's/^ *deviceName *= //p; s/^ *driverInfo *= /driver /p' | head -n 2 | paste -sd ';' -)"
fi
session="${XDG_SESSION_TYPE:-?}${XDG_CURRENT_DESKTOP:+, $XDG_CURRENT_DESKTOP}"
[[ -n "${SteamGamepadUI:-}${GAMESCOPE_WAYLAND_DISPLAY:-}" ]] && session="$session, Gaming Mode (gamescope)"

# the Proton of the last csnz.sh start (its command has Proton's path), else Steam's choice for the game (app 273110)
proton="$(grep -o '/[^ ]*/proton ' "$logs/csnz-linux.log" 2>/dev/null | tail -n 1 | awk -F/ '{ print $(NF-1) }')"
if [[ -z "$proton" ]]; then
    for cfg in "$HOME/.local/share/Steam/config/config.vdf" "$HOME/.steam/steam/config/config.vdf"; do
        [[ -f "$cfg" ]] || continue
        proton="$(awk '/"CompatToolMapping"/ { m = 1 } m && /"273110"/ { a = 1 } a && /"name"/ { gsub(/"/, "", $2); print $2; exit }' "$cfg")"
        [[ -n "$proton" ]] && break
    done
fi

mod_version="$(tr -d '[:space:]' <"$mod/VERSION" 2>/dev/null)"
how="csnz.sh"
[[ -f "$logs/launcher.log" && "$logs/launcher.log" -nt "$logs/csnz-linux.log" ]] && how="the launcher"

last_mode="" last_map=""
if [[ -n "$game_bin" ]]; then
    last_mode="$(grep -ao 'mode [0-9]*' "$game_bin/botassist.log" 2>/dev/null | tail -n 1 | cut -d' ' -f2)"
    last_map="$(grep -ao 'cso_connect "[^"]*"' "$game_bin/Error.log" 2>/dev/null | tail -n 1 | cut -d'"' -f2)"
fi
closed="unknown"
if [[ -n "$game_bin" && -f "$game_bin/Error.log" ]]; then
    if tac "$game_bin/Error.log" 2>/dev/null | grep -am1 -E 'Log File (Opened|Closed)' | grep -q Closed; then closed="normally"; else closed="unexpectedly (crash or hang?)"; fi
fi

details="Mod ${mod_version:-?}, started with $how
$device: $distro, $kernel
CPU: ${cpu:-?}, RAM ${ram:-?}
GPU: ${gpu:-?}${renderer:+ ($renderer)}
Proton: ${proton:-unknown}
Session: $session
Game: ${game_bin:+found}${game_bin:-not found}, last closed $closed
Last match: mode ${last_mode:-?}, map ${last_map:-?}"

# ---------------------------------------------------------------- the files
scrub() { sed -e "s#$HOME#~#g" -e "s#\b${USER:-nobody}\b#<user>#g"; }
copy() { # copy <from> <name>: the end of a big log is what matters (GitHub takes files up to 25 MB)
    [[ -f "$1" ]] || return 0
    tail -c 8000000 "$1" | scrub >"$dir/$2"
}
printf '%s\n' "$details" | scrub >"$dir/system.txt"
{
    echo
    echo "--- lspci (graphics)"; lspci -nnk 2>/dev/null | grep -iA3 -E 'vga|3d|display'
    echo "--- glxinfo -B"; glxinfo -B 2>/dev/null
    echo "--- vulkaninfo --summary"; vulkaninfo --summary 2>/dev/null | head -n 60
    echo "--- sound (the bots need a sound device)"; aplay -l 2>/dev/null | head -n 20; pactl info 2>/dev/null | head -n 12
    echo "--- disk space"; df -h "$mod" ${game_bin:+"$game_bin"} 2>/dev/null
    echo "--- python3, openssl (csnz.sh needs them)"; python3 --version 2>&1; openssl version 2>&1
    echo "--- the game's folder"; ls -la "$game_bin" 2>/dev/null | grep -iE 'cstrike-online|hw\.dll|botassist|\.asi|mss32'
} 2>&1 | scrub >>"$dir/system.txt"

copy "$logs/csnz-linux.log" csnz-linux.log.txt
copy "$mod/server/server.log" server.log.txt
copy "$logs/launcher.log" launcher.log.txt
copy "$logs/steambridge.log" steambridge.log.txt
newest_server="$(ls -t "$mod/server/CSNZ_Server/bin/logs/"Server_*.log 2>/dev/null | head -n 1)"
[[ -n "$newest_server" ]] && copy "$newest_server" server-detailed.log.txt
if [[ -n "$game_bin" ]]; then
    copy "$game_bin/Error.log" game-Error.log.txt
    copy "$game_bin/botassist.log" botassist.log.txt
    copy "$game_bin/botassist_crash.log" botassist_crash.log.txt
fi
# Proton's own log (PROTON_LOG=1), if it's recent
proton_log="$HOME/steam-273110.log"
[[ -f "$proton_log" && -n "$(find "$proton_log" -mmin -1440 2>/dev/null)" ]] && copy "$proton_log" proton-steam-273110.log.txt

# one file to drag into the form: .zip if zip is there (GitHub takes .zip and .tgz)
if command -v zip >/dev/null; then
    out="$logs/linux-report-$stamp.zip"
    (cd "$work" && zip -qr "$out" "linux-report-$stamp")
else
    out="$logs/linux-report-$stamp.tgz"
    tar -czf "$out" -C "$work" "linux-report-$stamp"
fi

# ---------------------------------------------------------------- the form
what=""
if [[ -t 0 ]]; then
    echo "What went wrong? One line is enough (the form has room for the details; Enter to skip):"
    IFS= read -r what || what=""
fi
title="[Linux] ${what:0:80}"
urlencode() { # byte by byte, so UTF-8 text comes out right
    local LC_ALL=C s="$1" i c out=""
    for ((i = 0; i < ${#s}; i++)); do
        c="${s:i:1}"
        case "$c" in [a-zA-Z0-9.~_-]) out+="$c" ;; *) out+="$(printf '%%%02X' "'$c")" ;; esac
    done
    printf '%s' "$out"
}
url="$repo/issues/new?template=linux_report.yml&title=$(urlencode "$title")&what=$(urlencode "$what")&details=$(urlencode "$(printf '%s' "$details" | scrub)")"
if [[ -n "$proton" ]]; then url+="&proton=$(urlencode "$proton")"; fi

echo
echo "The report is ready: $out"
echo "Drag it into the form's Logs box. The form (a free GitHub account is needed):"
echo "$url"
if command -v xdg-open >/dev/null && [[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
    xdg-open "$logs" >/dev/null 2>&1 &
    xdg-open "$url" >/dev/null 2>&1 &
fi
