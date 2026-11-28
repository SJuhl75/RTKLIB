# u-blox Firmware Query Utility

## Overview

`ubx_fwquery` is a command-line utility to query the firmware version and hardware information from u-blox GNSS receivers connected via USB/serial port.

**Supported Receivers**:
- u-blox M8T, M8P (Gen8)
- u-blox ZED-F9P, F9K, F9R (Gen9)
- Other u-blox receivers with MON-VER support

## Building

The utility is built as part of the RTKLIB test suite:

```bash
cd /home/stefan/DEV/RTKLIB/build
cmake .. -DCMAKE_BUILD_TYPE=Release
make ubx_fwquery
```

Or build just this target:
```bash
cd /home/stefan/DEV/RTKLIB/build
make ubx_fwquery
```

The executable will be at: `build/test/ubx_fwquery`

## Usage

### Basic Usage
```bash
ubx_fwquery /dev/ttyUSB0
```

### With Custom Baud Rate
```bash
ubx_fwquery /dev/ttyACM0 57600
```

### Supported Baud Rates
- 9600
- 19200
- 38400
- 57600 (default for some u-blox models)
- 115200 (default for this utility)

## Example Output

For a u-blox M8T:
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

## Troubleshooting

### Device Not Found
```
Failed to open serial port
```
**Solutions**:
- Check device is connected: `lsusb | grep u-blox`
- Verify device path: `ls -la /dev/ttyUSB*`
- May need to run with sudo: `sudo ubx_fwquery /dev/ttyUSB0`

### No Response (Timeout)
```
No response from device (timeout after 3000 ms)
```
**Solutions**:
- Try different baud rate: `ubx_fwquery /dev/ttyUSB0 9600`
- Device may need time to boot, wait and retry
- Check USB connection quality
- Device might be in a different mode (check with `ubxtool` or u-center)

### Permission Denied
```
open: Permission denied
```
**Solution**:
```bash
sudo ubx_fwquery /dev/ttyUSB0
```

Or add user to dialout group:
```bash
sudo usermod -a -G dialout $USER
# Then log out and back in
```

### Checksum Error
```
Checksum error
```
**Possible causes**:
- Serial line corruption (try shorter cable or different port)
- Baud rate mismatch (receiver configured at different rate)
- Device not fully booted

## Implementation Details

### UBX Protocol
The utility implements the u-blox UBX binary protocol to:
1. Send a **MON-VER** query (Message ID 0x0A 0x04)
2. Parse the **MON-VER response** containing:
   - Software version string
   - Hardware version
   - ROM version (if available)
   - Product ID (if available)

### Serial Communication
- **8 data bits, 1 stop bit, no parity** (8N1)
- **No flow control**
- **3-second timeout** for response

### Message Structure
```
UBX Message: [SYNC1][SYNC2][CLASS][ID][LENGTH_L][LENGTH_H][PAYLOAD][CHECKSUM_A][CHECKSUM_B]
             [0xB5 ][0x62  ][0x0A ][0x04][   0    ][   0    ][  ----  ][   CKA    ][   CKB   ]
```

## See Also

- [u-blox UBX Protocol Reference](https://www.u-blox.com/sites/default/files/products/documents/u-blox%208%20-%20M8%20Receiver%20Description%20(UBX-13003221).pdf)
- `ubxtool` - Full-featured u-blox configuration tool
- `u-center` - u-blox Windows GUI application

## License

Part of RTKLIB project. See main LICENSE file.

## Examples

### Query M8T at default rate:
```bash
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0
```

### Query F9P at 115200 baud:
```bash
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyACM0 115200
```

### Query with sudo if permission denied:
```bash
sudo /home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0
```

### Loop query (check every 5 seconds):
```bash
while true; do
  /home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/ttyUSB0 && break
  sleep 5
done
```
