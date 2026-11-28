#!/bin/bash
# Debug script for rtknavi_qt segfault

echo "=== u-blox RTKLIB rtknavi_qt Segfault Diagnostic ==="
echo ""
echo "System Information:"
uname -a
echo ""

echo "Library Information:"
file /usr/local/lib/librtklib.so
echo ""

echo "Executable Information:"
file /usr/local/bin/rtknavi_qt
echo ""

echo "Checking dependencies:"
ldd /usr/local/bin/rtknavi_qt 2>&1 | head -20
echo ""

echo "Checking Qt platform:"
export QT_DEBUG_PLUGINS=1
export QT_QPA_PLATFORM=offscreen
echo "Qt plugins path: $QT_QPA_PLATFORM_PLUGIN_PATH"
echo ""

echo "=== Running with GDB (non-interactive) ==="
echo "Running: gdb -batch -ex 'run' -ex 'bt' --args /usr/local/bin/rtknavi_qt"
echo ""
gdb -batch -ex 'run' -ex 'bt' --args /usr/local/bin/rtknavi_qt 2>&1 | head -100
echo ""

echo "=== Potential Issues Found ==="
echo "1. Memory/pointer corruption in librtklib.so"
echo "2. Uninitialized structure member"
echo "3. Threading/race condition during startup"
echo "4. Qt platform plugin issue"
echo ""

echo "=== Recommended Fixes ==="
echo "1. Rebuild librtklib with debug symbols: cmake .. -DCMAKE_BUILD_TYPE=Debug"
echo "2. Run with valgrind to detect memory issues"
echo "3. Check Qt platform configuration"
