#ifndef DARKSTARBATTERYLIGHTS_H
#define DARKSTARBATTERYLIGHTS_H

// Battery level on the Corsair Darkstar's three DPI lights (dpiw0, dpiw1, dpiw2), as the
// former darkstar-battery.py script showed it: 3 green (high), 2 blue (medium), 1 red (low),
// all off after a timeout without mouse activity (30 s by default, or never).
// The main lights (every other LED, and the DPI lights when they do not show the battery)
// have their own timeout, off ("never") by default.
// Used by KbPerf::applyIndicators() and the Lighting tab.

#include <QColor>
#include <QString>
#include <QtGlobal>

namespace DarkstarBatteryLights {

enum Band { UNKNOWN, LOW, MEDIUM, HIGH };

// The lights turn off after this many seconds without mouse activity; 0 = never
const int DEFAULT_TIMEOUT_S = 30;
const int MAX_TIMEOUT_S = 24 * 60 * 60;
// The main lights turn off after this many seconds without mouse activity; 0 = never
const int DEFAULT_LIGHTS_TIMEOUT_S = 0;

// True for the three lights that show the battery level
inline bool isBatteryLight(const QString& name){
    return name == QLatin1String("dpiw0") || name == QLatin1String("dpiw1") || name == QLatin1String("dpiw2");
}

// True when the lights should be off: a timeout is set and the mouse has been idle that long
inline bool isIdle(qint64 idleMs, int timeoutS){
    return timeoutS > 0 && idleMs >= qint64(timeoutS) * 1000;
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

}

#endif // DARKSTARBATTERYLIGHTS_H
