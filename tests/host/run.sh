#!/bin/bash
# Host tests of the DSP of TEXTURE, LOOP, ENVELOPE and GENSEQ and of the recording cores. With a folder as argument, also writes the listening demos there:
#   bash tests/host/run.sh [folder]
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
flags="-O2 -Wall -Wextra -Wshadow -Wdouble-promotion"
sed '/#include/d' ../../lib/Audio/data_waveforms.c | gcc -x c -include stdint.h -DPROGMEM= -c - -o "$out/waves.o"
g++ -std=c++17 $flags -fsanitize=undefined,float-cast-overflow -c ../../lib/Audio/texture_core.cpp -o "$out/core.o"
g++ -std=c++17 -O2 -Wall -Wextra -fsanitize=undefined test_texture.cpp "$out/core.o" "$out/waves.o" -o "$out/test"
"$out/test"
for f in loop_core loop_tones; do g++ -std=c++17 $flags -fsanitize=undefined,float-cast-overflow -c ../../lib/Audio/$f.cpp -o "$out/$f.o"; done
g++ -std=c++17 -O2 -Wall -Wextra -fsanitize=undefined test_loop.cpp "$out/loop_core.o" "$out/loop_tones.o" -o "$out/loop"
"$out/loop"
g++ -std=c++17 $flags -fsanitize=undefined,float-cast-overflow -c ../../lib/Audio/env_core.cpp -o "$out/env_core.o"
g++ -std=c++17 -O2 -Wall -Wextra -fsanitize=undefined test_env.cpp "$out/env_core.o" -o "$out/env"
g++ -std=c++17 $flags -fsanitize=undefined,address test_record.cpp -o "$out/record"
"$out/record"
"$out/env"
g++ -std=c++17 $flags -fsanitize=undefined,address ../../lib/Audio/gen_core.cpp test_gen.cpp -o "$out/gen"
"$out/gen"
if [ -n "$1" ]; then
  g++ -std=c++17 -O2 -Wall -Wextra -fsanitize=undefined render_texture.cpp "$out/core.o" "$out/waves.o" -o "$out/render"
  "$out/render" "$1"
fi
