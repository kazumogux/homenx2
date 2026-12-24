# Development

[Home](../README.md) · [Español](README.es.md)

## Desktop build

Install a C++20 toolchain, SDL2, curl, zlib and Mbed TLS development libraries. Mbed TLS 2.28 is the Switch reference; the desktop source also supports 3.x SHA-256 naming.

```bash
sudo apt install g++ libsdl2-dev libcurl4-openssl-dev libmbedtls-dev zlib1g-dev
bash desktop.sh
./HomeNX2-linux
```

Run from the root directory so the executable can find `romfs/`. Q/E cycle tabs, Page Up/Down navigate lists, Enter selects and Escape backs out.

## 0.5.1 fixtures

```bash
c++ -std=c++20 -Ivendor -Isrc tests/climate.cpp -o /tmp/homenx-climate && /tmp/homenx-climate
c++ -std=c++20 -Ivendor -Isrc tests/rooms.cpp -o /tmp/homenx-rooms && /tmp/homenx-rooms
c++ -std=c++20 -Ivendor -Isrc tests/alerts.cpp -o /tmp/homenx-alerts && /tmp/homenx-alerts
SDL_VIDEODRIVER=dummy ./HomeNX2-linux --ui-048
python3 tests/ui_service.py
c++ -std=c++20 -Ivendor -Isrc tests/history.cpp -o /tmp/history && /tmp/history
c++ -std=c++20 -Ivendor -Isrc tests/notices.cpp -o /tmp/notices && /tmp/notices
# English / Japanese screenshots, run in a clean fixture directory with romfs linked:
SDL_VIDEODRIVER=dummy ./HomeNX2-linux --ui-050-en
HOMENX2_TEST_LANGUAGE=en python3 tests/ui_service.py
SDL_VIDEODRIVER=dummy ./HomeNX2-linux --ui-050-ja
HOMENX2_TEST_LANGUAGE=ja python3 tests/ui_service.py
# Optional, requires Python websockets + curl with WSS:
# c++ -std=c++20 -Ivendor -Isrc tests/events.cpp -o /tmp/events $(sdl2-config --cflags --libs) -lcurl -pthread
# python3 tests/events.py /tmp/events
```

The local TLS fixture verifies the JSON payloads for switching a light, setting target temperature, changing HVAC mode, confirmed all-lights-off and scene execution, plus auto camera refresh, invalid-image handling and 1/6/24-hour energy history reads, and verifies that the climate panel stays open. The SDL fixture uses fictional devices and generates BMP captures while checking presence, lights, alerts, room navigation and the climate slider. Do not run these development fixtures with real preferences. For full pairing, networking and shutdown checks see the scripts in `tests/`. The WebSocket fixture also tests persistent notifications and updating to an empty inbox. Physical hardware validation remains required.

## Source

- `src/main.cpp`: UI, navigation, worker, fixtures.
- `src/actions.hpp`: supported service actions.
- `src/dashboard.hpp`: tabs, room grouping, summary lists.
- `src/automatic.hpp`, `src/holo.hpp`: exterior and interior illustrations.
- `src/api.hpp`: Home Assistant REST client.
- `src/pair.hpp`, `src/pair_tls.hpp`: temporary phone setup.

Do not commit `servidor.json`, private Casa Holo profiles, preferences or logs.

## Third-party notices

See `vendor/`: Mbed TLS (Apache 2.0), Outfit (OFL), IPA P Gothic (IPA Font License v1.0), nlohmann/json and Makefile template (MIT), stb headers and Project Nayuki's QR source. CA bundle from curl.
