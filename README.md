# BLE Sensor (NoiseCollectorBLE)

This is a C++ application running on Linux (e.g. Raspberry Pi) that scans for a BLE device **by name**, connects via **BlueZ/DBus**, then reads a value from a **GATT characteristic**.

In the current code, the program looks for a device named `ESP32-BLE`, connects to it, then reads the characteristic UUID:

- `00002a1c-0000-1000-8000-00805f9b34fb` (Temperature Measurement – BLE standard)

The value is decoded as an **IEEE-11073 FLOAT** (commonly used in medical-related BLE profiles).

## Requirements

- BlueZ installed.
- DBus system bus running.
- **sdbus-c++** library.
- CMake >= 3.5 and a C++ compiler.

Quick checks:

- `bluetoothctl show` (check adapter, Powered/Discoverable)
- `systemctl status bluetooth` (ensure the service is running)

Note about permissions: depending on your distro/policy configuration, you may need to run the program with `sudo` to avoid permission errors when accessing BlueZ over DBus.

## Build

From the project directory:

```bash
cmake -S . -B build
cmake --build build -j
```

The binary will be:

- `build/NoiseCollectorBLE`

## Run

```bash
sudo ./build/NoiseCollectorBLE
```

Default flow (see `main.cpp`):

1. Prints `Noise Collector BLE`.
2. Creates `BleSensor{"ESP32-BLE"}`.
3. Powers Bluetooth on (Powered) if it is currently off.
4. Starts discovery and listens for the `InterfacesAdded` signal.
5. When it sees a device with `Name == "ESP32-BLE"`, it calls `Connect`.
6. After connecting, it continues listening for `InterfacesAdded` to find the characteristic UUID `0x2A1C`.
7. Calls `ReadValue` and prints the raw bytes + decoded value.
8. Disconnects.

Example log (illustrative):

```text
Noise Collector BLE
Bluetooth powered ON
Start scanning
Device iface ESP32-BLE @ /org/bluez/hci0/dev_XX_XX_XX_XX_XX_XX
Connecting to ESP32-BLE
Connection method started
Jump into callback function.
Connected!!!
Stop scanning
Characteristic /org/bluez/hci0/dev_.../service000?/char000?
<<<FOUND>>> /org/bluez/hci0/dev_.../service000?/char000?
READ: 0 123 45 0 254
Temp: 23.45
Disconnecting from device
Disconnection method started
```

## Configuration / Customization

### Change the target BLE device name

In `main.cpp`:

```cpp
BleSensor bleSensor{"ESP32-BLE"};
```

Change this string to match your device's BLE advertising name.

### Connection timeout

In `BleSensor.cpp`:

- `#define TIMEOUT 60U` (seconds)

If the program fails to connect within this time, it stops scanning and throws a runtime error.

### Data characteristic

Currently the code only “picks up” the characteristic with UUID:

- `00002a1c-0000-1000-8000-00805f9b34fb`

If your sensor uses a different UUID, change it in `BleSensor::subscribeToInterfacesAdded()`.

## Troubleshooting

- **Device not found while scanning**
	- Ensure the device is advertising BLE.
	- Compare with `bluetoothctl scan on`.
	- Ensure the adapter is `hci0` (the code hard-codes object path `/org/bluez/hci0`).

- **Permission / DBus error**
	- Try running with `sudo`.
	- Ensure the Bluetooth service is running: `systemctl status bluetooth`.

- **Connect timeout**
	- Device is out of range/not advertising, or the name does not match.
	- Increase `TIMEOUT` or fix the device name.

## Technical notes

- This project uses `sdbus-c++` to call BlueZ over the system bus.
- The DBus event loop runs in a dedicated thread (`enterEventLoop()`), and the `InterfacesAdded` signal callback is used to discover the device/characteristic.
