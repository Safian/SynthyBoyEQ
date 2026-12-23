#!/bin/sh
# Check MPC filmstrip cache headroom and optionally clean stale temp_*.img files.
# Ported from SynthyBoy/private/scripts/install-mpc-package.sh.
# Stop acvs before passing --clean-temp.
set -eu

dir=""
min_blocks_pct=5
min_inodes_pct=1
clean_temp=0

usage() {
  echo "Usage: $0 --check-dir DIR [--min-blocks-pct N] [--min-inodes-pct N] [--clean-temp]" >&2
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --check-dir) dir=${2:-}; shift 2 ;;
    --min-blocks-pct) min_blocks_pct=${2:-}; shift 2 ;;
    --min-inodes-pct) min_inodes_pct=${2:-}; shift 2 ;;
    --clean-temp) clean_temp=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) usage; exit 2 ;;
  esac
done

[ -n "$dir" ] || { usage; exit 2; }
[ -d "$dir" ] || { echo "Missing filmstrip directory: $dir" >&2; exit 1; }

if [ "$clean_temp" -eq 1 ]; then
  find "$dir" -maxdepth 1 -type f -name 'temp_*.img' -exec rm -f {} +
fi

# Prefer BusyBox/POSIX stat -f; fall back to df -P / df -i on macOS/BSD.
if stat_out=$(stat -f -c '%a %b %d %c' "$dir" 2>/dev/null); then
  set -- $stat_out
  avail_blocks=$1 total_blocks=$2 avail_inodes=$3 total_inodes=$4
else
  avail_blocks=$(df -Pk "$dir" | awk 'NR==2 {print $4}')
  total_blocks=$(df -Pk "$dir" | awk 'NR==2 {print $2}')
  avail_inodes=$(df -Pi "$dir" | awk 'NR==2 {print $7}')
  total_inodes=$(df -Pi "$dir" | awk 'NR==2 {
    if ($6 ~ /^[0-9]+$/ && $7 ~ /^[0-9]+$/) print $6 + $7; else print 0;
  }')
fi

[ "$total_blocks" -gt 0 ] || { echo "Unable to read block count for $dir" >&2; exit 1; }
blocks_pct=$(( avail_blocks * 100 / total_blocks ))
inodes_pct=100
if [ "${total_inodes:-0}" -gt 0 ]; then
  inodes_pct=$(( avail_inodes * 100 / total_inodes ))
fi

echo "filmstrips dir=$dir blocks_free=${blocks_pct}% (${avail_blocks}/${total_blocks}) inodes_free=${inodes_pct}% (${avail_inodes}/${total_inodes})"
if [ "$blocks_pct" -lt "$min_blocks_pct" ] || [ "$inodes_pct" -lt "$min_inodes_pct" ]; then
  echo "Insufficient filmstrip headroom (need >=${min_blocks_pct}% blocks, >=${min_inodes_pct}% inodes)" >&2
  exit 1
fi
