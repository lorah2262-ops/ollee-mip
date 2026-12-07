#!/bin/bash
# ST's wireless transport layer and the CMSIS headers, at the versions this firmware was built
# and tested with (v2.2 rebuilt from them is byte-identical to the owner's ollee_fw_v2.2.bin).
set -e
cd "$(dirname "$0")"
mkdir -p .deps && cd .deps
get() {   # repo dir commit
  if [ ! -d "$2/.git" ]; then git init -q "$2"; git -C "$2" remote add origin "https://github.com/STMicroelectronics/$1.git"; fi
  if [ "$(git -C "$2" rev-parse HEAD 2>/dev/null)" != "$3" ]; then
    git -C "$2" fetch -q --depth 1 origin "$3" && git -C "$2" checkout -q FETCH_HEAD
  fi
}
get stm32-mw-wpan    wpan            924ec39fdbf59d6563cdd69304ef00a9cdf217d0   # v1.25.0
get cmsis_core       core            1f0cb46299afcb71934d25ce1763915d407c2a5b   # 6.4.0
get cmsis-device-wb  cmsis-device-wb 05abd6a79e6529765bd10a08cc74553dae7f5da6   # v1.12.4
echo "deps ready in $(pwd)"
