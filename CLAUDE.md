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
- All seven build steps of section 14 are done (2026-11-16): the code builds with no warnings and all 317 tests
  pass. `tools\package.ps1` makes `dist\RestaurantManager-1.0.0.zip`; the packaged program was smoke-started on
  its own DLLs.
- **Version 2** (REQUIREMENTS.md section 15, build steps 8 to 14) was asked for on 2026-12-01, and all of it is
  done (2026-12-01): texts and fonts, easier input, users and roles, two currencies, bills and customers,
  statistics, and the docs and demo data. It builds with no warnings and all 365 tests pass.
  `tools\package.ps1` makes `dist\RestaurantManager-2.0.0.zip`; the packaged program was smoke-started on its
  own DLLs. The plain guides are docs/SETUP.md and docs/GLOSSARY.md (which also goes in the zip).
- Changes asked for on 2026-12-10 (still version 2.0.0): clicking a bill or customer opens that one, an admin
  chooses what clerks can use, and three fixed currencies (build step 15). All 372 tests pass.
- **Three currencies** (REQUIREMENTS.md section 15.3, asked for on 2026-12-10): 内货 (A, home), 外货1 (B,
  `CurrencyService::second()`, setting `second_currency`) and 外货2 (C, `third()`, setting `third_currency`);
  `atPlace(0..2)` gives any of them. `ensureFixedCurrencies()` makes them (USD and CNY, named and given symbols by
  place) and runs at every start and first run; first run no longer asks for a currency (TWD, a mock choice).
  Settings > Currencies shows only names, symbols and the rates of B and C; codes stay inside. Show money with
  `currencies().both(homeMinor, date)` ("450元 | $ 5.00 | RMB 35.00", at the latest rate on or before the date) or
  `bothNative(a, b, c)` for amounts kept in all three. Dishes, bill lines, payments and sales lines have `...B` and
  `...C` columns (migration 10). Bill arithmetic for three currencies is `billDue(totals, paids)` in `bills.h`.
- Colour: `currencyui.h` colours amounts by currency (blue, red, green: theme `currencyA/B/C`). Use
  `ui::setMoneyText(label, text, currencies)` for a label (read it back with `ui::moneyText()`, since the label then
  holds HTML), `ui::colorMoney(view, currencies)` for a table, and `ui::setCurrencyPlace(widget, place)` or
  `ui::currencyLabel(place, name)` for a currency's name. Reports take `ReportOptions::currency` (0 to 2) and show
  every amount in it, converted at the rate on `m_asOf`.
- Users: `AccountService` knows who is signed in (`currentUser()`, `isAdmin()`), and `AuditLog` writes their
  username with every entry. What clerks may use is chosen by an admin (`clerkAccess()`, setting `clerk_access`;
  default `sales,customers`): check it with `account().may("reports")` or `may("change_prices")`, never with
  `isAdmin()` for something a clerk could be given. `MainWindow::canSee()` decides the pages; pages a clerk may not
  see aren't built. Managing users needs an admin, which the service checks itself. Sign out leaves `app.exec()`
  with `MainWindow::kSignOutExitCode`, and `runApplication()` goes back to signing in.
- Bills (`BillService`) drive the day's sales: after every save or cancel, `SalesService::updateFromBills()`
  rewrites the day's sales lines and stock. A day is either from bills or from the version 1 sheet
  (`sales_days.source`), never both. `billDue()` and `payTowards()` hold the FR-M3 arithmetic. Customer
  payments (`CustomerService`) are allocated to bills in `customer_allocations`; `BillService::settle()` puts
  a customer's unused payments on their unpaid bills, and runs after each bill change and payment void.
- Migration 9 rebuilds `sales_lines`, so `migrate()` runs it with foreign keys off and checks them after.
- `PaymentService` is built before `ReceiptService`, which uses it: posting a delivery uses the supplier's
  credit, a return on a paid delivery frees credit, and a paid delivery can't be reversed.
- Reports are `Report` values (sections of formatted rows plus a chart) built by `ReportService::run()`; the
  Reports page, CSV, PDF and printing all show the same `Report`.
- A restore is staged by `BackupService::stageRestore()`. The main window then asks the app to start again
  (`MainWindow::kRestartExitCode`), and `runApplication()` puts it in place with `applyStagedRestore()` before
  opening the database.
- Opening data from an older version first copies it to `backups\restaurant-before-upgrade-<date>-schema<N>.db`
  (`Services::upgradeBackup()`), which is never deleted automatically.
- `tools\run-dev.cmd` starts the development build by double-click: it puts Qt on PATH (the build folder has no Qt
  DLLs, so the .exe alone fails with "Qt5Core.dll was not found") and uses `%USERPROFILE%\Restaurant Manager dev`
  as the data folder, copying this PC's licence key there.
- Demo data: Settings > Backup > Load demo data, only into an empty database (`DemoData`). It adds a clerk,
  `clerk` with the mock password `noodles 2026`, and enters its bills with `BillService::deferSales()` so each
  day's sales are updated once instead of once a bill.
- Windows Defender sometimes holds a newly built .exe for a minute while it scans it. Linking or running then fails
  with "Permission denied" or "Device or resource busy". Wait and retry; nothing is wrong with the build.
- Monocypher 4.0.2 is vendored; see `3rdparty/monocypher/README.md` for where it came from and its hashes.
- The user asked for mock values instead of being asked for settings. `src/core/licence/vendorpublickey.h` holds a
  **mock** development key pair: private key `RMKeygen/vendor_private.key` in this repository, passphrase
  `mock-vendor-passphrase-2026`, log `issued_keys.csv` beside it. The user asked (2026-11-16) for this folder to
  be committed; `.gitignore` lets only `/RMKeygen/` through. This PC (machine code `1GHB9-2GWCQ-EZYSS-S8QQD`)
  is activated: its key is in `%APPDATA%\RestaurantManager\licence.key`. Replace the key pair with a real one,
  with a secret passphrase, kept outside the repository, before the app goes to any restaurant.

## Toolchain (already installed)

These notes are for the original development PC. docs/SETUP.md covers another PC step by step, including one
without internet: copy `C:\Qt` (about 5.5 GB, with the fixes below already in it), install Git
for Windows, and bring the repository with its `.git` folder or as a `git bundle`.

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
- qmake's dependency scan misses most core headers for `tst_screens`, so after changing a struct in a core
  header, delete `build/tests/*/*.o` or the test runs with the old layout and crashes.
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
- The Bash tool can change backslash escapes inside heredocs (`\\` and `\n`). Edit text with backslashes, such
  as `.pro` line continuations and C++ escapes, with the Edit tool instead.
- The release's `windeployqt` folder has no offscreen platform plugin. To smoke-test the packaged program, copy
  the folder, add `plugins\platforms\qoffscreen.dll` to the copy, and run it with `QT_QPA_PLATFORM=offscreen`.

## Ground rules

- C++11, Qt Widgets (no QML), and no Qt Charts, because it is GPL. Draw charts with QPainter.
- Crypto comes only from Monocypher, vendored in `3rdparty/monocypher`.
- Money, quantities and rates are integers, never floating point (see NFR-3).
- No display text in the code (FR-T1).
  - Add each text under the file's section, and show it with `T("section.key")`, or `T("section.key", n)` for a
    text with `one` and `other` forms, from `texts.h`.
  - **New texts go in `resources/texts/en.additions.json`, not `en.json`** (the user's wish, 2026-12-10): the texts
    of every change after version 2 are kept apart. `en.json` only loses texts that are no longer used. Both are
    built in and both can be replaced beside the program; a key is in one file or the other, never both.
  - `tst_texts` fails on a key the files lack, on a text no code uses, on a key in both files, and on any `tr(`.
- The hotkeys (FR-X3) find widgets by object name. `ui::InputHelper` (`inputhelper.h`), installed on the
  application, does this, and also makes every `QComboBox` searchable. Name widgets so it can find them:
  - `new<Thing>` for a button that starts something new (Ctrl+N)
  - `save` or `save<Thing>` for one that saves (Ctrl+S); `savePdf` and `saveCsv` don't count
  - `saveNext` for save-and-start-the-next (Ctrl+Enter), and `print` (Ctrl+P)
  - `search`, or `<thing>Filter`, for the box that Ctrl+F goes to.

  A `refresh()` slot is called by F5.
- No font settings in the code (FR-T2). Use `ui::headingLabel`, `titleLabel`, `figureLabel` and `hintLabel`, or
  `ui::themeFont(style, size)` from `theme.h`.
- No colours in the code either. The look is `resources/style.qss` (Fusion style underneath), with colours named
  from `resources/theme.json`; in code use `ui::themeColor("success")` and the like. A button's look comes from
  its object name (`ui::buttonVariant()`: primary, danger, ghost), set by the InputHelper when it is shown. A
  widget whose look depends on a property (`role`, `kind`, `state`, `accent`) needs `ui::repolish()` after the
  property changes. Icons are our own SVG line drawings in `resources/icons`, listed in `src/app/theme.qrc`, and
  drawn with `ui::themeIcon(name, colour)`; `app.ico` is made from `logo.svg`.
- Screens must work at 1200 x 720, the window's first size. Each page sits in a `ui::FitScroll`, which scrolls only
  below the page's minimum size; a tab taller than its page lays out on `ui::scrollingContent(this)`. Check new
  screens at that size. A label with an Alt key ("&") gets the box beside it as its buddy from the InputHelper.
- The real vendor private key and its keygen log are never committed. The only exception is the mock
  development pair in `RMKeygen/`. Tests use their own test key pair.
- Build in the order of section 14. Each step ends with its tests passing, then a commit.
