#!/bin/bash
# The watch's face code (faces.c + pulse_ui.c + custom.c) as WebAssembly, for the browser emulator
# browser emulator (docs/, the GitHub Pages site). Run after changing any face, then commit the
# .wasm with it. Needs clang with the wasm32 target and wasm-ld.
set -e
cd "$(dirname "$0")"
cat > /tmp/wasm_shim.c <<'EOF'
#include <stddef.h>
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char) c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
EOF
clang --target=wasm32 -O2 -nostdlib -fno-builtin -w -Wl,--no-entry -Wl,--strip-all -Wl,--allow-undefined \
  -o ../docs/faces.wasm faces.c /tmp/wasm_shim.c
echo "built docs/faces.wasm ($(stat -c%s ../docs/faces.wasm) bytes)"
