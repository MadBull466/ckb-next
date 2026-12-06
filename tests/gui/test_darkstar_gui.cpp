// GUI unit tests for the Corsair Darkstar support:
//   - KeyMap: the Darkstar binding map, including the four tilt controls
//   - KeyAction::defaultAction(): tilt controls start unbound
//   - MacroKeyDelegate: the macro "Add" editor fills in keys that type no text (Ctrl, F5...)
//
// Where the expected values come from:
//   - evdev key codes: linux/input-event-codes.h; X11 and Wayland report the XKB keycode,
//     which is the evdev code + 8; the names must be ckb-next macro key names
//     (MacroTableModel::validMacroKeys);
//   - the tilt controls' names, friendly names, default actions and placement rules: the
//     design of this change (no specification exists); placement is checked as properties
//     (inside the map, no overlap, outside the mouse image), not as copied coordinates;
//   - the overlay start x = 30: KeyWidget's position for the Darkstar image (keywidget.cpp);
//   - other default actions: upstream ckb-next behaviour, except the Darkstar's profile up
//     button switching to the next mode (a design decision of this fork, like profdn's
//     existing "previous mode" default).

#include <QtTest>
#include <QLineEdit>
#include <QTableView>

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
    // The Darkstar overlay image is drawn from x = 30 (KeyWidget's overlay position)
    const KeyMap map(KeyMap::DARKSTAR, KeyMap::US);
    for(const char* name : tiltKeys)
        QVERIFY2(keyRect(map.key(name)).right() <= 30, name);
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

QTEST_MAIN(TestDarkstarGui)
#include "test_darkstar_gui.moc"
