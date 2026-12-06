// GUI unit tests for the Darkstar Gestures tab (GestureWidget), driven by a fake
// device that records each request and lets the test send the daemon's replies.
//
// Where the expected behaviour comes from: the request / reply protocol and the statuses in
// src/daemon/darkstar-gestures.md, the 10-80 degree range in steps of 10 from the Windows
// USB captures and the protocol document, and the tab's design (read all eight settings on
// opening, one request at a time, show only values the mouse confirmed). Message texts are
// matched on a key word only.

#include "fake_kb.h"
#include "gesturewidget.cpp"

#include <QtTest>

namespace {

// Device state used for reads: angle, enabled for forward, backward, left, right
const int defaultSettings[8] = {40, 1, 20, 1, 20, 1, 30, 1};

struct Tab {
    Kb kb;
    GestureWidget widget{&kb};

    QList<QComboBox*> angles() const { return widget.findChildren<QComboBox*>(); }
    QList<QCheckBox*> enables() const { return widget.findChildren<QCheckBox*>(); }
    QLabel* status() const { return qobject_cast<QLabel*>(widget.layout()->itemAt(2)->widget()); }
    QPushButton* refreshButton() const { return widget.findChild<QPushButton*>(); }
    QWidget* controls() const { return angles().first()->parentWidget(); }
    const GestureRequest& last() const { return kb.requests.last(); }

    // Sends the daemon's reply to the latest request
    void reply(const QString& result, int value){
        emit kb.gestureSettingReceived(last().id, last().field, result, value);
    }

    // Opens the tab and answers its eight reads from the given settings
    void open(const int settings[8] = defaultSettings){
        widget.show();
        for(int i = 0; i < 8; i++){
            QCOMPARE(kb.requests.size(), i + 1);
            QCOMPARE(last().field, i);
            QCOMPARE(last().value, -1);
            reply("ok", settings[i]);
        }
        QCOMPARE(kb.requests.size(), 8);
    }

    int angleShown(int dir) const { return angles().at(dir)->currentData().toInt(); }
};

} // namespace

class TestGestureWidget : public QObject {
    Q_OBJECT

private slots:
    // The strict fake device records requests the daemon would reject
    void init(){ fakeKbViolations().clear(); }
    void cleanup(){
        QVERIFY2(fakeKbViolations().isEmpty(), qPrintable(fakeKbViolations().join("; ")));
    }

    void offersTenToEightyInStepsOfTen();
    void openingTheTabReadsAllEightSettingsInTurn();
    void showsCurrentAnglesAndEnableStates();
    void showsDisabledGestureAndOffStepAngle();
    void unreadableSettingIsShownUnavailable();
    void changingAnAngleWritesItAndShowsTheConfirmedValue();
    void controlsAreLockedWhileARequestIsPending();
    void failedWriteShowsTheDevicesActualValue();
    void togglingAGestureWritesItsEnableState();
    void staleOrMismatchedRepliesAreIgnored();
    void unsupportedDeviceStopsReading();
    void inactiveDeviceStopsReading();
    void sendFailureIsReported();
    void refreshReadsEverythingAgain();
    void reopeningWhileSavingDoesNotInterrupt();
    void controlsHaveAccessibleNames();
};

void TestGestureWidget::offersTenToEightyInStepsOfTen(){
    Tab tab;
    QCOMPARE(tab.angles().size(), 4);
    QCOMPARE(tab.enables().size(), 4);
    for(QComboBox* box : tab.angles()){
        // Eight angles, plus one slot used to show "Unavailable" or an off-step value
        QCOMPARE(box->count(), 9);
        for(int i = 0; i < 8; i++){
            QCOMPARE(box->itemData(i).toInt(), (i + 1) * 10);
            QCOMPARE(box->itemText(i), QString("%1°").arg((i + 1) * 10));
        }
    }
}

void TestGestureWidget::openingTheTabReadsAllEightSettingsInTurn(){
    Tab tab;
    tab.open();
    for(int i = 1; i < 8; i++)
        QVERIFY(tab.kb.requests[i].id > tab.kb.requests[i - 1].id);
    QCOMPARE(tab.status()->text(), QString());
    QVERIFY(tab.controls()->isEnabled());
    QVERIFY(tab.refreshButton()->isEnabled());
}

void TestGestureWidget::showsCurrentAnglesAndEnableStates(){
    Tab tab;
    tab.open();
    QCOMPARE(tab.angleShown(0), 40);
    QCOMPARE(tab.angleShown(1), 20);
    QCOMPARE(tab.angleShown(2), 20);
    QCOMPARE(tab.angleShown(3), 30);
    for(QCheckBox* box : tab.enables()){
        QVERIFY(box->isChecked());
        QVERIFY(box->isEnabled());
    }
}

void TestGestureWidget::showsDisabledGestureAndOffStepAngle(){
    Tab tab;
    const int settings[8] = {40, 1, 35, 0, 20, 1, 30, 0};
    tab.open(settings);
    QVERIFY(!tab.enables().at(1)->isChecked());
    QVERIFY(!tab.enables().at(3)->isChecked());
    QVERIFY(tab.enables().at(0)->isChecked());
    // A value the GUI doesn't offer is still shown as it is
    QCOMPARE(tab.angles().at(1)->currentText(), QString("35°"));
    QVERIFY(tab.angles().at(1)->isEnabled());
}

void TestGestureWidget::unreadableSettingIsShownUnavailable(){
    Tab tab;
    tab.widget.show();
    for(int i = 0; i < 8; i++){
        if(i == 2)
            tab.reply("read-failed", -1);
        else
            tab.reply("ok", defaultSettings[i]);
    }
    // Reading carries on after the failure and shows the later settings
    QCOMPARE(tab.kb.requests.size(), 8);
    QCOMPARE(tab.angleShown(3), 30);
    QVERIFY(tab.enables().at(3)->isChecked());
    QCOMPARE(tab.angles().at(1)->currentText(), QString("Unavailable"));
    QVERIFY(!tab.angles().at(1)->isEnabled());
    QVERIFY(tab.status()->text().contains("could not be read"));
    QVERIFY(tab.refreshButton()->isEnabled());
}

void TestGestureWidget::changingAnAngleWritesItAndShowsTheConfirmedValue(){
    Tab tab;
    tab.open();
    QComboBox* backward = tab.angles().at(1);
    const int index = backward->findData(60);
    backward->setCurrentIndex(index);
    emit backward->activated(index);
    QCOMPARE(tab.kb.requests.size(), 9);
    QCOMPARE(tab.last().field, 2);
    QCOMPARE(tab.last().value, 60);
    tab.reply("ok", 60);
    QCOMPARE(tab.angleShown(1), 60);
    QCOMPARE(tab.status()->text(), QString());
    // Nothing else was requested
    QCOMPARE(tab.kb.requests.size(), 9);
}

void TestGestureWidget::controlsAreLockedWhileARequestIsPending(){
    Tab tab;
    tab.open();
    tab.enables().at(0)->click();
    QVERIFY(!tab.controls()->isEnabled());
    QVERIFY(!tab.refreshButton()->isEnabled());
    QVERIFY(tab.status()->text().contains("Saving"));
    tab.reply("ok", 0);
    QVERIFY(tab.controls()->isEnabled());
    QVERIFY(tab.refreshButton()->isEnabled());
}

void TestGestureWidget::failedWriteShowsTheDevicesActualValue(){
    Tab tab;
    tab.open();
    QComboBox* right = tab.angles().at(3);
    const int index = right->findData(80);
    right->setCurrentIndex(index);
    emit right->activated(index);
    tab.reply("write-failed", 30);
    QCOMPARE(tab.angleShown(3), 30);
    QVERIFY(tab.status()->text().contains("Could not confirm"));
    QVERIFY(tab.controls()->isEnabled());
}

void TestGestureWidget::togglingAGestureWritesItsEnableState(){
    Tab tab;
    tab.open();
    QCheckBox* right = tab.enables().at(3);
    right->click();
    QCOMPARE(tab.last().field, 7);
    QCOMPARE(tab.last().value, 0);
    tab.reply("ok", 0);
    QVERIFY(!right->isChecked());

    right->click();
    QCOMPARE(tab.last().field, 7);
    QCOMPARE(tab.last().value, 1);
    tab.reply("ok", 1);
    QVERIFY(right->isChecked());
}

void TestGestureWidget::staleOrMismatchedRepliesAreIgnored(){
    Tab tab;
    tab.open();
    tab.enables().at(2)->click();
    const GestureRequest pending = tab.last();
    // An older request's reply, or one for another field, must not complete this one
    emit tab.kb.gestureSettingReceived(pending.id - 1, pending.field, "ok", 1);
    emit tab.kb.gestureSettingReceived(pending.id, pending.field + 1, "ok", 1);
    QVERIFY(!tab.controls()->isEnabled());
    tab.reply("ok", 0);
    QVERIFY(tab.controls()->isEnabled());
    QVERIFY(!tab.enables().at(2)->isChecked());
}

void TestGestureWidget::unsupportedDeviceStopsReading(){
    Tab tab;
    tab.widget.show();
    tab.reply("unsupported", -1);
    QCOMPARE(tab.kb.requests.size(), 1);
    QVERIFY(tab.status()->text().contains("unavailable for this device"));
    QVERIFY(tab.refreshButton()->isEnabled());
}

void TestGestureWidget::inactiveDeviceStopsReading(){
    Tab tab;
    tab.widget.show();
    tab.reply("ok", 40);
    tab.reply("inactive", -1);
    QCOMPARE(tab.kb.requests.size(), 2);
    QVERIFY(tab.status()->text().contains("inactive"));
}

void TestGestureWidget::sendFailureIsReported(){
    Tab tab;
    tab.kb.sendSucceeds = false;
    tab.widget.show();
    QCOMPARE(tab.kb.requests.size(), 1);
    QVERIFY(tab.status()->text().contains("Could not send"));
    QVERIFY(tab.controls()->isEnabled());
    QVERIFY(tab.refreshButton()->isEnabled());
    QCOMPARE(tab.angles().at(0)->currentText(), QString("Unavailable"));
}

void TestGestureWidget::refreshReadsEverythingAgain(){
    Tab tab;
    tab.open();
    tab.refreshButton()->click();
    for(int i = 0; i < 8; i++){
        QCOMPARE(tab.kb.requests.size(), 9 + i);
        QCOMPARE(tab.last().field, i);
        QCOMPARE(tab.last().value, -1);
        tab.reply("ok", i % 2 ? 0 : 70);
    }
    for(int dir = 0; dir < 4; dir++){
        QCOMPARE(tab.angleShown(dir), 70);
        QVERIFY(!tab.enables().at(dir)->isChecked());
    }
}

void TestGestureWidget::reopeningWhileSavingDoesNotInterrupt(){
    Tab tab;
    tab.open();
    tab.enables().at(1)->click();
    const int sent = tab.kb.requests.size();
    tab.widget.hide();
    tab.widget.show();
    QCOMPARE(tab.kb.requests.size(), sent);
    tab.reply("ok", 0);
    QVERIFY(!tab.enables().at(1)->isChecked());
}

void TestGestureWidget::controlsHaveAccessibleNames(){
    Tab tab;
    const QStringList names{"Forward", "Backward", "Left", "Right"};
    for(int i = 0; i < 4; i++){
        QCOMPARE(tab.angles().at(i)->accessibleName(), QString("%1 activation angle").arg(names[i]));
        QCOMPARE(tab.enables().at(i)->accessibleName(), QString("%1 gesture enabled").arg(names[i]));
    }
}

QTEST_MAIN(TestGestureWidget)
#include "test_gesturewidget.moc"
