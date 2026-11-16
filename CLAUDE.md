# Restaurant Manager

A C++/Qt 5 back-office desktop app for one restaurant manager on one Windows PC, using SQLite. The program is
`RestaurantManager.exe`, and a separate vendor-only licence key generator is `RMKeygen.exe`.

**The full specification is [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md). Read it before any work.** It holds
the requirements, architecture, data model and build order (section 14).

This project replaces `../restaurant_management`, an earlier Python/PySide6 version. That one is only a reference for
past decisions, and none of its code is reused.

## Status

- `docs/REQUIREMENTS.md` was confirmed by the user on 2026-11-15 (English only; all Must and Should items in
  scope; sales in the home currency with no separate tax).
- Build steps 1 (foundation), 2 (stock) and 3 (suppliers) are done: they build with no warnings and all 231 tests
  pass (2026-11-15). The next step is build step 4 (recipes and sales).
- Left for later steps, because what they need doesn't exist yet:
  - step 4: the count screen's warning when that day's sales haven't been entered (FR-I5); sales count as money
    recorded in `CurrencyService::anyMoneyRecorded()` and the `currencies_*` triggers (replace them in the new
    migration, as migration 3 did)
  - step 5: payments and expenses in `anyMoneyRecorded()` / `moneyRecordedIn()` and the triggers; a delivery with a
    payment allocated can't be reversed (`ReceiptService::canReverse`, FR-P7)
  - step 6: the low-stock count and price alerts on the home screen; on-time delivery % from orders' expected
    dates (RS-1).
- Windows Defender sometimes holds a newly built .exe for a minute while it scans it. Linking or running then fails
  with "Permission denied" or "Device or resource busy". Wait and retry; nothing is wrong with the build.
- Monocypher 4.0.2 is vendored; see `3rdparty/monocypher/README.md` for where it came from and its hashes.
- The user asked for mock values instead of being asked for settings. `src/core/licence/vendorpublickey.h` holds a
  **mock** development key pair: private key `C:\Users\a\Documents\RMKeygen\vendor_private.key`, passphrase
  `mock-vendor-passphrase-2026`, log `issued_keys.csv` beside it. This PC (machine code `1GHB9-2GWCQ-EZYSS-S8QQD`)
  is activated: its key is in `%APPDATA%\RestaurantManager\licence.key`. Replace the key pair with a real one,
  with a secret passphrase, before the app goes to any restaurant.

## Toolchain (already installed)

- Qt 5.12.12, MinGW 7.3 64-bit: `C:\Qt\5.12.12\mingw73_64`
- Compiler: `C:\Qt\Tools\mingw730_64\bin`
- Neither is on PATH. Prepend both `bin` folders in each shell that builds. In Git Bash:
  `export PATH="/c/Qt/Tools/mingw730_64/bin:/c/Qt/5.12.12/mingw73_64/bin:$PATH"`
- Build with `qmake` and `mingw32-make`, not CMake.
- `C:\Qt\5.12.12\mingw73_64\bin\qt.conf` (`[Paths]` / `Prefix=..`) was written by hand because the installer's
  patch step didn't run. If `qmake -query QT_INSTALL_PREFIX` shows `c:/Users/qt/work/install`, that file is
  missing.
- `C:\Qt\5.12.12\mingw73_64\mkspecs\qconfig.pri` was changed by the user to `QT_EDITION = OpenSource` and
  `QT_LICHECK =`, as the open-source installer would have done (the original is `qconfig.pri.orig`). Without it
  qmake stops with "Qt license file was not found". Claude is not permitted to edit that file.
- `Qt5Core.dll` still has the wrong install path (`c:/Users/qt/work/install`) built in, so programs outside Qt's
  `bin` can't find Qt's plugins and hang on an invisible error box. `qtconf.pri` writes a `qt.conf` beside every
  program the build makes. Programs built elsewhere need `QT_PLUGIN_PATH=C:/Qt/5.12.12/mingw73_64/plugins`.
- Checked 2026-11-15: Widgets, QSQLITE (SQLite 3.36.0) and QPdfWriter all work.
- Build, in Git Bash from the repo root:
  `mkdir -p build && cd build && qmake ../restaurant_manager.pro && mingw32-make -j8 && mingw32-make check`.
  Libraries go to `build/lib`, programs to `build/bin`.
- QtTest prints nothing into the Bash tool's pipes, though exit codes are right. To see results, run
  `mingw32-make check TESTARGS="-o result.txt,txt"` and read `build/tests/*/result.txt`.
- The screen tests run on Qt's offscreen platform, where Qt 5.12 crashes inside `QMessageBox::showEvent` (the
  real Windows platform is fine). Tests must not open message boxes; test those paths at the service level.
- To smoke-start the app without touching real data, set `RESTAURANT_DATA_DIR` to a scratch folder and
  `QT_QPA_PLATFORM=offscreen`.
- Qt 5.6 can't be downloaded any more. The code avoids Qt APIs newer than 5.6 where that costs nothing, but only
  5.12.12 is tested.
- Python 3.14, for helper scripts only: `C:\Users\a\AppData\Local\Programs\Python\Python314\python.exe`. It is
  not on PATH.

## Ground rules

- C++11, Qt Widgets (no QML), and no Qt Charts, because it is GPL. Draw charts with QPainter.
- Crypto comes only from Monocypher, vendored in `3rdparty/monocypher`.
- Money, quantities and rates are integers, never floating point (see NFR-3).
- The vendor's private key and the keygen's log are never committed. Tests use their own test key pair.
- Build in the order of section 14. Each step ends with its tests passing, then a commit.
