# runner-dashboard

Software for an ESP32 based E-Ink display showing yearly running stats based on Strava.

A desk "runner's clock": a 7.5" e-paper screen in a picture frame that shows this month's running miles, a progress bar toward an optional goal, the year's feet climbed, runs and miles, and the most recent run. It checks Strava every 15 minutes and only redraws when something changes (plus once a day so the date stays right).

![The 800×480 e-paper screen showing 46.4 miles in December, a progress bar toward a 75 mile goal for the month, 42,310 ft climbed, 212 runs and 1,285 miles in 2026, and the latest run](docs/preview.png)

*Rendered pixel for pixel from the firmware's fonts and layout, with sample numbers. Regenerate after layout changes with `uv run tools/render_preview.py` (after `pio pkg install`, which fetches the fonts).*

## Hardware

| Part | Notes |
|---|---|
| ESP32 dev board (ESP32-WROOM DevKit) | Any classic ESP32 with 4 MB flash |
| Waveshare 7.5" e-Paper **V2**, black/white, 800×480 raw panel | Not the red/yellow 3-colour versions (slow refresh) |
| Waveshare Universal e-Paper Driver HAT | Set **Interface Config = 0** (4-wire SPI). Set **Display Config** to the value Waveshare's wiki lists for the 7.5" V2 |
| USB cable + 5 V USB plug | Powers the ESP32 |
| Frame | [MakerWorld 3360825](https://makerworld.com/en/models/3360825) insert in an IKEA RÖDALM 5×7" frame |

### Wiring (driver HAT → ESP32)

| HAT | ESP32 |
|---|---|
| VCC | 3V3 (not 5 V) |
| GND | GND |
| DIN | GPIO 23 |
| CLK | GPIO 18 |
| CS | GPIO 5 |
| DC | GPIO 17 (often labelled **TX2**) |
| RST | GPIO 16 (often labelled **RX2**) |
| BUSY | GPIO 4 |
| PWR | GPIO 21 (only on newer HATs with a 9-pin header) |

The firmware drives PWR high to switch the panel on. If your HAT has no PWR pin, nothing else changes; if you'd rather wire PWR straight to 3V3, set `EPD_PWR` to `-1` in `include/config.h`.

If the screen never changes and the serial monitor prints `Busy Timeout!`, the panel isn't finishing its power-up: check PWR first, then reseat the ribbon (contacts down, pushed fully in, latch closed).

Pins are set in [`include/config.h`](include/config.h).

## Building

Install [PlatformIO](https://platformio.org/) (the VS Code extension, or `pipx install platformio`), then:

```bash
pio run -t upload && pio device monitor
```

## Strava setup (once)

1. Go to <https://www.strava.com/settings/api> and create an API application. Set **Authorization Callback Domain** to `localhost`. Note the **Client ID** and **Client Secret**.
   You can create the app on your own Strava account; the runner then authorizes it in step 2.
2. On a computer with a browser, run the helper and have the runner sign in to **their** Strava when it opens:

   ```bash
   python3 tools/strava_auth.py
   ```

   It prints a **refresh token**. Leave both permission boxes ticked.
3. Power on the clock. With no settings saved it shows a setup screen. On a phone, join the Wi-Fi network `RunnerClock-Setup` using the **password shown on the screen** (a new random one each time); the setup page opens (or browse to `http://192.168.4.1`). Setup closes after 10 minutes if nothing is saved. Enter the home Wi-Fi, the client ID, client secret, refresh token, and time zone, then save.

### Adding a picture

Open **http://runner-clock.local** on the home Wi-Fi, choose a picture, drag and zoom to frame it, and tap **Put it on the clock**. It appears in black and white to the right of the miles, and stays through restarts and updates until you replace or remove it. The browser does the converting, and the original photo never leaves your phone or computer. Close-ups of one face or object look best at this size (200×140 pixels).

### Setting a goal

The goal is optional. It can be miles or feet climbed, per week (Monday to Sunday), month or year, and starts again when the next one begins. The goal repeats until you change it. With no goal, the bar is left out and the miles get the space. Strava's API doesn't expose the goals set in the Strava app, so the clock keeps its own.

Once the clock is on the home Wi-Fi, open **http://runner-clock.local** on any phone or computer on that network. The page shows the current miles and lets you change the **goal** and **time zone**; the screen redraws as soon as you save. If `.local` names don't work on a device (some older Android phones), use the clock's IP address from your router's device list instead.

The page never shows or changes the Wi-Fi or Strava details. Anyone on the home network can change the goal and picture, which is fine for a desk clock.

To change the Wi-Fi or Strava details, **hold the BOOT button for about 3 seconds** while the clock is running, until the screen shows **Setup**. (Don't hold BOOT while plugging in or pressing EN: that starts the ESP32's flashing mode instead; tap EN to get out of it.)

Settings live in the ESP32's flash, not in the firmware, so the published firmware holds no passwords. For desk testing you can copy `include/secrets.example.h` to `include/secrets.h` (git-ignored) to pre-fill them.

### Notes on the numbers

- Year-to-date totals come from Strava's athlete stats, which **only count activities with "Everyone" visibility**. Runs set to Followers or Only You are left out of the totals (the last-run line, this month's miles, and weekly or monthly goals still count the ones the clock is allowed to see).
- Totals count Run, Trail Run, and Virtual Run activities. Strava resets them on Jan 1.
- Strava allows 100 read requests per 15 minutes and 1,000 a day. The clock uses about 3 per poll (≈300 a day).

## Over-the-air updates

Once a day (and at power-on) the clock reads `manifest.json` from this repo's **latest GitHub release** and installs it if its version is higher than the running one. The update is written to the spare app partition, so a failed download leaves the current firmware running. A new version then has to prove itself: if it can't reach Strava or GitHub within 15 minutes, or crashes first, the clock rolls back to the previous version on its own.

The clock only installs `firmware.bin` from this repo's own release downloads (`https://github.com/<owner>/<repo>/releases/download/v…/firmware.bin`), so protect the GitHub account (2FA with a passkey or security key): whoever can publish releases here can update every clock.

The version and the repository to update from are stamped in at build time by [`scripts/build_info.py`](scripts/build_info.py), so neither is hard-coded. Local builds are `<latest tag>-dev`.

The repository must be **public** for clocks to download releases without a token.

HTTPS connections are checked against the root certificates in [`include/certs.h`](include/certs.h) (Go Daddy G2 for Strava, USERTrust for github.com, ISRG Root X1 for GitHub's download host). If one of those sites changes certificate authority, add the new root and ship it via OTA *before* the old one stops working.

## Security notes

- **Secrets live only on the clock**, unencrypted in its flash. Anyone with the clock and a USB cable could read them. If a clock is lost or given away, revoke its access at <https://www.strava.com/settings/apps> and change the Wi-Fi password if needed.
- **The setup network** is WPA2 with a random password shown on the screen, and closes after 10 minutes.
- **The settings page** (`runner-clock.local`) only changes the goal, time zone and picture, and only accepts saves from its own page (a per-boot form token plus Origin and Host checks), so other web pages on the network can't change it.
- **Release builds** run with a read-only token and no cache; only a separate upload step can write to releases. Actions are pinned to commit SHAs and libraries to exact versions.

## Releases and commit messages

Commits follow [Conventional Commits](https://www.conventionalcommits.org):

| Prefix | Example | Release effect |
|---|---|---|
| `fix:` | `fix(strava): retry after a 429` | patch (0.1.0 → 0.1.1) |
| `feat:` | `feat(display): show weekly bar chart` | minor (0.1.0 → 0.2.0) |
| `feat!:` or a `BREAKING CHANGE:` footer | `feat!: new settings format` | major (minor while below 1.0) |
| `docs:` | | listed in the notes, no release on its own |
| `chore:` `ci:` `build:` `refactor:` `style:` `test:` | | no release, hidden from the notes |

How a release happens ([`.github/workflows/release.yml`](.github/workflows/release.yml)):

1. Merge work into `main`. [release-please](https://github.com/googleapis/release-please) opens or updates a **release PR** with the next version and the `CHANGELOG.md` entry built from the commit messages.
2. Merge the release PR. It tags `vX.Y.Z` and publishes a GitHub release with those notes.
3. The firmware job builds that tag and attaches `firmware.bin` and `manifest.json`. Clocks install it within 24 hours, or right away if power-cycled.

Pull requests are built by [`ci.yml`](.github/workflows/ci.yml), which also checks that the PR title is a conventional commit (use squash merges so the title becomes the commit message).

One-time repo setting: **Settings → Actions → General → Workflow permissions**, tick **Allow GitHub Actions to create and approve pull requests** so release-please can open its PR.

## Layout

```
src/main.cpp       polling loop, Wi-Fi, redraw rules
src/strava.cpp     token refresh, stats + latest run
src/goal.cpp       goal checks and when the week, month or year starts
src/screen.cpp     e-paper layout (800×480)
src/settings.cpp   flash storage and the setup Wi-Fi page
src/picture.cpp    stores the picture shown beside the miles
src/webui.cpp      goal, time zone and picture page at runner-clock.local
src/ota.cpp        GitHub-release updates
scripts/build_info.py  stamps version and update repo at build time
tools/strava_auth.py  one-time Strava sign-in
tools/render_preview.py  renders docs/preview.png from the layout
```
