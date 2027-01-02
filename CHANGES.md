# Changes

## 1.1.0 — 2027-01-01

### App

- **Severe-weather alerts.** The app loads active government alerts for the
  place from the Weather Underground alerts endpoint (by location). When
  alerts exist, a warning banner shows under the top bar with the first event
  and the alert count. Click the banner to open a details panel with each
  event, severity, headline, expiry and source. The banner is red for Extreme
  and Severe alerts and amber for Moderate and Minor alerts. An empty reply
  (HTTP 204) is normal and shows no banner. Alerts are kept in the offline
  cache.
- **Tray and menu bar.** On Windows the tray icon tooltip shows the current
  temperature, for example `WeatherUnderground - 43°`. Click it to show the
  window; right-click for Show and Exit. On macOS a menu-bar item shows the
  temperature text, with Show and Quit in its menu. The app refreshes on a
  timer, so the value stays current while the window is hidden or minimized.
- **About panel.** A new info button at the far right of the top bar opens a
  panel with the version, copyright, license summary and the change list, plus
  an OPEN WEBSITE button.
- **Auto-refresh choice.** The About panel has four chips (5, 10, 15 and 30
  MIN) to set the timer interval. The default is 10 minutes. The choice is kept
  in `refresh.txt` in the settings folder.
- **New default place.** The first start opens McAlester, Oklahoma (postcode
  74501). The web app uses the same default.
- **More robust data fetch.** The app tries several places on the Weather
  Underground page for the public data key, and retries once with a fresh key
  when the data request is refused. When the page no longer shows a key and
  the built-in key is refused, or when the reply format changes, the error
  message now says so in plain words.
- Alert and About panels are modal: they take every click and `Esc` closes
  them first.

### Platform support

- macOS builds are now universal apps (Intel x86_64 and Apple Silicon arm64),
  including both test programs. The macOS minimum stays 10.15.
- Linux packages: a `.deb` package adds a menu entry and icon and installs
  `/usr/bin/weatherunderground`.

### Build, tests and release

- CMake version is 1.1.0; the macOS bundle version follows it.
- New parser tests: alert parsing and duplicate removal, an alerts reply with
  HTTP 204, a refused key message, and a home page with no key. 81 checks in
  total. The live check now also asks the alerts endpoint (7 checks).
- GitHub Actions pipeline (`.github/workflows/build.yml`) builds and tests
  Windows, Linux and macOS on every push, packages the archives and the
  `.deb`, and on a `v*` tag creates a GitHub release with the files.
- The 1.1.0 source archives now include `website/public/index.zip`, the zip
  of the public website files.
- Package files in `packaging/`: WinGet manifests, a Homebrew formula for
  macOS and Linux, and the Debian control and desktop files.
- Public repository with tagged releases (BSD 3-Clause).

### Website

- Version 1.1.0 downloads with updated SHA-256 hashes, the Linux `.deb`, and
  the universal macOS app.
- New: phone menu button (the top links are no longer unreachable on small
  screens), FAQ, screenshot gallery, privacy note, severe alerts and tray
  cards.
- Better contrast for small hash text, and reduced-motion support.

## 1.0.0 — 2027-01-01

First public release. The code is released under the BSD 3-Clause license
(see `LICENSE`).

### App

- Live Weather Underground conditions for the chosen place: temperature,
  feels-like, condition text, high and low, and update time.
- Hourly trend for the next 12 hours, with a rain-chance strip and hover detail.
- 7-day outlook with highs, lows, rain chance and a temperature-range bar.
- Wind compass with direction, speed and gusts.
- Air and comfort card: humidity, dew point, visibility, pressure, UV index and
  cloud cover.
- Sun and moon card: sunrise and sunset arc, and moon phase.
- City search for cities, airports and postcodes, with live suggestions.
- Offline fallback: a failed load keeps the last good weather, with a
  `LAST UPDATED` note and a `RETRY` button.
- Saved places: up to eight places, with a count badge, a save button, a switch
  row and a remove cross.
- The °F / °C choice, the window size and position, and the last place come
  back on the next start.
- `Save PNG` writes an 1800 × 1200 snapshot to the Pictures folder.
- Weather-aware colours for clear day, clear night, cloud, rain, snow, storm,
  fog and wind.
- Keyboard use: `Tab` moves focus, `Enter` or `Space` uses the focused button,
  `Esc` closes the places panel or clears the search.

### Platform support

- Windows 10 and 11: Win32 and GDI window, WinHTTP for HTTPS.
- Linux: X11 window, libcurl for HTTPS. A Wayland desktop works through
  XWayland.
- macOS 10.15 and newer: Cocoa window, CoreGraphics and NSURLSession, built as
  a normal `.app` bundle.

### Build and tests

- CMake build puts all programs in `bin/windows`, `bin/linux` or `bin/macos`.
- No third-party frameworks: one shared C++17 core, a software renderer, an
  original stroke font and a built-in PNG writer.
- `WeatherParseTests` checks the JSON reader and the parsers on saved sample
  replies. `WeatherLiveCheck` checks the live endpoints.
- Ready-made archives in `bin/`: `WeatherUnderground-windows.zip`,
  `WeatherUnderground-linux.tar.gz` and `WeatherUnderground-macos.zip`.

### Rename

- The app was called Wunderboard before. On first load it copies
  `last_location.txt` from the old settings folder and keeps the old file.
