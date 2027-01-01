#!/bin/bash
# usage: tools/install-mpc.sh K61|XL ZIP            install a package; the present installation is kept beside it and restored if anything fails
#        tools/install-mpc.sh K61|XL --restore DIR  put the installation kept in DIR (printed by the install) back
# The only way to put a build on an MPC. Writing over the files of a plug-in that is loaded crashes the MPC application, and it then
# comes back with all Enhancements off. The new files are therefore staged elsewhere and moved in while the application is stopped.
# MPC_SHELL is the command that runs its arguments on the device, MPC_LOCK the directory that serves as the device lock.
# The MPC application is restarted: an unsaved project is lost, so look at the screen first.
set -euo pipefail
[ -n "${MPC_SHELL:-}" ] && [ -n "${MPC_LOCK:-}" ] || { sed -n '2,7p' "$0" >&2; exit 2; }
case "${1:-}" in
 K61) root=/sdcard; arch=arm32; strips=/var/tmp/filmstrips;;
 XL) root=/nvme; arch=arm64; strips=/var/volatile/tmp/filmstrips;;
 *) sed -n '2,7p' "$0" >&2; exit 2;;
esac
m=$1; name='SynthyBoy - VST - SynthyBoyEQ'; target="$root/VST2 Plugins/$name"
lock=$MPC_LOCK
device() { $MPC_SHELL "$@"; }
work=$(mktemp -d); locked=
cleanup() { rm -rf "$work"; [ -z "$locked" ] || rmdir "$lock"; }
trap cleanup EXIT
if [ "${2:-}" = --restore ]; then
 kept=${3:?}; [[ "$kept" =~ ^$root/\.sbeq-[A-Za-z0-9.-]+$ ]] || { echo "Not a kept installation: $kept" >&2; exit 2; }
 mode=restore
else
 [ -f "${2:-}" ] || { sed -n '2,7p' "$0" >&2; exit 2; }
 mode=install
 unzip -q "$2" -d "$work"
 for portable in "$work"/SynthyBoyEQ-*/portable/"$name"; do [ ! -d "$portable" ] || mv "$portable" "$work/"; done # a release archive
 [ -f "$work/$name/VST/synthyboyeq-$arch.so" ] && [ -f "$work/$name/VST/synthyboyeq-overlay-gpu-$arch" ]
 mv "$work/$name" "$work/new"; chmod 755 "$work/new/VST/"*
 (cd "$work/new" && find . -type f ! -name '._*' -print0 | sort -z | xargs -0 shasum -a 256) > "$work/expected.sha256"
 [ "$(wc -l < "$work/expected.sha256")" -gt 250 ]
fi
mkdir "$lock" || { echo "$m is in use (device lock exists)" >&2; exit 1; }
locked=1
if [ $mode = install ]; then
 kept=$(device "mktemp -d '$root/.sbeq-XXXXXX'"); [[ "$kept" =~ ^$root/\.sbeq-[A-Za-z0-9]+$ ]]
 COPYFILE_DISABLE=1 tar --format=ustar -cf - -C "$work" new expected.sha256 | device "cd '$kept' && tar xf - && cd new && sha256sum -c ../expected.sha256 >../stage-check.log"
fi
device "kept='$kept' target='$target' mode=$mode strips='$strips' sh -s" <<'REMOTE'
set -eu
[ -d "$target" ]
[ "$mode" = install ] && incoming=$kept/new outgoing=$kept/previous || { incoming=$kept/previous; outgoing=$kept/replaced; }
[ -d "$incoming" ] && [ ! -e "$outgoing" ]
old_pid=$(pidof MPC || :)
undo() {
 s=$?; trap - EXIT
 if [ $s -ne 0 ]; then
  echo "Failed: the installation that was there before is put back" >&2
  if [ -d "$outgoing" ]; then systemctl stop acvs || :; [ ! -d "$target" ] || mv "$target" "$kept/rejected"; mv "$outgoing" "$target"; fi
  systemctl start acvs
 fi
 exit $s
}
trap undo EXIT
systemctl stop acvs
mv "$target" "$outgoing"; mv "$incoming" "$target"
[ "$mode" != install ] || (cd "$target" && sha256sum -c "$kept/expected.sha256" >"$kept/installed-check.log")
rm -f "$strips"/temp_*.img
sync; systemctl start acvs
n=0; while ! pidof MPC >/dev/null || [ "$(pidof MPC)" = "$old_pid" ]; do n=$((n+1)); [ $n -lt 30 ]; sleep 1; done
pid=$(pidof MPC); sleep 5; [ "$(pidof MPC)" = "$pid" ]
trap - EXIT
echo "MPC application $pid runs; $mode done; the other installation is in $kept"
REMOTE
