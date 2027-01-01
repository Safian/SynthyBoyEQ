#!/bin/bash
# usage: tools/bench-mpc.sh BENCH PLUGIN.so WORKLOAD:INSTANCES:SECONDS... | test:CASE...
# Runs plugin/EQEngine/benchmarks/mpc-host.cpp (BENCH, built for the device) on an MPC and prints one RESULT line per workload,
# 44.1 kHz and 128 frames (FRAMES changes the block). CPUS=4-7 keeps the run on these cores: the XL has slow cores 0-3 and fast
# cores 4-7, and the MPC application runs its audio threads on the fast ones. PLUGIN.so is a local file, or device:PATH for an installed one.
# With test:CASE, BENCH is the test host test_MPCChoiceListHost (see tools/build-mpc-docker.sh) and CASE one of its cases.
# SBEQ_TRACE=1 prints the time of every callback of "+recall" and "+switch" with its distance from the last change.
# MPC_SHELL is the command that runs its arguments on the device, MPC_LOCK the directory that serves as the device lock.
# The MPC application is stopped for the runs and started again: an unsaved project is lost, so look at the screen first.
set -euo pipefail
case "${1:-}" in -h|--help|"") sed -n '2,9p' "$0"; exit 0;; esac
[ $# -ge 3 ] && [ -f "$1" ] && [ -n "${MPC_SHELL:-}" ] && [ -n "${MPC_LOCK:-}" ] || { sed -n '2,9p' "$0" >&2; exit 2; }
bench=$1 plugin=$2; shift 2
for c in "$@"; do [[ $c =~ ^(test:[a-z]+|[a-z0-9@+-]+:[12]:[0-9]+)$ ]] || { echo "Not a case: $c" >&2; exit 2; }; done
device() { $MPC_SHELL "$@"; }
mkdir "$MPC_LOCK" || { echo "The device is in use: $MPC_LOCK" >&2; exit 1; }
dir=
cleanup() { [ -z "$dir" ] || device "rm -rf '$dir'; pidof MPC >/dev/null || systemctl start acvs"; rmdir "$MPC_LOCK"; }
trap cleanup EXIT
dir=$(device "mktemp -d /tmp/sbeq-bench-XXXXXX"); [[ $dir =~ ^/tmp/sbeq-bench-[A-Za-z0-9]+$ ]]
device "cat > $dir/bench && chmod 755 $dir/bench && touch $dir/synthyboyeq-overlay-off" < "$bench"
if [[ $plugin == device:* ]]; then path=${plugin#device:}; else path=$dir/plugin.so; device "cat > $path" < "$plugin"; fi
device "sha256sum '$path'; systemctl stop acvs"
failed=0
for c in "$@"; do
 if [[ $c == test:* ]]; then args=${c#test:}; else IFS=: read -r load instances seconds <<< "$c"; args="44100 ${FRAMES:-128} $load $instances $seconds"; fi
 device "cd $dir && ${SBEQ_TRACE:+SBEQ_TRACE=1} MPCKIT_TMP_DIR=$dir SYNTHYBOYEQ_LOG=$dir/eq.log ${CPUS:+taskset -c $CPUS} ./bench '$path' $args" < /dev/null || { echo "FAILED $c" ; failed=1; }
done
exit $failed
