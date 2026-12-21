#!/bin/sh
set -eu

cd "$(dirname "$0")/../.."
CXX="${CXX:-c++}"
CC="${CC:-cc}"
BUILD=build-host-tests

mkdir -p "$BUILD"

"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/fmac_test.cpp -o "$BUILD/fmac_test"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/knob_gate_test.cpp -o "$BUILD/knob_gate_test"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/va_test.cpp src/engines/va_engine.cpp -o "$BUILD/va_test"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/wt_test.cpp src/engines/wavetable_engine.cpp \
	src/engines/va_engine.cpp -o "$BUILD/wt_test"
"$CC" -std=gnu11 -O2 -Wall -Wextra -I src \
	-c src/engines/macro_port.c -o "$BUILD/macro_port.o"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/macro_test.cpp src/engines/macro_engine.cpp \
	src/engines/va_engine.cpp "$BUILD/macro_port.o" -o "$BUILD/macro_test"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I src \
	tools/host_test/macro_stereo_test.cpp src/engines/macro_engine.cpp \
	src/engines/va_engine.cpp "$BUILD/macro_port.o" -o "$BUILD/macro_stereo_test"

cd "$BUILD"
./fmac_test
./knob_gate_test
./va_test
./wt_test
./macro_test
./macro_stereo_test
