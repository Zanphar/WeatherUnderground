<img src="resources/weatherunderground.png" width="88" alt="WeatherUnderground icon">

# WeatherUnderground

A native C++ weather dashboard for **Windows, macOS and Linux**, built from live
[Weather Underground](https://www.wunderground.com/) data.

No Qt, no Electron, no web view, no bundled fonts, no runtime assets. One small
native window per OS and one shared software renderer produce the same
dashboard everywhere.

![WeatherUnderground showing New York City](docs/screenshot.jpg)

## What it does

- **Severe-weather alerts**: active government alerts for the place show as a warning banner under the top bar. Click the banner to open a details panel with each event, its severity, headline, expiry and source. The banner is red for Extreme and Severe alerts and amber for Moderate and Minor alerts. An empty reply shows no banner.
- **Live conditions** for your place: temperature, feels-like, condition text, high/low and update time.
- **Hourly trend**: next 12 hours as a smooth temperature curve with a rain-chance strip and hover detail.
- **7-day outlook**: highs, lows, rain chance and a temperature-range bar for every day.
- **Wind compass** with direction, speed and gusts.
- **Air & comfort**: humidity, dew point, visibility, pressure, UV index, cloud cover.
- **Sun & moon**: sunrise/sunset arc that follows the local time, plus moon phase.
- **City search** for cities, airports and postcodes, with live suggestions while you type.
- **Works offline**: when a load fails, the app keeps the last good weather on screen. The hero card shows a clear `LAST UPDATED` note with the old time, plus a `RETRY` button. Only a first start with no saved weather shows the error card.
- **Saved places**: keep up to eight places in a short list. The bookmark button in the top bar shows the count. Open it, save the current place, click a row to switch, or click the small cross to remove it.
- **Remembers units and window**: the °F / °C choice and the window size and position come back on the next start.
- **°F / °C** switch. The default follows the country of the place you open.
- **Tray and menu bar**: on Windows the tray icon tooltip shows the current temperature; click it to show the window and right-click for Show and Exit. On macOS a menu-bar item shows the temperature with a Show and Quit menu. The app refreshes on a timer.
- **About panel**: the info button at the far right of the top bar shows the version, copyright, license summary and change list, with an OPEN WEBSITE button.
- **Save PNG** writes a 1800 × 1200 snapshot to your Pictures folder.
- Weather-aware colours: clear day, clear night, cloud, rain, snow, storm, fog and wind each get their own scene.

Data is fetched directly from Weather Underground by the app. No account, API
key setup, proxy or extra service is needed.

## Run it

The build writes every compiled program to `bin/<system>` at the project root:
`bin/windows`, `bin/linux` and `bin/macos`. Each folder holds the app and the two
test programs. A MinGW build on Windows also copies the three MinGW runtime DLLs
(`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`) into
`bin/windows`, so the programs run without MinGW on PATH. The Windows release
archive is built with MSVC and links the runtime statically, so it needs no
extra DLLs.

Ready-made archives are attached to each tagged release on the GitHub releases
page. Copies of the 1.1.0 files are also in `bin/` and on the download page:

- `WeatherUnderground-windows.zip`: `WeatherUnderground.exe`, `WeatherParseTests.exe` and `WeatherLiveCheck.exe` (x64, no DLLs needed).
- `WeatherUnderground-linux.tar.gz`: `WeatherUnderground`, `WeatherParseTests`, and `WeatherLiveCheck`.
- `WeatherUnderground-macos.zip`: `WeatherUnderground.app` (universal: Intel and Apple Silicon, with its icon and `Info.plist`), `WeatherParseTests`, and `WeatherLiveCheck`. The app keeps its executable permission.
- `WeatherUnderground-linux.deb`: the Linux app as a Debian package (x64) with a menu entry, icon and the license text. It installs `/usr/bin/weatherunderground`.

Extract an archive to any folder you like and run the program from there.

See also `CHANGES.md` for the change list. The public website, with the same
downloads, is in the `website/` folder and at
<https://weatherunderground-ni2iyv.freebuff.site>. The source is on GitHub at
<https://github.com/Zanphar/WeatherUnderground>, with tagged releases that
carry the archives and the `.deb`.

On Windows, launch the app by double-clicking `bin\windows\WeatherUnderground.exe`,
or:

```bat
bin\windows\WeatherUnderground.exe
```

The app opens on New York City and loads live conditions. Type a city name in
the search box, or use these controls:

| Action | Control |
| --- | --- |
| Search | Click the search box, or press `Ctrl+F` / `Cmd+F`, type, then `Enter` |
| Choose another suggestion | Click it, or press `Enter` to take the first one |
| Clear search | `Esc`, or the small cross in the search box |
| Refresh | Round-arrow button, `Ctrl+R` / `Cmd+R` |
| Retry a failed load | `RETRY` button in the hero card when the weather is old, or `TRY AGAIN` on the error card |
| Switch units | `°F` / `°C` button, or `Ctrl+U` / `Cmd+U` |
| Saved places | Bookmark button in the top bar, then `SAVE CURRENT PLACE`, a place row, or its cross |
| Move keyboard focus | `Tab`: search box, `°F`, `°C`, Places, Refresh, Save PNG, then back |
| Use the focused button | `Enter` or `Space`; `Esc` leaves the button |
| Save PNG | `SAVE PNG` button, or `Ctrl+S` / `Cmd+S` |
| Hover an hour | Move the pointer over the hourly chart |
| Read alerts | Click the warning banner under the top bar; `Esc` or a click outside closes the panel |
| About panel | Info button at the far right of the top bar; `Esc`, CLOSE or a click outside closes it |
| Open Weather Underground | Click the WeatherUnderground logo |

Snapshots are written as `weatherunderground-<place>-<date>-<time>.png` in your
Pictures folder (`~/Pictures` on macOS and Linux when it exists).

## Build from source

Requirements: a C++17 compiler, CMake 3.16 or newer, and the system libraries
listed per platform below. Nothing is downloaded during the build.

### Windows (10 / 11)

Use the MSVC build tools, or MinGW-w64 with Ninja. With MinGW-w64:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
bin\windows\WeatherUnderground.exe
```

With Visual Studio:

```bat
cmake -S . -B build
cmake --build build --config Release
bin\windows\WeatherUnderground.exe
```

Uses only libraries that ship with Windows: WinHTTP for HTTPS, Win32 + GDI for
the window and presentation, and Shell APIs for the Pictures folder and opening
links.

### Linux

Install a compiler, CMake, the X11 development headers and libcurl:

```sh
sudo apt install build-essential cmake pkg-config libx11-dev libcurl4-openssl-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./bin/linux/WeatherUnderground
```

On Fedora use `gcc-c++ cmake libX11-devel libcurl-devel`; on Arch use
`base-devel cmake libx11 curl`. A Wayland desktop works through XWayland.
The window uses X11 directly and HTTP uses the system libcurl.

### macOS (10.15 or newer)

Install the Xcode command line tools and CMake (for example `brew install cmake`), then:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
open bin/macos/WeatherUnderground.app
```

The macOS target builds a normal `.app` bundle and uses only Cocoa,
CoreGraphics and NSURLSession, which are part of macOS. The test programs are
built into `bin/macos` as on the other systems. Run `WeatherLiveCheck` from a
Terminal so it can reach the network.

## How it works

| File | Role |
| --- | --- |
| `src/app.cpp` | UI state, search logic, worker thread, layout, charts, weather icons |
| `src/canvas.cpp` | Anti-aliased software renderer, geometric stroke font, PNG writer |
| `src/weather_api.cpp` | Weather Underground page/key discovery, location search, forecast parsing |
| `src/settings.cpp` | Saves and restores the last place, the units, the window frame, the saved places and the offline weather cache |
| `src/json.cpp` | Small JSON reader |
| `src/platform_win32.cpp`, `src/net_win32.cpp` | Windows window, input, WinHTTP |
| `src/platform_macos.mm` | macOS window, input, NSURLSession |
| `src/platform_linux.cpp` | Linux X11 window, input, libcurl |
| `resources/` | App icon master, Windows ICO, macOS ICNS and Linux PNG |
| `tests/` | Parser tests on saved sample replies, and a live endpoint check |

The last place is stored in a small text file: `%APPDATA%\WeatherUnderground\last_location.txt`
on Windows, `~/Library/Application Support/WeatherUnderground/last_location.txt` on
macOS, and `~/.config/weatherunderground/last_location.txt` (or
`$XDG_CONFIG_HOME/weatherunderground/last_location.txt` when that variable is set) on
Linux. The same folder holds `units.txt` (`C` or `F`, written when you switch units),
`window.txt` (window x, y, width and height, written when the window moves,
resizes or closes) and `places.txt` (the saved places, in the same six-line format
as `last_location.txt`, up to eight places). `last_weather.txt` holds the offline
cache: the last good weather data and its update time. The app writes it after every
successful load. When a load fails and a cache exists, the app shows the cached
weather with a `LAST UPDATED` note and a `RETRY` button. On start, the app uses the
saved values only when they still fit on a screen; otherwise it uses the defaults.

The app was called Wunderboard before. On first load, if the new file does not
exist yet, the app copies `last_location.txt` from the old `Wunderboard` folder
(Windows and macOS) or `wunderboard` folder (Linux) to the new folder. The old
file stays in place. If the new file already exists, the app does not touch it.

### Data source

Weather Underground's public site loads its weather data from these endpoints:

- `https://www.wunderground.com/` – the page carries the site's current public data key and the API base URL.
- `https://api.weather.com/v3/location/search` – finds a place by city, airport or postcode and returns its Weather Underground place ID.
- `https://api.weather.com/v3/wx/observations/current` – current conditions.
- `https://api.weather.com/v3/wx/forecast/hourly/2day` – hourly forecast.
- `https://api.weather.com/v3/wx/forecast/daily/7day` – daily forecast and moon data.

The key is read from the Weather Underground home page once per run, with a
built-in fallback. Weather values are requested in metric and converted for
display, so switching units is instant and needs no extra download.

This is an unofficial project. It is not affiliated with or endorsed by Weather
Underground or The Weather Company. Weather data and names belong to their
owners. The endpoints are the ones the public website uses and may change; if
they do, update the URLs in `src/weather_api.cpp`.

## Releases, packages and pipeline

GitHub Actions (`.github/workflows/build.yml`) builds and tests Windows,
Linux and macOS on every push. On a tag such as `v1.1.0` it creates a GitHub
release with the three archives and the `.deb`. Those release files are the
same files as the website downloads, and the SHA-256 values in the WinGet
manifests and the Homebrew formula match them.

Found a bug or made a fix? Open an issue or a pull request at
<https://github.com/Zanphar/WeatherUnderground/issues>.

Package files for package managers are in `packaging/`:

- `packaging/winget/`: WinGet manifests for `Zanphar.WeatherUnderground`,
  ready for a pull request to the WinGet repository.
- `packaging/homebrew/weatherunderground.rb`: a Homebrew formula for a tap.
- `packaging/linux/`: the Debian control and desktop files used for the `.deb`.

The macOS build is universal when you pass
`-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"` (the pipeline does this).

## Privacy

- **Network:** the app connects only to `www.wunderground.com` (to read the
  public data key) and `api.weather.com` (place search, current conditions,
  hourly and daily forecast, and alerts).
- **No tracking:** the app has no account, login, analytics, ads, usage
  statistics or crash reports. It sends no personal data.
- **Local files:** the settings files and the offline cache stay on your
  computer in the settings folder described below. PNG snapshots go to your
  Pictures folder only when you click `SAVE PNG`.
- **Website:** the pages are static. They set no cookies, run no analytics and
  load no scripts or fonts from other sites.

## Tests

The build also makes two small test programs in `bin/<system>`. They do not touch
the app or your saved settings.

- **`WeatherParseTests`** runs the JSON reader and the weather parsers on saved
  replies in `tests/samples/` (a home page excerpt, a location search, current
  conditions, hourly and daily forecasts). It needs no network.
- **`WeatherLiveCheck`** asks the real Weather Underground home page for its
  public key, then requests the location search, current conditions, hourly and
  daily endpoints. It needs network access. It also runs the app's own search
  and load path once.

Run them with CTest, or run the programs directly:

```sh
ctest --output-on-failure        # both checks
ctest -LE live --output-on-failure   # offline parser tests only
bin/<system>/WeatherParseTests   # Windows: bin\windows\WeatherParseTests.exe
bin/<system>/WeatherLiveCheck    # Windows: bin\windows\WeatherLiveCheck.exe
```

A failed check prints `FAIL` with the reason and makes the program exit with a
non-zero code. `WeatherParseTests` runs 81 checks (including alerts, an alerts
reply with HTTP 204, a refused key and a home page with no key);
`WeatherLiveCheck` runs 7 checks, including the alerts endpoint.

The tests run offline in the pipeline for all three systems. The live check
runs there too, and needs network access.

## Verification

- **Pipeline 1.1.0:** the GitHub Actions run for tag `v1.1.0` passed all four
  jobs (`windows`, `linux`, `macos`, `release`). The four release assets have
  the same sizes and SHA-256 values as the website downloads, the WinGet
  installer manifest and the Homebrew formula.
- **Version 1.1.0:** built and tested on all three systems. Windows 11
  (MinGW-w64 g++ 16): build OK, `WeatherParseTests` 81/81, `WeatherLiveCheck`
  7/7. Linux (Ubuntu under WSLg, g++ 16): build OK, parser 81/81, live 7/7.
  The app was driven with `xdotool` and checked from screenshots: a search for
  Los Angeles showed the red `TORNADO WATCH` banner with `5 ALERTS`; a click on
  the banner opened the alerts panel with five events, severity, expiry and
  source; `Esc` closed it; the info button opened the About panel with version
  `1.1.0`, license and change list; the same views were checked at the
  minimum 1000 × 860 window size. macOS 15.8.3 (Apple clang 17, CMake 4.4.3):
  universal build (`x86_64` + `arm64`) OK, parser 81/81, live 7/7. The
  Apple Silicon part of the app was built and linked, but it was not run on an
  Apple Silicon Mac; the Windows tray icon and the macOS menu-bar item were
  built, but not checked with a screenshot.
- **Windows 11, MinGW-w64 g++ 16:** built with CMake + Ninja, launched, and
  checked live loading, suggestions, city switch (London, Tokyo), unit switch,
  PNG export, chart hover, and the error state. After the rename to
  WeatherUnderground, it was rebuilt cleanly and the captured window showed the
  title and top-bar logo with the new name.
- **Linux, Ubuntu under WSLg, g++ 16:** built with CMake + Ninja and the same
  sources and libraries, launched on the X11 (WSLg) display, and checked with
  live data. After the rename to WeatherUnderground, it was rebuilt cleanly and
  the captured window showed the title `WeatherUnderground` and the top-bar
  logo `WEATHERUNDERGROUND`. `WeatherParseTests` passed all 70 checks. The
  window was driven with `xdotool` and checked from captured screenshots:
  - **Tab focus:** the ring moved search box → `°F` → `°C` → Places on each
    `Tab`. `Space` on `°C` switched the units, changed the display and wrote
    `units.txt` = `C`. `Tab` to Places plus `Space` opened the saved-places
    panel, and `Esc` closed it.
  - **Saved places:** `SAVE CURRENT PLACE` saved New York City, wrote six lines
    to `places.txt`, set the badge to 1 and showed the save toast. After a
    search for London, the saved New York City row switched back to New York.
    The row cross removed the place, emptied `places.txt` and showed the
    remove toast.
  - **Offline fallback:** a bad place with a saved cache kept the New York
    weather, with the amber `LAST UPDATED JAN 1 9:13 AM` note and `RETRY`.
    Clicking `RETRY` kept the stale view and the note. A bad place with no
    cache showed the `LOST IN THE CLOUDS` card with `TRY AGAIN` and wrote no
    cache file.
- **macOS 15.8.3, Intel x86_64, Apple clang 17:** built with CMake 4.4.3 from
  Homebrew and the Xcode command line tools. The build made
  `bin/macos/WeatherUnderground.app` plus both test programs.
  `WeatherParseTests` passed all 70 checks and `WeatherLiveCheck` passed all 6
  checks over NSURLSession. I launched the app with `open` and captured its
  window at 2640 × 1776 pixels (1320 × 888 points, Retina 2×). The window
  showed the full dashboard with live New York City data: title bar, top bar,
  hero card (37°, feels like 36°, Fair, high 46° / low 37°, updated 9:00 AM),
  hourly trend, 7-day outlook, wind compass, air and comfort card, and sun and
  moon card. There was no clipping, blank area or wrong colour.

## License

The code is released under the BSD 3-Clause license. See `LICENSE` for the full
text. You may use, change and share the code, also in closed products, as long
as you keep the copyright notice and disclaimer. You may not use the author's
name to promote your product without permission. The code comes with no
warranty.

The license covers this project's own code only. Weather data and names
belong to their owners (see Data source above).

## Design notes

- The whole interface is drawn into an RGBA pixel buffer with hand-written
  anti-aliased primitives and an original single-line vector font. The OS only
  supplies a window, input events and a way to put the pixels on screen.
- Text uses a bold stroke weight, larger sizes and higher contrast. Labels stay
  clear on the default window and on the minimum 1000 × 860 window.
- There are no image, font or sound assets in the project. Every icon is drawn
  from code.
- Network work runs on a background worker; the UI thread never blocks on a
  request. Only the result of the newest request is shown.
- Snapshots use the same renderer at 1440 × 960 logical pixels, scaled 1.25× to
  1800 × 1200, and are encoded by a small built-in PNG writer.
