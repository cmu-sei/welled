#!/bin/bash
#	Copyright 2026 Carnegie Mellon University. All Rights Reserved.
#
#	NO WARRANTY. THIS CARNEGIE MELLON UNIVERSITY AND SOFTWARE ENGINEERING
#	INSTITUTE MATERIAL IS FURNISHED ON AN "AS-IS" BASIS. CARNEGIE MELLON
#	UNIVERSITY MAKES NO WARRANTIES OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
#	AS TO ANY MATTER INCLUDING, BUT NOT LIMITED TO, WARRANTY OF FITNESS FOR
#	PURPOSE OR MERCHANTABILITY, EXCLUSIVITY, OR RESULTS OBTAINED FROM USE OF
#	THE MATERIAL. CARNEGIE MELLON UNIVERSITY DOES NOT MAKE ANY WARRANTY OF
#	ANY KIND WITH RESPECT TO FREEDOM FROM PATENT, TRADEMARK, OR COPYRIGHT
#	INFRINGEMENT.
#
#	Released under a GNU GPL 2.0-style license, please see license.txt or
#	contact permission@sei.cmu.edu for full terms.
#
#	[DISTRIBUTION STATEMENT A] This material has been approved for public
#	release and unlimited distribution.  Please see Copyright notice for
#	non-US Government use and distribution. Carnegie Mellon® and CERT® are
#	registered in the U.S. Patent and Trademark Office by Carnegie Mellon
#	University.
#
#	DM17-0952
#
# Start wmasterd with the stream transport on loopback and run the e2e client.
# Usage: stream_e2e.sh <wmasterd binary> <test binary> [gelled-ctrl binary]
set -euo pipefail
WM=$1
TEST=$2
CTRL=${3:-}
PORT=$((20000 + RANDOM % 20000))
LOG=$(mktemp)
trap 'kill "${PID:-}" 2>/dev/null || true; rm -f "$LOG"' EXIT
# -r: no room check. stdin must stay open or the console thread exits
"$WM" -i -r -t stream -b -R 127.0.0.1 -p "$PORT" < <(exec sleep 30) >"$LOG" 2>&1 &
PID=$!
for _ in $(seq 50); do
	(exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
	sleep 0.1
done
if ! GELLED_CTRL_BIN="$CTRL" "$TEST" "$PORT"; then
	echo "wmasterd log:"; tail -20 "$LOG"
	exit 1
fi
# a restarted wmasterd must bind the same port at once (SO_REUSEADDR before bind),
# even with connections from the tests above in TIME_WAIT
kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null || true
"$WM" -i -r -t stream -p "$PORT" < <(exec sleep 5) >"$LOG" 2>&1 &
PID=$!
up=0
for _ in $(seq 30); do
	(exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && { up=1; break; }
	sleep 0.1
done
[ "$up" = 1 ] || { echo "wmasterd could not rebind port $PORT after a restart"; tail -5 "$LOG"; exit 1; }
kill -0 "$PID" 2>/dev/null || { echo "wmasterd died"; tail -20 "$LOG"; exit 1; }
