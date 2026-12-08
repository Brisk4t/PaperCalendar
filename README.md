# PaperCalendar 📆

Google Calendar on a 4.2" four-color e-paper display, run by an ESP32-C3. It syncs over Wi-Fi every 30 minutes and spends the rest of the time in deep sleep.

| | |
|---|---|
| ![Day view](docs/day.png) | ![3-day view](docs/3day.png) |
| ![2-week view](docs/2week.png) | ![Month view](docs/month.png) |

- Day, 3-day, week, 2-week and month views
- Up to 4 Google accounts, shown together or one at a time
- Two buttons with remappable tap, double tap and hold
- Set up entirely from a web page on the device
- Read-only: it can't change your calendar


## Hardware

- ESP32-C3 SuperMini
- GDEM042F86 panel (400x300, black/white/yellow/red)
- Two push buttons

| Connection | GPIO |
|---|---|
| Panel BUSY | 5 |
| Panel CS | 6 |
| Panel SDA | 7 |
| Panel SCL | 10 |
| Panel RST | 20 |
| Panel DC | 21 |
| Buttons, to GND | any two of 1–4, detected when first pressed |
| Battery level (optional) | 0 |

For the battery level, connect battery + to GPIO0 and GPIO0 to GND through two equal resistors (220k), with 100 nF from GPIO0 to GND. It expects a single lithium cell.

## Build

Needs [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/get-started/) 6.1.

```sh
idf.py -p /dev/ttyACM0 flash
```

## Setup

<img src="docs/setup.png" width="400" alt="Wi-Fi setup screen">

1. Scan the code on the display to join the calendar's own Wi-Fi, then pick your home network.
2. Open the address the display shows next.
3. Follow the steps there to create a free Google Cloud client (only needed once) and sign in. Google ends on a page that can't be opened: copy its address and paste it into the setup page.

Hold both buttons for about two seconds to open setup again. Anyone on your network can use the setup page while it's open.


## Colors

Each Google color is shown as one of these styles, which you can choose in setup. All-day events can have a style of their own.

<img src="docs/styles.png" width="400" alt="The 16 display styles">
