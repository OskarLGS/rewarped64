#!/bin/sh
# What a ROM really sounds like: ares' own output written to a file, without passing through any loudspeaker.
#     sh tools/listen.sh <rom> <seconds> <out.wav>
# SDL does it (its "disk" sound driver), and is told to take the sound slower than it is made: when ares does not get there in
# time, the driver fills in with silence, and then nothing can be compared. It is the game's music: not to be published.
# To compare with the PC: R64_WAV=<file> in the trace (docs/03), and ffmpeg's showspectrumpic of both, one above the other.
[ $# = 3 ] || { sed -n 2,6p "$0"; exit 1; }
[ -f build/tools.env ] && . build/tools.env
raw="$3.raw"; rm -f "$raw"
export SDL_AUDIODRIVER=disk SDL_AUDIO_DRIVER=disk SDL_DISKAUDIOFILE="$raw" SDL_AUDIO_DISK_OUTPUT_FILE="$raw"
export SDL_DISKAUDIODELAY=60 SDL_AUDIO_DISK_TIMESCALE=2.5
timeout "$(($2 * 5 / 2 + 5))" "$ARES" --setting Input/Defocus=Block "$1" > "$3.txt" 2>&1
ffmpeg -v error -y -f f32le -ar 48000 -ac 2 -i "$raw" "$3" && rm "$raw"
grep -a "let go unheard" "$3.txt" | tail -1
