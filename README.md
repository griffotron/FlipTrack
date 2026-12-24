# Introduction 
This repository contains the CAD, code and PCB Design files for the FlipTrack project. See build video linked below.

You've probably seen Flip Dot and Split Flap displays. Well this is something a bit different. In the video I design and build a fully functional mechanical display from scratch using nine solenoids, one stepper motor and an ESP32 S3 on a custom PCB. I walk you through the discovery of a concept by Durrell Bishop and the team at a now defunct company called BERG. Using just a two minute promotional video as reference, I'll show how I developed the mechanical design, a custom PCB and developed the firmware using Arduino. Durrell is still creating great things which you can see more of at https://durrellbishop.com and https://www.instagram.com/durrellbishop

This is the first prototype - if you are planning to build this yourself expect it to be quite time consuming and fairly challenging. There are quite a lot of different parts to source. Once built, tuning it needs quite a good understanding of the settings. I recommend copying the ones you see in the video, but start with slow carriage speeds and a low column count, then work up from there. Once setup, it's very reliable. I'm planning a second version with a number of improvements to many aspects including an easier build and setup process.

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

It's probably over-engineered for the size of solenoids I'm using, and would cope with largers ones.

# CAD
It'll probably be a bit challenging trying to work out how all this fits together. To (hopefully) help I've added two assembly files in STEP and STL format. `Assembly - Full` contains most of the parts in one assembly. It uses the "Non Swappable" pixels (the ones where the faces can't be clipped on) but they can be used interchangeably with the "Swappable" pixels. `Assembly - Solenoid Module` contains just the solenoid module parts. 

# Tools/Parts
A Full BOM doesn't exist, but I plan to create one for an improved V2. Below are some of the main parts/materials:
- 3D Printer: Bambu Lab P1S 0.4mm nozzle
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
