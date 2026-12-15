#!/usr/bin/env bash
# Plays Counter-Strike Nexon: Revived on Linux / Steam Deck without the launcher (#18, #73): Steam starts the game with
# Proton as usual, and this wrapper around Steam's command patches the game (csnz-patch.py, a no-op once done), makes
# the server's certificate (once), starts the local server (CSNZ_Server.exe) in the game's own Proton prefix, starts
# the game with the mod's argument and stops the server when the game closes. The launcher's Play for offline play,
# without the Steam bridge (online lobby, LAN) and the lost maps.
#
# Steam > Counter-Strike Nexon > Properties > General > Launch Options (the mod unzipped into ~/csnz, for example):
#     bash ~/csnz/mod/tools/linux/csnz.sh %command%
# The wrapper's log: mod/logs/csnz-linux.log; the server's: mod/server/server.log. Problems: bash csnz-report.sh.
#
# Steam's command is the Steam Linux Runtime and Proton with the verb "waitforexitandrun" and the game's exe, roughly
#     .../SteamLinuxRuntime_4/_v2-entry-point --verb=waitforexitandrun -- .../proton waitforexitandrun .../cstrike-online.exe
# "waitforexitandrun" first waits until every program in the prefix has ended: with the server in it, the game would
# never start. So both the server and the game get the verb "run" (umu-run reads it from PROTON_VERB), and the server's
# command is Steam's own with CSNZ_Server.exe in place of the game: same Proton, same runtime, same prefix.
set -o nounset -o pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mod="$(cd "$here/../.." && pwd)"
srv="$mod/server/CSNZ_Server/bin"
mkdir -p "$mod/logs"
log="$mod/logs/csnz-linux.log"
say() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" | tee -a "$log" >&2; }

if [[ $# -eq 0 ]]; then
    echo "usage: bash $0 %command%   (in the game's Launch Options in Steam)" >&2
    exit 2
fi

game_exe=""
for a in "$@"; do
    case "$a" in *[/\\]cstrike-online.exe | cstrike-online.exe) game_exe="$a" ;; esac
done
if [[ -z "$game_exe" ]]; then
    say "No cstrike-online.exe in the command, started as it is: $*"
    exec "$@"
fi
say "=== Play: $*"
# for csnz-report.sh: where the game is
dirname "$game_exe" >"$mod/logs/csnz-linux-game.txt" 2>/dev/null

# 1. the patches (Steam's "Verify integrity" or a game update undoes them) and the certificate
if ! python3 "$here/csnz-patch.py" apply "$(dirname "$game_exe")" >>"$log" 2>&1; then
    say "The game couldn't be patched (see $log): not started."
    exit 1
fi
bash "$here/make_server_cert.sh" >>"$log" 2>&1 || { say "The server's certificate couldn't be made (see $log): not started."; exit 1; }

# 2. Steam's command with the verb "run", and the same command for the server
game_cmd=() server_cmd=()
seen=0
for a in "$@"; do
    case "$a" in
        waitforexitandrun) a=run ;;
        --verb=waitforexitandrun) a=--verb=run ;;
    esac
    game_cmd+=("$a")
    if [[ $seen -eq 0 ]]; then
        if [[ "$a" == "$game_exe" ]]; then server_cmd+=("$srv/CSNZ_Server.exe"); seen=1; else server_cmd+=("$a"); fi
    fi
done
export PROTON_VERB=run

# the server listens on TCP 30002 (0x7532)
listening() { grep -qE '^ *[0-9]+: [0-9A-F]{8}:7532 [0-9A-F]{8}:[0-9A-F]{4} 0A ' /proc/net/tcp 2>/dev/null; }

# the PIDs of a Windows program in the prefix: its command line starts with its own Windows path
# ("Z:\...\CSNZ_Server.exe"); Proton's wrappers (python3 proton, steam.exe) only have it as an argument
win_pids() {
    local p argv0
    for p in /proc/[0-9]*; do
        [[ -O "$p" ]] || continue
        argv0="$(tr '\0' '\n' <"$p/cmdline" 2>/dev/null | head -n 1)"
        case "${argv0,,}" in *"$1") echo "${p#/proc/}" ;; esac
    done
}

started=0
fifo=""
stop_server() {
    [[ $started -eq 1 ]] || return 0
    started=0
    local p
    for p in $(win_pids csnz_server.exe); do kill "$p" 2>/dev/null; done
    for _ in $(seq 20); do kill -0 "$server_pid" 2>/dev/null || break; sleep 0.5; done
    kill "$server_pid" 2>/dev/null
    [[ -n "$fifo" ]] && rm -f "$fifo"
    say "Local server stopped."
}
trap 'stop_server' EXIT
trap 'exit 130' INT TERM

if listening; then
    say "A local server is already running: using it."
else
    # its console input stays open (it spins on the end of its input): a FIFO opened for reading and writing never ends
    fifo="$(mktemp -u "${XDG_RUNTIME_DIR:-/tmp}/csnz-server.XXXXXX")"
    if ! mkfifo -m 600 "$fifo"; then
        say "Couldn't make $fifo for the server's input: the game isn't started."
        exit 1
    fi
    (cd "$srv" && exec "${server_cmd[@]}" 0<>"$fifo") >"$mod/server/server.log" 2>&1 &
    server_pid=$!
    started=1
    # Proton's first start in a prefix can take a while
    for _ in $(seq 180); do
        listening && break
        kill -0 "$server_pid" 2>/dev/null || break
        sleep 0.5
    done
    if ! listening; then
        say "The local server didn't open port 30002 (see $mod/server/server.log): the game isn't started."
        exit 1
    fi
    say "Local server started."
fi

# 3. the game, from its Bin folder (it reads its files from there, as the launcher starts it); its built-in browser gets
# a closed proxy so it can't reach the internet.
# Proton's steam.exe, which started the game, waits for every program in the prefix to end before it returns, the server
# too (Steam Deck, 2026-12-12): so the game's own process is watched, and the server is stopped once it's gone.
cd "$(dirname "$game_exe")" || exit 1
"${game_cmd[@]}" --proxy-server=http://127.0.0.1:9 &
game_pid=$!
# (the prefix is up already, the server runs in it: the game shows up within seconds)
for _ in $(seq 240); do
    [[ -n "$(win_pids cstrike-online.exe)" ]] && break
    kill -0 "$game_pid" 2>/dev/null || break
    sleep 0.5
done
if [[ -z "$(win_pids cstrike-online.exe)" ]]; then
    say "The game didn't start (or closed at once): see the game's Bin/Error.log."
else
    while [[ -n "$(win_pids cstrike-online.exe)" ]]; do sleep 2; done
    say "The game was closed."
fi
# the game's own log says when it closes normally ("Log File Closed" after its last "Log File Opened")
if ! tac "Error.log" 2>/dev/null | grep -am1 -E 'Log File (Opened|Closed)' | grep -q Closed; then
    say "The game didn't close normally. To report it: bash $here/csnz-report.sh (it collects the logs and opens GitHub's form)."
fi
sleep 5 # the server saves the account after the client leaves
stop_server
wait "$game_pid"
