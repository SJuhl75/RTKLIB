#!/bin/bash
# Diagnose segfault during rtknavi_qt usage (not startup)

set -e

echo "=== rtknavi_qt Runtime Segfault Diagnostic ==="
echo "Issue: App crashes DURING USAGE, not at startup"
echo ""

# 1. Check if GDB is available
if ! command -v gdb &> /dev/null; then
    echo "⚠️  GDB not found. Install: sudo apt install gdb"
    exit 1
fi

# 2. Check if valgrind is available  
if ! command -v valgrind &> /dev/null; then
    echo "⚠️  Valgrind not found. Install: sudo apt install valgrind"
    echo "Continuing without Valgrind..."
fi

echo "=== Step 1: Rebuild library with debug symbols ==="
echo "Building with: -g3 -O0 (debug, no optimization)"
cd /home/stefan/DEV/RTKLIB/build
cmake .. -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-g3 -O0" -DCMAKE_C_FLAGS="-g3 -O0" > /dev/null 2>&1
echo "Compiling..."
make -j4 > /dev/null 2>&1
echo "Installing..."
sudo make install > /dev/null 2>&1
sudo ldconfig
echo "✅ Debug build complete"
echo ""

echo "=== Step 2: Run with GDB to capture crash ==="
echo "Instructions:"
echo "  1. Run this command:"
echo "     gdb -batch -ex run -ex 'bt full' -ex 'info locals' --args /usr/local/bin/rtknavi_qt"
echo ""
echo "  2. Use the app - try to trigger the crash"
echo "  3. GDB will show backtrace when it crashes"
echo ""
echo "  4. OR use these manual steps in GDB:"
echo "     (gdb) run"
echo "     # Use the app, trigger crash..."
echo "     (gdb) bt full      # Full backtrace with local variables"
echo "     (gdb) frame 0      # Look at current frame"
echo "     (gdb) info locals  # Print local variables"
echo "     (gdb) print \$rax  # Print registers"
echo ""

echo "=== Step 3: Run with Valgrind ==="
echo "Valgrind will detect memory issues (slower but thorough)"
echo "Command:"
echo "  valgrind --leak-check=full --track-origins=yes \\"
echo "    --log-file=valgrind.log /usr/local/bin/rtknavi_qt"
echo ""
echo "  Then: cat valgrind.log | grep -A 20 'Invalid write'"
echo ""

echo "=== Step 4: Check for thread-safety issues ==="
echo "Enable thread debugging:"
export GLIBC_DEBUG=malloc_check=3
echo "  export GLIBC_DEBUG=malloc_check=3"
echo "  /usr/local/bin/rtknavi_qt"
echo ""

echo "=== Likely Culprits ==="
cat << 'EOF'
Based on the segfault at 0x30 during usage:

1. RACE CONDITION (Most Likely)
   - One thread reading stream while another modifies it
   - Mutex not protecting concurrent access
   - Files: src/streamsvr.c, src/stream.c (threading code)

2. BUFFER OVERFLOW  
   - Stream buffer overwritten by large message
   - No bounds checking during data reception
   - Files: src/rcvraw.c (raw data handlers)

3. USE-AFTER-FREE
   - Stream freed while still being accessed
   - Pointer to freed stream stored somewhere
   - Files: src/stream.c (stropn/strcls)

4. SIGNAL HANDLER CRASH
   - Signal arrives during stream operation
   - Handler calls non-async-safe function
   - Files: src/rtklib.h (signal definitions)

5. THREAD CANCELLATION
   - Thread cancelled while holding lock
   - Deadlock or corrupted state
   - Files: src/streamsvr.c (thread management)
EOF

echo ""
echo "=== What to do next ==="
echo "1. Run with GDB to get exact backtrace"
echo "2. Identify which function crashes"
echo "3. Look for unprotected shared access"
echo "4. Check for potential buffer overflows"
echo "5. Review recent changes in thread handling"
