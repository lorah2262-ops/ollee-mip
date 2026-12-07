#!/bin/bash
# Emulator tests (unicorn, a mock wireless core): the v2 suite (~5 min), the v3.0 Pulse tests (~2 min)
# the 3.8 time tools / games / data bank tests (~10 min) and the 3.9 art faces (~8 min).
#   ./test.sh        all      ./test.sh quick   v3.0, 3.8 and 3.9
set -e
cd "$(dirname "$0")"
./build.sh sim_v2 -DSIM_NOWIN -DFASTSIM > /dev/null
./build.sh sim_v2win -DFASTSIM > /dev/null
python3 test_v30.py
python3 test_v38.py
python3 test_v39.py
[ "$1" = quick ] || python3 test_v2.py | tee /tmp/v2.txt | tail -3
[ "$1" = quick ] || grep -q "ALL PASS" /tmp/v2.txt
