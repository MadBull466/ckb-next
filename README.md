# ckb-next: RGB Driver for Linux

<a target="_blank" href="https://web.libera.chat/?channels=#ckb-next"><img src="https://img.shields.io/badge/%23irc-libera.chat-blue.svg" height="20" alt="irc.libera.chat #ckb-next" /></a>

> [!NOTE]
> **Corsair Darkstar compatibility.** This fork adds support for the Corsair Darkstar RGB Wireless gaming mouse, over both wired USB and the Slipstream wireless receiver. It builds on ckb-next PR 1194 by joncppl.
>
> - Buttons, scroll wheel, DPI controls and RGB lighting zones
> - Wireless battery reporting
> - Forward, backward, left and right tilt gestures, bindable to any action on the **Binding** tab
> - A **Gestures** tab to set each tilt's activation angle (10–80°) and turn each tilt on or off
> - Battery level on the three DPI lights: 3 green at 66 % or more, 2 blue from 33 % to 65 %, 1 red below 33 % (with a 2 % margin at each step, so the lights do not flicker between levels). While charging, the same lights are orange, then all three turn green at 90 %. Switched on or off on the **Lighting** tab, with its own timeout or **Never**. When it is off, those lights are coloured like any other zone
> - A separate timeout for the mouse's other lights ("Turn the main lights off after being inactive for", **Never** by default)
> - "Turn the main lights off after being active for" and "Turn the battery lights off after being active for": the lights turn off after the mouse has been in use that long, even while it is still in use (**Never** by default). After the mouse rests for the cool-down set next to them (3 s by default), moving it turns them back on
> - With "Use DPI indicator" ticked on the **Performance** tab, changing the DPI shows the new DPI stage on the three DPI lights in turquoise for 3 seconds: bottom light, bottom two, all three, top two, top light for stages 1–5
> - Hovering over the Darkstar's battery tray icon shows the percentage ("Battery 72%")
> - The same profiles and settings over USB and the Slipstream receiver. Bluetooth is not supported: ckb-next only works with USB devices
> - A desktop notification when the Darkstar's battery is at 20% or below, switched on or off on the **Device** tab
>
> See [Darkstar tilt gesture setup and validation](src/daemon/darkstar-gestures.md) for details, and [tests/README.md](tests/README.md) for the unit tests.

## Install ckb-next with Corsair Darkstar support

These instructions are for CachyOS, Arch Linux and other Arch-based distributions using systemd. They build the Darkstar fork from source and install its GUI and daemon together.

If you installed `ckb-next` or `ckb-next-git` through your package manager, close the app and remove that package first, for example:

```bash
sudo pacman -Rns ckb-next
```

### 1. Install the build dependencies

```bash
sudo pacman -S --needed base-devel git cmake libsystemd libpulse \
  libxcb xcb-util-wm qt6-base qt6-tools quazip-qt6 qt6-wayland wayland-protocols
```

### 2. Build and install the Darkstar fork

```bash
git clone https://github.com/MadBull466/ckb-next.git
cd ckb-next

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DUSE_WAYLAND=ON
cmake --build build --parallel
sudo cmake --install build
```

Keep the `ckb-next` folder: updating and uninstalling use its `build` folder.

### 3. Start the daemon

```bash
sudo systemctl daemon-reload
sudo udevadm control --reload-rules
sudo systemctl enable --now ckb-next-daemon.service
```

### Updating

Pull the changes, rebuild and install, then restart the daemon and close the GUI. `systemctl enable --now` does not restart a daemon that is already running, so without the restart the old daemon keeps running:

```bash
cd ckb-next
git pull
cmake --build build --parallel
sudo cmake --install build
sudo systemctl restart ckb-next-daemon.service
ckb-next --close
```

Reopen ckb-next from the application menu.

### Uninstalling

From the `ckb-next` folder you installed from:

```bash
cd ckb-next
sudo cmake --build build --target uninstall
sudo udevadm control --reload-rules
```

This closes the GUI, stops and disables the daemon, and removes every file the install added (listed in `build/install_manifest.txt`), including the daemon service, its udev rule and the autostart entry.

To also remove your profiles and settings, and the source folder:

```bash
rm -r ~/.config/ckb-next
cd ..
rm -rf ckb-next
```

**ckb-next** is an open-source driver for Corsair keyboards and mice. It aims to bring the features of Corsair's proprietary CUE software to Linux operating systems. This project is currently a work in progress, but it already supports much of the same functionality, including full RGB animations. More features are coming soon. Testing and bug reports are appreciated!

> __DISCLAIMER__: ckb-next is not an official Corsair product. It is licensed under the GNU General Public License (version 2) in the hope that it will be useful, but with NO WARRANTY of any kind.

![Screenshot](https://i.imgur.com/zMK9jOP.png)

Major features:

- Control multiple devices independently
- United States and European keyboard layouts
- Customizable key bindings
- Per-key lighting and animation
- Reactive lighting
- Multiple profiles/modes with hardware save function
- Adjustable mouse DPI with ability to change DPI on button press

### Important information regarding macOS
macOS is no longer officially supported. For more information, please refer to [issue #660](https://github.com/ckb-next/ckb-next/issues/660).

### General information

Most of the information can be found on [ckb-next wiki pages](https://github.com/ckb-next/ckb-next/wiki).

[Supported devices](https://github.com/ckb-next/ckb-next/wiki#is-my-device-supported). The Corsair Darkstar (`1bb2`) is listed there as requested; it is supported by this fork.

[Installation](https://github.com/ckb-next/ckb-next/wiki/Installation).

[Troubleshooting](https://github.com/ckb-next/ckb-next/wiki/Troubleshooting).

[Known Issues](https://github.com/ckb-next/ckb-next/wiki/Known-Issues).

[Contributing](https://github.com/ckb-next/ckb-next/wiki/Contributing).

[Community Pipe Animation Scripts](https://github.com/ckb-next/ckb-next/wiki/Advanced-Community-Pipe-Scripts).

### Contact

Maintainers reserve the rights to modify and remove issues, pull requests and comments therein, that are denunciating, off-topic, harmful, hateful and overall inappropriate.
Please be appreciative, humble and kind to each other.

* IRC chat: `#ckb-next` channel at [irc.libera.chat](https://web.libera.chat/?channels=#ckb-next)
* [GitHub Issues](https://github.com/ckb-next/ckb-next/issues)

### Running the tests

The tests are not built by the normal build. To build and run them in all five variants (default, 32-bit, sanitizers, clang and coverage):

```bash
python3 -B tests/run_variants.py --build-root /tmp/ckb-variants --jobs 8
```
