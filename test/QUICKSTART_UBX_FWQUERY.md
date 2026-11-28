# Quick Start: ubx_fwquery

## What it does
Queries the firmware version of a u-blox M8T or other u-blox receiver connected via USB/serial.

## Files Created
```
/home/stefan/DEV/RTKLIB/test/ubx_fwquery.c       ← Source code (330 lines)
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery   ← Built executable (17 KB)
/home/stefan/DEV/RTKLIB/test/UBX_FWQUERY_README.md ← Full documentation
```

## Quick Examples

### 1. Query M8T on default USB port
```bash
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0
```

### 2. Query at specific baud rate
```bash
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0 57600
```

### 3. With sudo if needed
```bash
sudo /home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0
```

## Expected Output

```
Opening /dev/ttyUSB0 at 115200 baud...
Sending MON-VER query...
Waiting for response...
Received 240 bytes

=== u-blox Receiver Firmware Information ===

Software Version: s/w version: EXT CORE 3.01 (107888)
Hardware Version: 00080000
ROM Version: ROM CORE 3.01 (107888)
Product ID: RXM-U-00080000-00S0350

Payload length: 226 bytes
```

## Features

✅ **Simple command-line interface** - Pass device path and baud rate  
✅ **Robust error handling** - Timeout detection, checksum validation  
✅ **Multiple baud rates** - 9600 to 115200  
✅ **UBX protocol** - Implements MON-VER message  
✅ **Portable** - Standard POSIX serial API (Linux/macOS/BSD)  
✅ **No dependencies** - Uses only standard C library  

## Troubleshooting

| Problem | Solution |
|---------|----------|
| `Failed to open serial port` | Check: `lsusb`, `ls /dev/ttyUSB*`, use `sudo` |
| `No response from device` | Try different baud rate: 9600, 57600 |
| `Permission denied` | Use `sudo` or `usermod -a -G dialout $USER` |
| `Checksum error` | Serial line corruption (shorter cable?) |

## Technical Details

- **Protocol**: u-blox UBX binary protocol
- **Message**: MON-VER (0x0A 0x04) - Get version information
- **Timeout**: 3 seconds
- **Serial Settings**: 8N1, no flow control
- **Platforms**: Linux (+ macOS/BSD with minor changes)

## See Also

- Full documentation: [UBX_FWQUERY_README.md](UBX_FWQUERY_README.md)
- u-blox Protocol Spec: https://www.u-blox.com/sites/default/files/products/documents/u-blox%208%20-%20M8%20Receiver%20Description%20(UBX-13003221).pdf
- Related tools: `ubxtool`, `str2str`
