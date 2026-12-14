# Darkstar tilt gestures

Use the four **Tilt** controls on the **Binding** tab to assign actions for the current mode. Bindings are saved with the profile. Use the **Gestures** tab to read and configure each direction's enable state and activation angle.

The mouse's `cmd` FIFO accepts `@<notify> gesture <request ID>:<field>` to read and `@<notify> gesture <request ID>:<field>:<value>` to write. The decimal request ID has one to ten digits and is echoed back so the GUI can discard late replies. Use the Darkstar child device's FIFO for Slipstream. The Bragi transport sends requests via the receiver with the child's address.

| Direction | Binding key (slot) | Angle field (property) | Enable field (property) |
| --- | --- | --- | --- |
| Forward | `tiltforward` (243) | 0 (`0xB7`) | 1 (`0xBB`) |
| Backward | `tiltback` (246) | 2 (`0xB8`) | 3 (`0xBC`) |
| Left | `tiltleft` (245) | 4 (`0xB9`) | 5 (`0xBD`) |
| Right | `tiltright` (244) | 6 (`0xBA`) | 7 (`0xBE`) |

Angles accept 10 through 80 in steps of 10. Enable values are 0 and 1. The reply is `gesture <request ID> <field> <status> <value>` on the selected notify FIFO. Status is `ok`, `unsupported`, `inactive`, `invalid`, `read-failed` or `write-failed`. A value of `-1` means there is no confirmed value. After a write attempt, the daemon reads the property back and returns the actual value when available.

Status rules:

- An angle is reported as the mouse stores it, also outside 10-80 (the GUI shows such a value as it is). An enable value other than 0 or 1 is not a confirmed state: `read-failed`, value `-1`.
- A write is `write-failed` when the mouse rejects it or the read-back value differs from the written one; the value is the read-back value, or `-1` when that read fails too.
- A write the mouse accepts but whose read-back fails is `read-failed`, value `-1`: the new state is unconfirmed.
- An invalid value is rejected without any transfer to the mouse.

Angles and enable states are stored on the mouse and apply to all profiles. This is a deliberate device-level choice: the mouse already keeps them across power cycles, other hosts and iCUE see the same values, and storing them per profile would mean writing them on every profile or mode switch. Selecting another profile, loading an older profile, connecting the mouse, or entering software mode sends no gesture property writes. A direction disabled on the mouse needs to be enabled explicitly in **Gestures** before it can trigger its binding.

Earlier builds on this branch wrote `1` to all four enable properties whenever the mouse entered software mode. That silently re-enabled any gesture the user had disabled, so it was removed. Entering software mode now neither reads nor writes the gesture properties, and the daemon writes nothing about gestures to its log. A mouse that has never had its gestures enabled, by iCUE or an earlier build, will therefore start with them disabled until they are enabled in **Gestures**.

The Slipstream receiver also reports the `darkstar` model. The **Gestures** tab is hidden for it, and the daemon answers `unsupported` to gesture requests sent to the receiver's own FIFO.

All eight property assignments are verified on a Corsair Darkstar. Windows USB captures first showed writes to forward angle `0xB7` in degrees and to right angle `0xBA`. Hardware testing then confirmed the backward and left angle properties, and that clearing an enable property stops that gesture. All values persist across reconnects, daemon restarts and full power cycles over both wired USB and Slipstream. The manual checks below remain useful for re-testing after changes.

## Profiles over USB and wireless

The mouse reports its serial number over USB only. Through the Slipstream receiver the daemon names it `1b1c:1bb2-NoID`, so ckb-next used to treat the two as separate devices. The GUI now saves the Darkstar under that one name (`Devices/1B1C:1BB2-NOID`) however it is connected, so profiles, bindings, lighting and the battery options are shared. A mouse that has only been used over USB starts from its USB profiles. Settings saved earlier under the serial number stay in the file, unused. Two Darkstars on one PC share the same settings. The receiver keeps its own.

## Battery lights

The Darkstar's three DPI lights (`dpiw0`-`dpiw2`) can show the battery level: 3 green above 66 %, 2 blue above 33 %, 1 red below (2 % hysteresis: high drops at 64 %, medium rises at 68 % and drops at 31 %, low rises at 35 %). They turn off after a timeout without mouse activity (movement, scrolling or a button) and on again with the next activity. ckb-next reads the battery level every 2 minutes (every 10 seconds for other devices), since each read goes over the air to the mouse. After 10 minutes without mouse activity it stops reading, so the mouse can sleep, and reads again as soon as the mouse is used. The daemon also stops its 50-second poll of the wireless Darkstar after 10 minutes without input (movement, scrolling, a button or a tilt) and resumes it with the next input. The mouse puts itself to sleep after 4 minutes idle, and any traffic from the PC can keep it awake.

* **Switch:** "Show battery level on DPI lights" on the Darkstar's **Lighting** tab, saved per mode, on by default. Only the Darkstar has it (not the Slipstream receiver); no other device's lights change.
* **Charging:** the same number of lights shows in orange, then all three turn green at 90 %. The timeouts below still apply. ckb-next keeps reading the battery while the mouse charges, even when it is idle.
* **Timeout:** "Turn the battery lights off after being inactive for" below the switch: 1 second to 24 hours, or **Never** (0) to keep them on. Default 30 seconds, saved per mode.
* **While on**, nothing else changes these three lights: the battery colours are fully opaque and the indicator opacity does not apply. Only the DPI change display (below) shows over them, for 3 seconds. ckb-next's own "Turn lights off when idle" still works as before for every device.
* **While off**, the three lights are ordinary lighting zones you colour on the Lighting tab.
* **Main lights timeout:** "Turn the main lights off after being inactive for" on the same tab turns every other LED of the Darkstar off after its own time without mouse activity, over any lighting, animation or indicator, and on again with the next activity. 1 second to 24 hours, or **Never** (0, the default), saved per mode. It is separate from the battery timeout: while the battery lights show, the three DPI lights follow the battery timeout only; while the switch is off, they count as main lights. ckb-next's "Turn lights off when idle" is unchanged.
* **Active limits:** "Turn the main lights off after being active for" and "Turn the battery lights off after being active for", each beside the matching timeout, turn those lights off once the mouse has been in use that long, even while it is still being used. The time counts from the first activity after the mouse has rested for the cool-down. The lights stay off while the mouse is in use; after a rest that long, moving the mouse turns them back on and the count starts again. 1 second to 24 hours, or **Never** (0, the default), saved per mode. The battery limit is greyed out while the battery switch is off.
* **Cool-downs:** "Cool-down before the main lights turn back on" and "Cool-down before the battery lights turn back on", at the end of each row, set how long the mouse must rest before those lights turn back on after their active limit. Moving it sooner keeps them off. 2 seconds to 24 hours (activity is reported once a second, so a shorter rest can't be told apart from use), 3 seconds by default, saved per mode.
* **DPI change:** only with "Use DPI indicator" ticked on the **Performance** tab. When the DPI stage changes (DPI buttons, sniper, a binding or the GUI), the three DPI lights show the new stage in turquoise for 3 seconds: stage 1 lights the bottom light, stage 2 the bottom two, stage 3 all three, stage 4 the top two and stage 5 the top light; sniper lights all three. Then they go back to the battery level or your own colours. With the box unticked the DPI lights never show the DPI level. Opening a mode does not count as a change.
* **Low battery notification:** "Notify when the battery is at 20% or below" on the Darkstar's **Device** tab, on by default and saved per device. It shows once, and again only after the mouse was charged (seen charging, or back at 25% or more), so waking the mouse does not repeat it.
* **Tray icon:** hovering over the Darkstar's battery icon shows the percentage ("Battery 72%") with the device name and charging status below it, instead of the application name. Other devices' battery icons are unchanged.
* **Activity:** buttons arrive as key events. For movement and scrolling the daemon writes `activity` to the Darkstar's notify nodes, at most once a second and only in software mode.

## Manual checks

1. Connect over wired USB. Open **Gestures** and compare all eight values with the mouse's known settings. Adjust every angle and toggle every enable state one at a time. Refresh and confirm only the selected property changed and the physical gesture responds accordingly.
2. In **Binding**, give each direction a distinct action. Include a keyboard output and a non-keyboard action such as a mode switch or a macro. Check that each tilt triggers the correct action once and that buttons, movement, scrolling, DPI and lighting still work. Disable one direction and confirm its binding remains saved.
3. Create two modes with different tilt bindings. Switch modes and restart the GUI to confirm bindings follow the active mode and native settings stay shared. Load a profile created before gesture support and check its existing bindings.
4. Leave one direction disabled and set two different angles. Reconnect, restart the daemon, and then fully power-cycle the mouse. Confirm that the values and bindings return and the disabled gesture stays disabled.
5. Repeat over Slipstream. Check that changes target the mouse and keep working after sleep and reconnect. Switch back to USB and compare settings.
6. Disconnect during a read or write and confirm the GUI remains responsive. Reconnect and reopen **Gestures** to read the mouse's current values. With an older daemon, check that a missing reply leaves the controls unavailable and offers a refresh.
