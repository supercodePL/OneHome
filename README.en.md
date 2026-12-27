# OneHome — by Supercode Polska

[Polski](README.md) · 0.6.1 first public beta

OneHome is an experimental, open-source, locally operated smart home controller for the ESP32-S3. Its 7-inch touchscreen provides a configurable device dashboard, and a web interface handles administration. No cloud account is required for local control.

## Features
- Configurable light and socket tiles; blind tiles are interface-only placeholders.
- Eight relay outputs via a XIAO ESP32S3 Wi-Fi/UART bridge and an Arduino UNO R3.
- Wi-Fi scanning, access point and home network modes.
- Up to six scenes, twelve schedules, one-shot timers and a 48-entry event history with CSV export.
- Date, clock, optional network time and weather, and a clock screensaver.
- Polish and British English interfaces.

## Getting started
See the [installation guide](docs/INSTALACJA.md) and [hardware guide](docs/SPRZET.md) (Polish).
Generate local credentials using Python 3: `python tools/configure.py`. Alternatively, copy each `OneHomeLocalConfig.example.h` to `OneHomeLocalConfig.h` and fill in compatible private values. The panel and XIAO must use the same AP password and node key. The XIAO and UNO must use the same UART baud rate.

The panel source is an extension to the official Waveshare Arduino LVGL 8 demo, not a standalone sketch. Obtain the manufacturer's working demo and add the supplied headers. The two relay-controller sketches are provided separately. Do not copy private configuration headers to GitHub.

## Limitations
Beta prototype; not safety-certified. Local HTTP traffic is not encrypted. Use a trusted isolated network; do not expose ports to the internet. Relay feedback is logical output state, not measured contact or load status. Test with low voltage only and no mains-connected loads. Timers are lost on reboot; event history is limited to 48 RTC memory entries and is lost after power loss. OTA, Loxone audio and energy management are not included.

## Licence
Original project code and documentation: MIT. See [LICENSE](LICENSE), [SECURITY.md](SECURITY.md) and [third-party notices](THIRD_PARTY_NOTICES.md). The licence does not grant branding or trademark rights.
