# Introduction 
This repository contains the CAD, code and PCB Design files for the FlipTrack project. See build video linked below.

# Build Video
Click below to watch the full build video on YouTube
[![Watch the video](https://img.youtube.com/vi/t78lDbjub_c/maxresdefault.jpg)](https://youtu.be/t78lDbjub_c?si=PvGPunPgjP1uYL2A)

# Getting Started
To compile the code you'll need to specify your own WiFi SSID and Password so you can access the UI in your browser. There's a file named `wifi_creds.h.example`. Rename this to `wifi_creds.h` and add your own WiFi credentials. Once connected, it should be accessible on your WiFi network via http://fliptrack.local

# Building the UI
The UI is in the \ui folder and is built with Svelte + Vite. To run it for local development, open a terminal in VSCode, navigate to \ui (`cd ui`), then run `npm run dev`.

The PlatformIO build process runs `prebuild-ui.py` which takes the Svelte UI files and bundles them into C++ header files in the `include\ui` folder. It tracks a hash of the UI files (`hash.txt`) so they're not rebuilt unless changes have been made. They are then uploaded along with the rest of the C++ code.

# PCB
All the design files and manufacturing files are included. Here's my affiliate link to PCBWay if you want to get your own boards made: https://pcbway.com/g/62zuQo

# Tools/Parts

- 3D Printer: Bambu Lab P1S
- Filament: Bambu Lab PLA
- Microcontroller: ESP32-S3
- Motor: Generic NEMA 17 Bipolar stepper
- Frame: 2040 extrusion and fixings
- Pivot and springs: 1.2mm and 0.4mm or 0.5mm Piano wire (spring wire). 1.2mm: https://www.amazon.co.uk/dp/B0GCDN6SJN
- Grease: Krytox GPL 205 G0
- Timing belt: GT2, 6mm
- Cable chain: 7mm R15 - https://www.amazon.co.uk/dp/B01M1JDKZ0
- Solenoids: 12V 12mm x 11.5mm x 20.5mm body. Plunger throw approx 4mm. https://www.amazon.co.uk/dp/B0CGM7ZDQQ or https://www.amazon.co.uk/dp/B0CRKS9M19
- Button: HUSA push button - White LED (1NO), Stainless Steel, 3-6V, 22mm https://www.aliexpress.com/item/1005006392996635.html
- Various M3/M4/M5 screws and threaded insert.


# Licence
This repository uses a different licence for each part:

- **Firmware** (`Firmware/`): [MIT](Firmware/LICENSE)
- **PCB** (`PCB/`): [CERN-OHL-P v2](PCB/LICENSE)
- **CAD** (`CAD/`): [MIT](CAD/LICENSE)

The datasheets in `PCB/Datasheets` and the third-party KiCad parts belong to their respective owners.
