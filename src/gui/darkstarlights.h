#ifndef DARKSTARLIGHTS_H
#define DARKSTARLIGHTS_H

// Corsair Darkstar light rules, used by KbPerf::applyIndicators() and the Lighting tab.
// - Main lights (every LED, and the DPI lights when they do not show the battery): off after
//   a timeout without mouse activity, never by default, or after being in use for a time
//   limit, never by default.
// - Battery lights: the battery level on the three DPI lights (dpiw0, dpiw1, dpiw2),
//   3 green (high), 2 blue (medium) or 1 red (low), with their own timeout (30 s by default)
//   and their own in-use limit (never by default). While charging, the same number of lights
//   is orange instead, and all three turn green at CHARGED_PERCENT.
// - In-use limit: counted from the first mouse activity after a rest of at least the
//   cool-down (each light group has its own, 3 s by default). Once the limit is reached the
//   lights stay off while the mouse is in use; after a rest that long, moving the mouse
//   turns them back on and starts the count again.
// - Battery reads: ckb-next stops reading the battery after BATTERY_READ_IDLE_S without
//   mouse activity, so the mouse can sleep, and reads it again with the next activity. It
//   keeps reading while the mouse charges, so the lights follow the level.
// - DPI change: the DPI lights show the new DPI stage in turquoise for 3 seconds, then go back.

#include <QColor>
#include <QElapsedTimer>
#include <QString>
#include <QtGlobal>

namespace DarkstarLights {

// Timeouts are in seconds without mouse activity; 0 = never
const int MAX_TIMEOUT_S = 24 * 60 * 60;
const int DEFAULT_LIGHTS_TIMEOUT_S = 0;
const int DEFAULT_BATTERY_TIMEOUT_S = 30;
// In-use limits are in seconds since the mouse came back into use; 0 = never
const int DEFAULT_LIGHTS_ON_LIMIT_S = 0;
const int DEFAULT_BATTERY_ON_LIMIT_S = 0;
// Seconds without mouse activity before ckb-next stops reading the battery
const int BATTERY_READ_IDLE_S = 10 * 60;
// The low battery notification shows once at LOW_BATTERY_PERCENT or below, and again only
// after the mouse was charged: seen charging, or back at LOW_BATTERY_REARM_PERCENT or more
const uint LOW_BATTERY_PERCENT = 20;
const uint LOW_BATTERY_REARM_PERCENT = 25;
// Cool-downs are in seconds without mouse activity that end a period of use. Activity is
// reported at most once a second, so a shorter rest could not be told apart from use.
const int MIN_COOLDOWN_S = 2;
const int DEFAULT_COOLDOWN_S = 3;

// A DPI change shows the new DPI stage on the three DPI lights for this long, in this colour
const int DPI_SHOW_MS = 3000;
const QRgb DPI_COLOR = qRgb(64, 224, 208);   // turquoise

// While charging, the battery lights are this colour until CHARGED_PERCENT, where they turn green
const QRgb CHARGING_COLOR = qRgb(255, 100, 0);   // orange
const uint CHARGED_PERCENT = 90;

// DPI lights lit for a DPI stage, as bits: 1 = dpiw0 (bottom), 2 = dpiw1, 4 = dpiw2 (top).
// Stages 1-5 go bottom light, bottom two, all three, top two, top light; the sniper
// stage (0) and a DPI not in the list light all three.
inline int dpiLights(int stage){
    switch(stage){
    case 1: return 1;
    case 2: return 1 | 2;
    case 4: return 2 | 4;
    case 5: return 4;
    default: return 1 | 2 | 4;
    }
}

// True when a time limit is set (0 = never) and elapsedMs has reached it. Used for the
// inactive timeouts, the active limits and the battery read pause.
inline bool isTimeUp(qint64 elapsedMs, int limitS){
    return limitS > 0 && elapsedMs >= qint64(limitS) * 1000;
}

// The same for a timer: false while the timer has not started
inline bool isTimeUp(const QElapsedTimer& timer, int limitS){
    return timer.isValid() && isTimeUp(timer.elapsed(), limitS);
}

// True when mouse activity starts a new period of use: the first activity, or the first
// after a rest of at least the cool-down
inline bool startsUse(bool hadActivity, qint64 msSinceActivity, int cooldownS){
    return !hadActivity || msSinceActivity >= qint64(qMax(cooldownS, MIN_COOLDOWN_S)) * 1000;
}

// Tenths of the tray battery icon to fill for a percentage, rounded to the nearest 10 %
inline int trayTenths(uint percent){
    return int(qMin(percent, 100u) + 5) / 10;
}

// True when the low battery notification should show now. warned remembers that it has shown.
inline bool lowBatteryDue(uint percent, bool discharging, bool enabled, bool& warned){
    if(!discharging || percent >= LOW_BATTERY_REARM_PERCENT)
        warned = false;
    if(!discharging || !enabled || warned || percent > LOW_BATTERY_PERCENT)
        return false;
    warned = true;
    return true;
}

enum Band { UNKNOWN, LOW, MEDIUM, HIGH };

// True for the three lights that show the battery level
inline bool isBatteryLight(const QString& name){
    return name == QLatin1String("dpiw0") || name == QLatin1String("dpiw1") || name == QLatin1String("dpiw2");
}

// Band for a battery percentage, with 2 % hysteresis around 33 % and 66 % so the lights
// do not flicker between two bands
inline Band nextBand(uint percent, Band previous){
    switch(previous){
    case HIGH:
        return percent <= 31 ? LOW : percent <= 64 ? MEDIUM : HIGH;
    case MEDIUM:
        return percent >= 68 ? HIGH : percent <= 31 ? LOW : MEDIUM;
    case LOW:
        return percent >= 68 ? HIGH : percent >= 35 ? MEDIUM : LOW;
    case UNKNOWN:
    default:
        return percent >= 66 ? HIGH : percent >= 33 ? MEDIUM : LOW;
    }
}

// Colours of dpiw0..dpiw2 (fully opaque; black is off)
inline void colors(Band band, bool idle, QRgb out[3]){
    const QRgb off = qRgb(0, 0, 0);
    out[0] = out[1] = out[2] = off;
    if(idle)
        return;
    switch(band){
    case HIGH:
        out[0] = out[1] = out[2] = qRgb(0, 255, 0);
        break;
    case MEDIUM:
        out[0] = out[1] = qRgb(0, 0, 255);
        break;
    case LOW:
        out[0] = qRgb(255, 0, 0);
        break;
    case UNKNOWN:
        break;
    }
}

// The same lights while the mouse charges: orange, then all green from CHARGED_PERCENT
inline void chargingColors(uint percent, Band band, bool idle, QRgb out[3]){
    const bool charged = percent >= CHARGED_PERCENT;
    colors(charged ? HIGH : band, idle, out);
    for(int i = 0; i < 3 && !charged; i++){
        if(out[i] != qRgb(0, 0, 0))
            out[i] = CHARGING_COLOR;
    }
}

}

#endif // DARKSTARLIGHTS_H
