# ckb-next unit tests (Corsair Darkstar support)

Host-side unit tests for the Darkstar code added in this fork: the daemon's tilt gesture
input, `gesture` command, "activity" notifications and idle poll pause, and the GUI's Tilt
bindings, Gestures tab, macro key editor, battery and DPI lights, light timeouts and battery
read pause.
They need no device and no display.

## Concept

The **unchanged source files** are compiled into the test programs. What they depend on
outside the code under test is replaced by small fakes:

```
 test cases                 what should happen (from a specification, a hardware check or the design)
     |
 code under test            device_bragi.c, keymap.c, keymap_patch.c, keymap.cpp, keyaction.cpp,
                            macrotablemodel.cpp, gesturewidget.cpp (unchanged)
     |
 fakes                      Bragi property transport, locks, notify output, OS input, Kb device
```

* **Daemon tests** (`tests/daemon/`, C) `#include` the source file, so static functions can
  be tested without changing the source. Helpers: `tests/daemon/test_common.h`.
* **GUI tests** (`tests/gui/`, Qt Test) link the GUI sources they test and run with the
  offscreen Qt platform. `GestureWidget` is compiled against a fake `Kb` (`fake_kb.h`).

## Running

```sh
cmake -S . -B ../ckb-next-test-build/default -DWITH_TESTS=ON -DSAFE_INSTALL=OFF -DSAFE_UNINSTALL=OFF
cmake --build ../ckb-next-test-build/default --parallel
ctest --test-dir ../ckb-next-test-build/default --output-on-failure
```

`WITH_TESTS` is off by default, so normal builds and installs are unchanged. Keep build
output outside the checkout. Each ctest entry has a 60 s limit (a run takes well under 1 s).

All variants at once (configure, build the test targets only, run, summarise):

```sh
python3 -B tests/run_variants.py [--variants default,m32,san,clang,cov] [--jobs N] [--build-root DIR]
```

| Variant | Build | Tests |
|---|---|---|
| `default` | GCC, `-O0` | all |
| `m32` | GCC `-m32` (32-bit `size_t`, `long`, pointers: i686 and 32-bit ARM distributions) | daemon only (the GUI needs a 32-bit Qt) |
| `san` | GCC, AddressSanitizer + UndefinedBehaviorSanitizer, `-fno-sanitize-recover=all` (C++ without the `vptr` check: `test_darkstar_gui` links `keyaction.cpp` without the classes it calls into) | all |
| `clang` | clang / clang++ | all |
| `cov` | GCC `--coverage` | all, then gcov function coverage of the code under test |

A variant whose compiler or multilib support is missing is reported as SKIPPED.

## Test programs

| Program | Code under test | What it checks |
|---|---|---|
| `test_device_bragi` | `src/daemon/device_bragi.c` | `gesture` command (parsing, validation, replies, read / write failures, receiver vs. mouse, locking); activation neither reads nor writes the gesture settings; the poll pauses for a wireless Darkstar idle 10 minutes, never for a wired one or other devices |
| `test_command` | `src/daemon/command.c` | `gesture` words reach the handler with their `@N` node; neighbouring commands keep their handlers; `gesture` still answered for a device that needs a firmware update |
| `test_keymap_darkstar` | `src/daemon/keymap.c`, `keymap_patch.c` | tilt reports become one press and release of the right tilt key, wired and via the receiver; non-gesture reports, other mice and hardware mode; Darkstar button report; key names; the once-a-second `activity` line for the battery lights |
| `test_darkstar_gui` | `src/gui/keymap.cpp`, `keyaction.cpp`, `macrotablemodel.cpp`, `darkstarlights.h`, `flowlayout.cpp` | Tilt controls in the binding map; default actions; macro "Add" key capture, and pausing the desktop's global shortcuts while the key editor has focus (through a fake); battery light bands and colours; main-lights timeout default and which lights it leaves to the battery; cool-downs; Lighting tab settings moving to the next line when the window is narrow |
| `test_gesturewidget` | `src/gui/gesturewidget.cpp` | Gestures tab: reads, display, writes, failures, stale replies, refresh |

## Conventions

* **Where expected values come from.** Each test file starts with the sources of its expected
  values: a specification (Linux `input-event-codes.h`), the owner's hardware checks and USB
  captures (gesture reports, Bragi properties 0xB7-0xBE), the protocol document
  `src/daemon/darkstar-gestures.md`, or a recorded design decision. A value is never copied
  from what the code currently produces without the characterization marker below.
* **Characterization tests** document what the code does today where the correct behaviour
  is not confirmed: daemon `RUN_CHARACTERIZATION(...)`, function names starting with
  `characterization_`. Each one is listed under "Needs review".
* **Known issues** describe the INTENDED behaviour and fail because of a suspected defect:
  daemon `RUN_KNOWN_ISSUE(fn, "why", "defect check")`. The run stays green while they fail.
  The first failing check must be the named defect check, otherwise the run fails; a fake
  violation inside a known-issue test always fails the run. When a known issue starts
  passing, the run fails ("fixed? remove the marker"). Each one is listed below.
* **Strict fakes.** A fake fails the test on a call the real hardware or code would reject or
  that the code under test must not make (an unexpected property, a raw USB transfer, an
  unbalanced or missing lock, an invalid notify node; in the GUI, a request the daemon would
  reject). Every fake has a header saying what it models, its source, what it does not
  model, how it is strict and a confidence rating.
* **One behaviour per test**, named as a statement that is true when the test passes. Each
  test resets the fakes and devices it uses, so tests do not depend on order.
* **Proving the tests can fail.** Before relying on new tests, plant defects in a copy of the
  code (outside the repository) and check that a test fails for each.

## Known issues

None open. Fixed (the tests are now plain tests and guard against a regression):

| Id | Test | Defect (fixed in `keymap.c`: tilt reports are ignored in hardware mode) |
|---|---|---|
| KI-1 | `test_hw_mode_wired_tilt_report_changes_no_buttons_or_movement` (defect check: the held button stays held) | In hardware mode (no GUI connected, the daemon keeps the mouse inactive) a tilt report went to `hid_mouse_translate`, which read byte 0 as the button state and bytes 4-7 as movement: held buttons were released and the pointer moved by the direction value (0-3). |
| KI-2 | `test_hw_mode_wireless_tilt_report_does_not_click` (defect check: no left button) | The same for the wireless prefix `0x01`: byte 0 = 1 pressed the left button. |

`test_hw_mode_ordinary_mouse_report_is_still_read` checks that the fix does not swallow
ordinary mouse reports. Whether the mouse sends tilt reports in hardware mode at all has not
been checked on hardware; the fix is harmless if it does not.

## Needs review

| Test | What it records |
|---|---|
| `characterization_each_button_bit_presses_its_named_key` | Report bit 0-14 -> `mouse1 mouse2 mouse3 wheellf wheelrg thumb2 thumb1 thumb5 thumb6 thumb3 thumb4 dpiup dpidn profup profdn`. The physical button behind each bit comes only from the comments of `darkstar_lut`. |
| `characterization_darkstar_report_has_no_wheel_byte` | The Darkstar's button report carries no wheel byte (it is in `SW_PKT_HAS_NO_WHEEL`). |

## Not covered

These need the running application and are covered only by the manual checks in
`src/daemon/darkstar-gestures.md`:

* `Kb::requestGestureSetting` (request text) and the `gesture` branch of `Kb::readNotify`;
* `KeyMap::getModel("darkstar")` against the daemon's model name, and the
  `KeyMap::friendlyName` fallback to the Darkstar map;
* saving and loading tilt bindings with a profile and mode (the generic `KbBind` save / load);
* `KbWidget`: the Gestures tab's position and its hiding for the receiver;
* `RebindWidget`: the order fix in `setSelection` and the macro key editor set-up;
* `GestureWidget`'s 25 s reply timeout;
* the Darkstar DPI and lighting screens (`MPerfWidget::setDarkStar`, `KbPerf` DPI lights);
* the Darkstar-only key labels on the Binding tab (`KeyWidget`: ▲/▼ on the profile buttons,
  ◀/▶ on the wheel tilt buttons; other mice keep upstream's labels);
* the battery lights in the running GUI: `KbPerf::applyIndicators` (battery lights only on the
  Darkstar, off with the switch),
  `Kb::readNotify` forwarding `activity` (a one-word line, so it is handled before the
  two-word check; missing that once meant movement never woke the lights, found on the
  mouse), the Lighting tab's switch and timeout box and their
  saving per mode (the timeout rule itself is tested: `DarkstarLights::isTimeUp`);
* the Darkstar DPI change display in the running GUI: `KbPerf::applyIndicators` noticing the
  stage change and showing it for 3 seconds over the battery lights, only with "Use DPI
  indicator" ticked (`DPI_SHOW_MS`, `DPI_COLOR`
  and `dpiLights` are tested);
* the Darkstar main-lights timeout in the running GUI: `KbPerf::applyIndicators` turning the
  other LEDs off after it, the Lighting tab's "Turn the main lights off after being inactive for" box and its
  saving per mode (`isTimeUp` and `isBatteryLight` are tested);
* the Darkstar in-use limits in the running GUI: `KbPerf::darkstarActivity` starting a period
  of use after a pause, `KbPerf::applyIndicators` turning the main or battery lights off after
  it, the two "after being active for" and two cool-down boxes and their saving per mode (`startsUse` and
  `isTimeUp` are tested);
* the poll thread skipping the real USB poll while the wireless Darkstar is idle, and the input
  thread recording the time of each Darkstar input (`darkstar_poll_paused` is tested);
* the Darkstar battery reads in the running GUI: `Kb::updateBattery` pausing after 10 minutes
  without activity and the next activity reading again (`BATTERY_READ_IDLE_S` is tested);
* the real D-Bus call that pauses KDE's global shortcuts (`blockKdeGlobalShortcuts` in
  `macrotablemodel.cpp`; it is compiled only with `USE_DBUS_MENU`, which the tests leave off, so
  they never pause the desktop's shortcuts) and Print Screen then reaching the macro key editor;
* first run creating a blank "Default" profile ahead of "Demo" and selecting it (`Kb::load`,
  every device; checked by hand with an empty config: Default selected, Demo listed, a picked
  Demo kept on the next start and no second Default);
* the Darkstar battery tray icon's hover text (`BatteryStatusTrayIcon::showPercentOnHover`);
* daemon DPI and lighting: `dpi_bragi.c` (combined DPI property), `led_bragi.c`, the
  `darkstarpatch` LED zones and `N_MOUSE_ZONES_EXTENDED` (12 -> 13), the wired / wireless
  product tables in `usb.c` / `usb.h`.

## Limitations

* No threads run: the daemon's input and command threads are called directly, so races
  between them are not found. Lock order and balance are checked by the fakes.
* The device side is modelled from hardware checks, not from a Corsair specification.
* The GUI tests use Qt's offscreen platform, so drawing (`KeyWidget`) is not checked.
* Windows and macOS builds are not covered (ckb-next's daemon is Linux / macOS only).
