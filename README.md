# CYD info panel

Clock, weather, air-raid alerts, power outages and currency rates for Ukraine on a
"Cheap Yellow Display" board (ESP32-2432S028R, 2.8" 320x240 touchscreen).

| Clock and weather | Air-raid alerts |
|---|---|
| <img src="docs/screenshots/clock.png" width="320" alt="Clock, date and current weather"> | <img src="docs/screenshots/alerts.png" width="320" alt="Map of Ukraine with regions under alert in red"> |
| **Power outages** | **Currency rates** |
| <img src="docs/screenshots/outages.png" width="320" alt="Countdown to the next power switch and today's timeline"> | <img src="docs/screenshots/rates.png" width="320" alt="USD and EUR rates from NBU and Monobank"> |
| **Settings** | **Wi-Fi networks** |
| <img src="docs/screenshots/settings.png" width="320" alt="Settings screen with Wi-Fi and outage group"> | <img src="docs/screenshots/wifi.png" width="320" alt="List of Wi-Fi networks"> |

The screenshots are rendered on a computer from the project's drawing code, with made-up sample data.

## Use

Tap the right half of the screen for the next page, the left half for the previous one.
Wi-Fi and the outage group are set on the Settings page. Outage schedules cover Kyiv and Dnipro only.

## Build

Needs [PlatformIO](https://platformio.org/). With the board plugged in:

```bash
pio run -t upload
```

The upload port in `platformio.ini` is set for macOS with the WCH CH34x driver.

## Data

- Weather: [Open-Meteo](https://open-meteo.com/)
- Alerts: [Ubilling](https://ubilling.net.ua/aerialalerts/). This is a hobby project: do not rely on it for safety
- Outages: [Yasno](https://yasno.com.ua/)
- Rates: [National Bank of Ukraine](https://bank.gov.ua/) and [Monobank](https://api.monobank.ua/)
- Map: geoBoundaries / OpenStreetMap contributors, ODbL 1.0

## Licence

Code: [MIT](LICENSE). The map data in `src/ukraine_map.h` stays under
[ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
