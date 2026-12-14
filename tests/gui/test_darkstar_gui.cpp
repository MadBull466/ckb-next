// GUI unit tests for the Corsair Darkstar support:
//   - KeyMap: the Darkstar binding map, including the four tilt controls
//   - KeyAction::defaultAction(): tilt controls start unbound
//   - MacroKeyDelegate: the macro "Add" editor fills in keys that type no text (Ctrl, F5...)
//   - DarkstarLights: battery band and colours of the Darkstar's battery lights, and
//     which lights the main-lights timeout leaves to them
//
// Where the expected values come from:
//   - evdev key codes: linux/input-event-codes.h; X11 and Wayland report the XKB keycode,
//     which is the evdev code + 8; the names must be ckb-next macro key names
//     (MacroTableModel::validMacroKeys);
//   - the tilt controls' names, friendly names, default actions and placement rules: the
//     design of this change (no specification exists); placement is checked as properties
//     (inside the map, no overlap, outside the mouse image), not as copied coordinates;
//   - the overlay start x = 49: KeyWidget's position for the Darkstar image (keywidget.cpp);
//   - battery lights: the owner's battery script they replaced (bands at 66 % and 33 %,
//     2 % hysteresis, 3 green / 2 blue / 1 red, all off when idle), and the owner's request
//     for a timeout the user sets, including never (0); documented in
//     src/daemon/darkstar-gestures.md;
//   - other default actions: upstream ckb-next behaviour, except the Darkstar's profile up
//     button switching to the next mode (a design decision of this fork, like profdn's
//     existing "previous mode" default).

#include <QtTest>
#include "flowlayout.h"
#include <QLineEdit>
#include <QTableView>

#include "darkstarlights.h"
#include "keyaction.h"
#include "keymap.h"
#include "macrotablemodel.h"

namespace {

const char* const tiltKeys[] = {"tiltforward", "tiltback", "tiltleft", "tiltright"};

// Keys that type no text, by evdev code (linux/input-event-codes.h), and the ckb-next macro
// key name each must give. Esc (KEY_ESC = 1) is deliberately absent: it cancels editing.
struct EvdevKey { quint32 code; const char* evdevName; const char* macroName; };
const EvdevKey noTextKeys[] = {
    {14, "KEY_BACKSPACE", "bspace"}, {15, "KEY_TAB", "tab"}, {28, "KEY_ENTER", "enter"},
    {29, "KEY_LEFTCTRL", "lctrl"}, {42, "KEY_LEFTSHIFT", "lshift"}, {54, "KEY_RIGHTSHIFT", "rshift"},
    {56, "KEY_LEFTALT", "lalt"}, {58, "KEY_CAPSLOCK", "caps"},
    {59, "KEY_F1", "f1"}, {60, "KEY_F2", "f2"}, {61, "KEY_F3", "f3"}, {62, "KEY_F4", "f4"},
    {63, "KEY_F5", "f5"}, {64, "KEY_F6", "f6"}, {65, "KEY_F7", "f7"}, {66, "KEY_F8", "f8"},
    {67, "KEY_F9", "f9"}, {68, "KEY_F10", "f10"}, {69, "KEY_NUMLOCK", "numlock"},
    {70, "KEY_SCROLLLOCK", "scroll"}, {87, "KEY_F11", "f11"}, {88, "KEY_F12", "f12"},
    {96, "KEY_KPENTER", "numenter"}, {97, "KEY_RIGHTCTRL", "rctrl"}, {99, "KEY_SYSRQ", "prtscn"},
    {100, "KEY_RIGHTALT", "ralt"}, {102, "KEY_HOME", "home"}, {103, "KEY_UP", "up"},
    {104, "KEY_PAGEUP", "pgup"}, {105, "KEY_LEFT", "left"}, {106, "KEY_RIGHT", "right"},
    {107, "KEY_END", "end"}, {108, "KEY_DOWN", "down"}, {109, "KEY_PAGEDOWN", "pgdn"},
    {110, "KEY_INSERT", "ins"}, {111, "KEY_DELETE", "del"}, {113, "KEY_MUTE", "mute"},
    {114, "KEY_VOLUMEDOWN", "voldn"}, {115, "KEY_VOLUMEUP", "volup"}, {119, "KEY_PAUSE", "pause"},
    {125, "KEY_LEFTMETA", "lwin"}, {126, "KEY_RIGHTMETA", "rwin"}, {127, "KEY_COMPOSE", "rmenu"},
    {163, "KEY_NEXTSONG", "next"}, {164, "KEY_PLAYPAUSE", "play"}, {165, "KEY_PREVIOUSSONG", "prev"},
    {166, "KEY_STOPCD", "stop"},
    {183, "KEY_F13", "f13"}, {184, "KEY_F14", "f14"}, {185, "KEY_F15", "f15"}, {186, "KEY_F16", "f16"},
    {187, "KEY_F17", "f17"}, {188, "KEY_F18", "f18"}, {189, "KEY_F19", "f19"}, {190, "KEY_F20", "f20"},
};

QRectF keyRect(const Key& key){
    // Map positions are key centres
    return QRectF(key.x - key.width / 2.0, key.y - key.height / 2.0, key.width, key.height);
}

// Result of pressing a key in a macro key editor
struct PressResult {
    QString text;
    int commits;
    int closes;
    QAbstractItemDelegate::EndEditHint lastHint;
};

PressResult pressKey(quint32 evdevCode, int qtKey, const QString& keyText = QString(),
                     const QString& initialText = QString(), QEvent::Type type = QEvent::KeyPress,
                     quint32 nativeScanCode = 0){
    QLineEdit editor;
    editor.setText(initialText);
    MacroKeyDelegate delegate;
    editor.installEventFilter(&delegate);
    QSignalSpy commits(&delegate, &QAbstractItemDelegate::commitData);
    QSignalSpy closes(&delegate, &QAbstractItemDelegate::closeEditor);
    // On X11 and Wayland the native scan code is the evdev code + 8
    QKeyEvent event(type, qtKey, Qt::NoModifier, nativeScanCode ? nativeScanCode : evdevCode + 8, 0, 0, keyText);
    QCoreApplication::sendEvent(&editor, &event);
    PressResult r{editor.text(), static_cast<int>(commits.count()), static_cast<int>(closes.count()), QAbstractItemDelegate::NoHint};
    if(!closes.isEmpty())
        r.lastHint = closes.last().at(1).value<QAbstractItemDelegate::EndEditHint>();
    return r;
}

// Records the delegate's requests to pause or resume the desktop's global shortcuts
// instead of sending them to the desktop
QList<bool> shortcutCalls;
void recordShortcutCall(bool block){ shortcutCalls.append(block); }
struct RecordShortcutCalls {
    RecordShortcutCalls(){ shortcutCalls.clear(); MacroKeyDelegate::blockGlobalShortcuts = recordShortcutCall; }
    ~RecordShortcutCalls(){ MacroKeyDelegate::blockGlobalShortcuts = previous; }
    void (*previous)(bool) = MacroKeyDelegate::blockGlobalShortcuts;
};

void sendFocus(QLineEdit* editor, QEvent::Type type){
    QFocusEvent event(type, Qt::OtherFocusReason);
    QCoreApplication::sendEvent(editor, &event);
}

} // namespace

class TestDarkstarGui : public QObject {
    Q_OBJECT

private slots:
    // KeyMap
    void tiltControlsExistAndAreBindable();
    void tiltControlsFitTheMapWithoutOverlap();
    void tiltControlsSitOutsideTheMouseImage();
    void existingDarkstarControlsArePreserved();
    void otherMiceHaveNoTiltControls();

    // KeyAction
    void tiltControlsStartUnbound();
    void otherDefaultActionsAreUnchanged();

    // DarkstarLights
    void firstReadingPicksTheBandByThreshold();
    void bandsChangeOnlyPastTheHysteresis();
    void colorsShowThreeTwoOrOneLights();
    void idleOrUnknownTurnsAllLightsOff();
    void chargingShowsOrangeThenGreenFromNinety();
    void timeoutTurnsTheLightsOffAfterTheSetTime();
    void timeoutZeroNeverTurnsTheLightsOff();
    void mainLightsTimeoutIsNeverByDefault();
    void onLimitTurnsTheLightsOffAfterTheSetTimeOfUse();
    void onLimitIsNeverByDefault();
    void usePeriodStartsAfterTheCooldown();
    void trayIconFillsInTenSteps();
    void lowBatteryNotifiesOnceUntilCharged();
    void lowBatteryNotificationCanBeTurnedOff();
    void cooldownCannotBeShorterThanTheActivityReports();
    void settingsMoveToTheNextLineWhenTheWindowIsNarrow();
    void batteryReadsPauseAfterTenMinutesIdle();
    void onlyTheThreeDpiLightsAreBatteryLights();
    void dpiChangeShowsForThreeSeconds();
    void dpiStagesStepFromBottomToTop();

    // MacroKeyDelegate
    void capturesKeysThatTypeNoText_data();
    void capturesKeysThatTypeNoText();
    void eachCodeIsCapturedExactlyWhenListed();
    void escapeStillCancels();
    void printableKeysAreTypedNormally();
    void doesNotReplaceTextAlreadyTyped();
    void ignoresKeyReleaseAndMissingScanCodes();
    void addButtonFlowCreatesPressAndRelease();
    void typedNamesStillWork();
    void focusPausesGlobalShortcutsUntilFocusLeaves();
    void hidingTheEditorResumesGlobalShortcuts();
    void capturingPrintScreenResumesGlobalShortcuts();
    void destroyingThePausedDelegateResumesGlobalShortcuts();
    void unpausedDelegateSendsNothing();
};

// --- KeyMap ---------------------------------------------------------------

void TestDarkstarGui::tiltControlsExistAndAreBindable(){
    const KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    const QMap<QString, QString> friendly{
        {"tiltforward", "Tilt Forward"}, {"tiltback", "Tilt Backward"},
        {"tiltleft", "Tilt Left"}, {"tiltright", "Tilt Right"}};
    for(const char* name : tiltKeys){
        const Key key = map.key(name);
        QVERIFY2(key, name);
        QCOMPARE(key.friendlyName(false), friendly.value(name));
        QVERIFY(key.hasScan);
        QVERIFY(!key.hasLed);
    }
}

void TestDarkstarGui::tiltControlsFitTheMapWithoutOverlap(){
    const KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    const QRectF bounds(0, 0, map.width(), map.height());
    for(const char* name : tiltKeys){
        const QRectF rect = keyRect(map.key(name));
        QVERIFY2(bounds.contains(rect), name);
        for(const Key& other : map){
            if(!other.hasScan || !strcmp(other.name, name))
                continue;
            QVERIFY2(!rect.intersects(keyRect(other)),
                     qPrintable(QString("%1 overlaps %2").arg(name, other.name)));
        }
    }
}

void TestDarkstarGui::tiltControlsSitOutsideTheMouseImage(){
    // The Darkstar overlay image is drawn from x = 49 (KeyWidget's overlay position)
    const KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    for(const char* name : tiltKeys)
        QVERIFY2(keyRect(map.key(name)).right() <= 49, name);
}

void TestDarkstarGui::existingDarkstarControlsArePreserved(){
    const KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    const char* const buttons[] = {
        "mouse1", "mouse2", "mouse3", "wheelup", "wheeldn", "wheellf", "wheelrg",
        "profup", "profdn", "dpiup", "dpidn",
        "thumb1", "thumb2", "thumb3", "thumb4", "thumb5", "thumb6"};
    for(const char* name : buttons){
        QVERIFY2(map.key(name), name);
        QVERIFY2(map.key(name).hasScan, name);
    }
    const char* const zones[] = {
        "frontleft", "frontright", "wheel", "back",
        "bar0", "bar1", "bar2", "bar3", "bar4", "bar5", "dpiw0", "dpiw1", "dpiw2"};
    for(const char* name : zones){
        QVERIFY2(map.key(name), name);
        QVERIFY2(map.key(name).hasLed, name);
    }
}

void TestDarkstarGui::otherMiceHaveNoTiltControls(){
    const KeyMap::Model others[] = {KeyMap::SCIMITAR, KeyMap::M65, KeyMap::IRONCLAW_W, KeyMap::DARKCORERGBPRO};
    for(KeyMap::Model model : others){
        const KeyMap map(model, KeyMap::US);
        for(const char* name : tiltKeys)
            QVERIFY(!map.key(name));
    }
}

// --- KeyAction ------------------------------------------------------------

void TestDarkstarGui::tiltControlsStartUnbound(){
    for(const char* name : tiltKeys)
        QCOMPARE(KeyAction::defaultAction(name, KeyMap::DARKSTAR), QString());
}

void TestDarkstarGui::otherDefaultActionsAreUnchanged(){
    // Outside the Darkstar a tilt name is just an ordinary key name
    QCOMPARE(KeyAction::defaultAction("tiltforward", KeyMap::SCIMITAR), QString("tiltforward"));
    QCOMPARE(KeyAction::defaultAction("mouse1", KeyMap::DARKSTAR), QString("mouse1"));
    QCOMPARE(KeyAction::defaultAction("thumb1", KeyMap::DARKSTAR), QString());
    QCOMPARE(KeyAction::defaultAction("dpiup", KeyMap::DARKSTAR), QString("$dpi:-2"));
    QCOMPARE(KeyAction::defaultAction("profup", KeyMap::DARKSTAR), QString("$mode:-3"));
    QCOMPARE(KeyAction::defaultAction("profdn", KeyMap::DARKSTAR), QString("$mode:-4"));
    // The Ironclaw RGB Wireless also has a profup button; it keeps the upstream default
    QCOMPARE(KeyAction::defaultAction("profup", KeyMap::IRONCLAW_W), QString("profup"));
    QCOMPARE(KeyAction::defaultAction("profdn", KeyMap::IRONCLAW_W), QString("$mode:-4"));
}

// --- DarkstarLights ------------------------------------------------

using namespace DarkstarLights;

void TestDarkstarGui::firstReadingPicksTheBandByThreshold(){
    QCOMPARE(nextBand(100, UNKNOWN), HIGH);
    QCOMPARE(nextBand(66, UNKNOWN), HIGH);
    QCOMPARE(nextBand(65, UNKNOWN), MEDIUM);
    QCOMPARE(nextBand(33, UNKNOWN), MEDIUM);
    QCOMPARE(nextBand(32, UNKNOWN), LOW);
    QCOMPARE(nextBand(0, UNKNOWN), LOW);
}

void TestDarkstarGui::bandsChangeOnlyPastTheHysteresis(){
    // High drops to medium at 64 % and to low at 31 %
    QCOMPARE(nextBand(65, HIGH), HIGH);
    QCOMPARE(nextBand(64, HIGH), MEDIUM);
    QCOMPARE(nextBand(31, HIGH), LOW);
    // Medium rises at 68 % and drops at 31 %
    QCOMPARE(nextBand(67, MEDIUM), MEDIUM);
    QCOMPARE(nextBand(68, MEDIUM), HIGH);
    QCOMPARE(nextBand(32, MEDIUM), MEDIUM);
    QCOMPARE(nextBand(31, MEDIUM), LOW);
    // Low rises to medium at 35 % and to high at 68 %
    QCOMPARE(nextBand(34, LOW), LOW);
    QCOMPARE(nextBand(35, LOW), MEDIUM);
    QCOMPARE(nextBand(68, LOW), HIGH);
}

void TestDarkstarGui::colorsShowThreeTwoOrOneLights(){
    const QRgb off = qRgb(0, 0, 0), green = qRgb(0, 255, 0), blue = qRgb(0, 0, 255), red = qRgb(255, 0, 0);
    QRgb c[3];
    colors(HIGH, false, c);
    QCOMPARE(c[0], green); QCOMPARE(c[1], green); QCOMPARE(c[2], green);
    colors(MEDIUM, false, c);
    QCOMPARE(c[0], blue); QCOMPARE(c[1], blue); QCOMPARE(c[2], off);
    colors(LOW, false, c);
    QCOMPARE(c[0], red); QCOMPARE(c[1], off); QCOMPARE(c[2], off);
    // Fully opaque, so the lighting underneath never shows through
    for(QRgb color : c)
        QCOMPARE(qAlpha(color), 255);
}

void TestDarkstarGui::timeoutTurnsTheLightsOffAfterTheSetTime(){
    QCOMPARE(DEFAULT_BATTERY_TIMEOUT_S, 30);
    QVERIFY(!isTimeUp(29999, 30));
    QVERIFY(isTimeUp(30000, 30));
    QVERIFY(!isTimeUp(999, 1));
    QVERIFY(isTimeUp(1000, 1));
    QVERIFY(isTimeUp(qint64(MAX_TIMEOUT_S) * 1000, MAX_TIMEOUT_S));
    QCOMPARE(MAX_TIMEOUT_S, 24 * 60 * 60);
}

void TestDarkstarGui::timeoutZeroNeverTurnsTheLightsOff(){
    QVERIFY(!isTimeUp(0, 0));
    QVERIFY(!isTimeUp(qint64(365) * 24 * 60 * 60 * 1000, 0));
    // A timer that has not started (no activity yet) never counts as time up
    QElapsedTimer notStarted;
    QVERIFY(!isTimeUp(notStarted, 1));
    QElapsedTimer started;
    started.start();
    QVERIFY(!isTimeUp(started, MAX_TIMEOUT_S));
    QVERIFY(!isTimeUp(started, 0));
}

void TestDarkstarGui::idleOrUnknownTurnsAllLightsOff(){
    const QRgb off = qRgb(0, 0, 0);
    for(Band band : {HIGH, MEDIUM, LOW}){
        QRgb c[3];
        colors(band, true, c);
        QCOMPARE(c[0], off); QCOMPARE(c[1], off); QCOMPARE(c[2], off);
    }
    QRgb c[3];
    colors(UNKNOWN, false, c);
    QCOMPARE(c[0], off); QCOMPARE(c[1], off); QCOMPARE(c[2], off);
}

void TestDarkstarGui::chargingShowsOrangeThenGreenFromNinety(){
    using DarkstarLights::chargingColors;
    const QRgb off = qRgb(0, 0, 0), green = qRgb(0, 255, 0), orange = DarkstarLights::CHARGING_COLOR;
    QRgb c[3];
    // As many lights as without charging
    chargingColors(10, LOW, false, c);
    QCOMPARE(c[0], orange); QCOMPARE(c[1], off); QCOMPARE(c[2], off);
    chargingColors(50, MEDIUM, false, c);
    QCOMPARE(c[0], orange); QCOMPARE(c[1], orange); QCOMPARE(c[2], off);
    for(uint percent : {68u, 89u}){
        chargingColors(percent, HIGH, false, c);
        QCOMPARE(c[0], orange); QCOMPARE(c[1], orange); QCOMPARE(c[2], orange);
    }
    for(uint percent : {90u, 100u}){
        chargingColors(percent, HIGH, false, c);
        QCOMPARE(c[0], green); QCOMPARE(c[1], green); QCOMPARE(c[2], green);
    }
    // The timeouts still turn them off
    const QList<QPair<uint, Band>> allLevels{{10, LOW}, {50, MEDIUM}, {70, HIGH}, {95, HIGH}};
    for(const auto& level : allLevels){
        chargingColors(level.first, level.second, true, c);
        QCOMPARE(c[0], off); QCOMPARE(c[1], off); QCOMPARE(c[2], off);
    }
}

void TestDarkstarGui::mainLightsTimeoutIsNeverByDefault(){
    // Existing profiles keep their lights on until the user sets a main-lights timeout
    QCOMPARE(DEFAULT_LIGHTS_TIMEOUT_S, 0);
    QVERIFY(!isTimeUp(qint64(MAX_TIMEOUT_S) * 1000, DEFAULT_LIGHTS_TIMEOUT_S));
}

void TestDarkstarGui::onLimitTurnsTheLightsOffAfterTheSetTimeOfUse(){
    QVERIFY(!isTimeUp(29999, 30));
    QVERIFY(isTimeUp(30000, 30));
    QVERIFY(isTimeUp(qint64(MAX_TIMEOUT_S) * 1000, MAX_TIMEOUT_S));
    QVERIFY(!isTimeUp(qint64(365) * 24 * 60 * 60 * 1000, 0));
}

void TestDarkstarGui::onLimitIsNeverByDefault(){
    QCOMPARE(DEFAULT_LIGHTS_ON_LIMIT_S, 0);
    QCOMPARE(DEFAULT_BATTERY_ON_LIMIT_S, 0);
    QVERIFY(!isTimeUp(qint64(MAX_TIMEOUT_S) * 1000, DEFAULT_LIGHTS_ON_LIMIT_S));
    QVERIFY(!isTimeUp(qint64(MAX_TIMEOUT_S) * 1000, DEFAULT_BATTERY_ON_LIMIT_S));
}

void TestDarkstarGui::usePeriodStartsAfterTheCooldown(){
    // Default: 3 s, the fixed pause before the cool-down became a setting
    QCOMPARE(DEFAULT_COOLDOWN_S, 3);
    // The first activity starts a period of use
    QVERIFY(startsUse(false, 0, DEFAULT_COOLDOWN_S));
    // Activity reports come at most once a second while in use: that continues the period
    QVERIFY(!startsUse(true, 1000, DEFAULT_COOLDOWN_S));
    QVERIFY(!startsUse(true, 2999, DEFAULT_COOLDOWN_S));
    // After a rest of the cool-down, the next activity starts a new period, which turns the
    // lights back on
    QVERIFY(startsUse(true, 3000, DEFAULT_COOLDOWN_S));
    // A longer cool-down needs a longer rest
    QVERIFY(!startsUse(true, 59999, 60));
    QVERIFY(startsUse(true, 60000, 60));
}

void TestDarkstarGui::cooldownCannotBeShorterThanTheActivityReports(){
    // Reports come at most once a second, so a rest under MIN_COOLDOWN_S is still use
    QCOMPARE(MIN_COOLDOWN_S, 2);
    QVERIFY(!startsUse(true, 1999, 0));
    QVERIFY(!startsUse(true, 1999, 1));
    QVERIFY(startsUse(true, 2000, 0));
}

void TestDarkstarGui::settingsMoveToTheNextLineWhenTheWindowIsNarrow(){
    // Three settings of 100 x 20, 32 apart, lines 6 apart (as on the Lighting tab)
    QWidget window;
    FlowLayout* row = new FlowLayout(32, 6);
    window.setLayout(row);
    QWidget* items[3];
    for(QWidget*& item : items){
        item = new QWidget(&window);
        item->setFixedSize(100, 20);
        row->addWidget(item);
    }
    // Wide enough: one line, which is also the preferred size
    QCOMPARE(row->sizeHint(), QSize(364, 20));
    QCOMPARE(row->heightForWidth(364), 20);
    // One pixel too narrow for the third: it moves to the start of the next line
    QCOMPARE(row->heightForWidth(363), 46);
    row->setGeometry(QRect(0, 0, 300, 46));
    QCOMPARE(items[0]->geometry(), QRect(0, 0, 100, 20));
    QCOMPARE(items[1]->geometry(), QRect(132, 0, 100, 20));
    QCOMPARE(items[2]->geometry(), QRect(0, 26, 100, 20));
    // Narrower than two: one per line, never narrower than one setting
    QCOMPARE(row->heightForWidth(150), 72);
    QCOMPARE(row->minimumSize(), QSize(100, 20));
}

void TestDarkstarGui::batteryReadsPauseAfterTenMinutesIdle(){
    QCOMPARE(BATTERY_READ_IDLE_S, 10 * 60);
    QVERIFY(!isTimeUp(qint64(BATTERY_READ_IDLE_S) * 1000 - 1, BATTERY_READ_IDLE_S));
    QVERIFY(isTimeUp(qint64(BATTERY_READ_IDLE_S) * 1000, BATTERY_READ_IDLE_S));
}

void TestDarkstarGui::onlyTheThreeDpiLightsAreBatteryLights(){
    // While the battery lights show, the main-lights timeout leaves exactly these alone
    KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    QStringList battery;
    for(const Key& key : map)
        if(key.hasLed && isBatteryLight(key.name))
            battery << key.name;
    battery.sort();
    QCOMPARE(battery, QStringList({"dpiw0", "dpiw1", "dpiw2"}));
    QVERIFY(!isBatteryLight("dpiw3"));
    QVERIFY(!isBatteryLight("dpi"));
    QVERIFY(!isBatteryLight("wheel"));
    QVERIFY(!isBatteryLight(""));
}

void TestDarkstarGui::dpiChangeShowsForThreeSeconds(){
    // The owner's request: after a DPI change the DPI lights show the stage in turquoise
    // for 3 seconds
    QCOMPARE(DPI_SHOW_MS, 3000);
    QCOMPARE(DPI_COLOR, qRgb(64, 224, 208));
}

void TestDarkstarGui::dpiStagesStepFromBottomToTop(){
    // The owner's request: stages 1-5 light the bottom light, the bottom two, all three, the
    // top two, the top light (bits: 1 = dpiw0 bottom, 2 = dpiw1, 4 = dpiw2 top)
    QCOMPARE(dpiLights(1), 1);
    QCOMPARE(dpiLights(2), 1 | 2);
    QCOMPARE(dpiLights(3), 1 | 2 | 4);
    QCOMPARE(dpiLights(4), 2 | 4);
    QCOMPARE(dpiLights(5), 4);
    // Sniper (0) and a DPI not in the list (KbPerf::OTHER) light all three
    QCOMPARE(dpiLights(0), 1 | 2 | 4);
    QCOMPARE(dpiLights(6), 1 | 2 | 4);
}

// --- MacroKeyDelegate -----------------------------------------------------

void TestDarkstarGui::capturesKeysThatTypeNoText_data(){
    QTest::addColumn<quint32>("evdev");
    QTest::addColumn<QString>("expected");
    for(const EvdevKey& key : noTextKeys)
        QTest::newRow(key.evdevName) << key.code << QString(key.macroName);
}

void TestDarkstarGui::capturesKeysThatTypeNoText(){
    QFETCH(quint32, evdev);
    QFETCH(QString, expected);
    const PressResult r = pressKey(evdev, Qt::Key_unknown);
    QCOMPARE(r.text, expected);
    QCOMPARE(r.commits, 1);
    QCOMPARE(r.closes, 1);
    QCOMPARE(r.lastHint, QAbstractItemDelegate::NoHint);
}

void TestDarkstarGui::eachCodeIsCapturedExactlyWhenListed(){
    // Every code: captured exactly when it is in the table, with the table's name
    for(quint32 code = 0; code < 768; code++){
        const EvdevKey* expected = nullptr;
        for(const EvdevKey& key : noTextKeys)
            if(key.code == code)
                expected = &key;
        const PressResult r = pressKey(code, Qt::Key_unknown);
        if(expected){
            QVERIFY2(r.commits == 1, qPrintable(QString("%1 not captured").arg(expected->evdevName)));
            QCOMPARE(r.text, QString(expected->macroName));
            QVERIFY2(MacroTableModel::validMacroKeys.contains(r.text), expected->macroName);
        } else {
            QVERIFY2(r.commits == 0, qPrintable(QString("code %1 captured as %2").arg(code).arg(r.text)));
        }
    }
}

void TestDarkstarGui::escapeStillCancels(){
    const PressResult r = pressKey(1, Qt::Key_Escape);
    QCOMPARE(r.text, QString());
    QCOMPARE(r.commits, 0);
    QCOMPARE(r.closes, 1);
    QCOMPARE(r.lastHint, QAbstractItemDelegate::RevertModelCache);
}

void TestDarkstarGui::printableKeysAreTypedNormally(){
    const PressResult a = pressKey(30, Qt::Key_A, "a");
    QCOMPARE(a.text, QString("a"));
    QCOMPARE(a.commits, 0);
    const PressResult one = pressKey(2, Qt::Key_1, "1");
    QCOMPARE(one.text, QString("1"));
    QCOMPARE(one.commits, 0);
}

void TestDarkstarGui::doesNotReplaceTextAlreadyTyped(){
    const PressResult ctrl = pressKey(29, Qt::Key_Control, QString(), "lsh");
    QCOMPARE(ctrl.text, QString("lsh"));
    QCOMPARE(ctrl.commits, 0);
    // Backspace edits the text instead of being captured
    const PressResult bspace = pressKey(14, Qt::Key_Backspace, QString(), "lsh");
    QCOMPARE(bspace.text, QString("ls"));
    QCOMPARE(bspace.commits, 0);
}

void TestDarkstarGui::ignoresKeyReleaseAndMissingScanCodes(){
    QCOMPARE(pressKey(29, Qt::Key_Control, QString(), QString(), QEvent::KeyRelease).commits, 0);
    // Scan codes at or below the evdev offset of 8 don't name a key
    QCOMPARE(pressKey(0, Qt::Key_Control, QString(), QString(), QEvent::KeyPress, 1).commits, 0);
    QCOMPARE(pressKey(0, Qt::Key_Control, QString(), QString(), QEvent::KeyPress, 8).commits, 0);
}

void TestDarkstarGui::addButtonFlowCreatesPressAndRelease(){
    // What RebindWidget's Add button does: add a blank row, edit its key, press left Ctrl
    MacroTableModel model;
    QTableView view;
    view.setModel(&model);
    MacroKeyDelegate delegate;
    view.setItemDelegateForColumn(1, &delegate);
    view.show();

    const QModelIndex idx = model.addBlankElement();
    view.setCurrentIndex(idx);
    view.edit(idx);
    QLineEdit* editor = view.findChild<QLineEdit*>();
    QVERIFY(editor);
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Control, Qt::ControlModifier, 29 + 8, 0, 0);
    QCoreApplication::sendEvent(editor, &press);

    QCOMPARE(model.length(), 2);
    QCOMPARE(model.at(0).key, QString("lctrl"));
    QVERIFY(model.at(0).keyDown);
    QCOMPARE(model.at(1).key, QString("lctrl"));
    QVERIFY(!model.at(1).keyDown);
}

void TestDarkstarGui::typedNamesStillWork(){
    MacroTableModel model;
    QTableView view;
    view.setModel(&model);
    MacroKeyDelegate delegate;
    view.setItemDelegateForColumn(1, &delegate);
    view.show();

    QModelIndex idx = model.addBlankElement();
    view.setCurrentIndex(idx);
    view.edit(idx);
    QLineEdit* editor = view.findChild<QLineEdit*>();
    QVERIFY(editor);
    QTest::keyClicks(editor, "rshift");
    QTest::keyClick(editor, Qt::Key_Return);
    // Qt applies a typed entry on Return through a queued call
    QTRY_COMPARE(model.length(), 2);
    QCOMPARE(model.at(0).key, QString("rshift"));

    // An unknown name is still rejected and its blank row removed
    idx = model.addBlankElement();
    view.setCurrentIndex(idx);
    // Let the first editor finish closing
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    view.edit(idx);
    editor = view.findChild<QLineEdit*>();
    QVERIFY(editor);
    QTest::keyClicks(editor, "ctrl");
    QTest::keyClick(editor, Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(model.length(), 2);
    QCOMPARE(model.at(1).key, QString("rshift"));
}

void TestDarkstarGui::focusPausesGlobalShortcutsUntilFocusLeaves(){
    RecordShortcutCalls record;
    const QList<bool>& calls = shortcutCalls;
    MacroKeyDelegate delegate;
    QLineEdit editor;
    editor.installEventFilter(&delegate);
    sendFocus(&editor, QEvent::FocusIn);
    QCOMPARE(calls, QList<bool>({true}));
    // Focus again while paused: no second request
    sendFocus(&editor, QEvent::FocusIn);
    QCOMPARE(calls, QList<bool>({true}));
    sendFocus(&editor, QEvent::FocusOut);
    QCOMPARE(calls, QList<bool>({true, false}));
    sendFocus(&editor, QEvent::FocusOut);
    QCOMPARE(calls, QList<bool>({true, false}));
}

void TestDarkstarGui::hidingTheEditorResumesGlobalShortcuts(){
    RecordShortcutCalls record;
    const QList<bool>& calls = shortcutCalls;
    MacroKeyDelegate delegate;
    QLineEdit editor;
    editor.installEventFilter(&delegate);
    sendFocus(&editor, QEvent::FocusIn);
    QHideEvent hide;
    QCoreApplication::sendEvent(&editor, &hide);
    QCOMPARE(calls, QList<bool>({true, false}));
}

void TestDarkstarGui::capturingPrintScreenResumesGlobalShortcuts(){
    RecordShortcutCalls record;
    const QList<bool>& calls = shortcutCalls;
    MacroKeyDelegate delegate;
    QSignalSpy commits(&delegate, &QAbstractItemDelegate::commitData);
    QLineEdit editor;
    editor.installEventFilter(&delegate);
    sendFocus(&editor, QEvent::FocusIn);
    // Print Screen: evdev KEY_SYSRQ (99)
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Print, Qt::NoModifier, 99 + 8, 0, 0);
    QCoreApplication::sendEvent(&editor, &press);
    QCOMPARE(editor.text(), QString("prtscn"));
    QCOMPARE(commits.count(), 1);
    // Resumed as soon as the key is captured, before the editor closes
    QCOMPARE(calls, QList<bool>({true, false}));
}

void TestDarkstarGui::destroyingThePausedDelegateResumesGlobalShortcuts(){
    RecordShortcutCalls record;
    const QList<bool>& calls = shortcutCalls;
    {
        MacroKeyDelegate delegate;
        QLineEdit editor;
        editor.installEventFilter(&delegate);
        sendFocus(&editor, QEvent::FocusIn);
        editor.removeEventFilter(&delegate);
    }
    QCOMPARE(calls, QList<bool>({true, false}));
}

void TestDarkstarGui::unpausedDelegateSendsNothing(){
    RecordShortcutCalls record;
    const QList<bool>& calls = shortcutCalls;
    {
        MacroKeyDelegate delegate;
        QLineEdit editor;
        editor.installEventFilter(&delegate);
        // A key or focus loss without focus first changes nothing on the desktop
        QKeyEvent press(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, 30 + 8, 0, 0, "a");
        QCoreApplication::sendEvent(&editor, &press);
        sendFocus(&editor, QEvent::FocusOut);
        editor.removeEventFilter(&delegate);
    }
    QVERIFY(calls.isEmpty());
}

void TestDarkstarGui::trayIconFillsInTenSteps(){
    using DarkstarLights::trayTenths;
    QCOMPARE(trayTenths(0), 0);
    QCOMPARE(trayTenths(4), 0);
    QCOMPARE(trayTenths(5), 1);
    QCOMPARE(trayTenths(62), 6);
    QCOMPARE(trayTenths(65), 7);
    QCOMPARE(trayTenths(94), 9);
    QCOMPARE(trayTenths(95), 10);
    QCOMPARE(trayTenths(100), 10);
    // Out-of-range readings never overfill the icon
    QCOMPARE(trayTenths(250), 10);
}

void TestDarkstarGui::lowBatteryNotifiesOnceUntilCharged(){
    using DarkstarLights::lowBatteryDue;
    bool warned = false;
    QVERIFY(!lowBatteryDue(21, true, true, warned));
    QVERIFY(lowBatteryDue(20, true, true, warned));
    // Not again while it keeps draining, or wobbles around the limit
    QVERIFY(!lowBatteryDue(19, true, true, warned));
    QVERIFY(!lowBatteryDue(24, true, true, warned));
    QVERIFY(!lowBatteryDue(20, true, true, warned));
    // Never while charging; once charged (even a little) it can warn again
    QVERIFY(!lowBatteryDue(10, false, true, warned));
    QVERIFY(lowBatteryDue(12, true, true, warned));
    // Charged while ckb-next was not looking: only the level shows it
    QVERIFY(!lowBatteryDue(25, true, true, warned));
    QVERIFY(lowBatteryDue(20, true, true, warned));
}

void TestDarkstarGui::lowBatteryNotificationCanBeTurnedOff(){
    using DarkstarLights::lowBatteryDue;
    bool warned = false;
    QVERIFY(!lowBatteryDue(5, true, false, warned));
    // Turned on while already low: warns straight away, but turning it off and on does not repeat it
    QVERIFY(lowBatteryDue(5, true, true, warned));
    QVERIFY(!lowBatteryDue(5, true, false, warned));
    QVERIFY(!lowBatteryDue(5, true, true, warned));
}

QTEST_MAIN(TestDarkstarGui)
#include "test_darkstar_gui.moc"
