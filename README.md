# HeartPrint

A small macOS desktop app that pulls saved measurements from a Bluetooth blood pressure monitor and renders them into a clean PDF report you can hand to your doctor.

## What it does

1. Scans for a nearby Bluetooth Low Energy blood pressure device.
2. Pairs with it, subscribes to the standard Blood Pressure service, and downloads stored measurements.
3. Persists each measurement (systolic, diastolic, pulse, timestamp) to a local SQLite database.
4. Generates a printable PDF report summarizing the readings.

## Built with

- C++20
- Qt 6 (Core, Gui, Widgets, Bluetooth, Sql)
- CMake (>= 4.1)

## Building

```sh
cmake -B cmake-build-debug
cmake --build cmake-build-debug
```

The resulting `HeartPrint.app` bundle is ad-hoc codesigned automatically so macOS TCC honors the `Info.plist` Bluetooth usage description.

## Running

Launch `HeartPrint.app` (or the binary inside it). On first run, macOS will prompt for Bluetooth permission. Turn on your blood pressure device, follow the pairing prompt in the status window, and wait for measurements to download. When the report is ready, click the path shown in the status window to open the PDF.

If you ever need to reset the Bluetooth permission:

```sh
tccutil reset Bluetooth com.ben.HeartPrint
```

## Project layout

- `main.cpp` — app entry point, permission handling, wiring.
- `BluetoothHandler.{h,cpp}` — BLE discovery, pairing, and GATT communication with the BP device.
- `MeasurementStore.{h,cpp}` — SQLite-backed storage for measurements.
- `PdfReport.{h,cpp}` — renders measurements into a printable PDF.
- `StatusWindow.{h,cpp}` — minimal Qt UI showing status, measurement count, and the report link.
