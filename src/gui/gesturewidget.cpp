#include "gesturewidget.h"
#include "kb.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>

GestureWidget::GestureWidget(Kb* mouse, QWidget* parent) :
    QWidget(parent), device(mouse), controls(new QWidget(this)), status(new QLabel(this)),
    refreshButton(new QPushButton(tr("Refresh"), this))
{
    auto* layout = new QVBoxLayout(this);
    auto* description = new QLabel(tr("Activation angles and enable settings are stored on the mouse and apply to all profiles."), this);
    description->setWordWrap(true);
    layout->addWidget(description);
    layout->addWidget(controls, 0, Qt::AlignLeft);
    auto* grid = new QGridLayout(controls);
    grid->addWidget(new QLabel(tr("Direction"), controls), 0, 0);
    grid->addWidget(new QLabel(tr("Activation angle"), controls), 0, 1);
    grid->addWidget(new QLabel(tr("Enabled"), controls), 0, 2);

    const QString names[] = {tr("Forward"), tr("Backward"), tr("Left"), tr("Right")};
    for(int i = 0; i < static_cast<int>(directions.size()); ++i){
        auto* angle = new QComboBox(controls);
        auto* enabled = new QCheckBox(controls);
        directions[i] = {angle, enabled};
        angle->setAccessibleName(tr("%1 activation angle").arg(names[i]));
        enabled->setAccessibleName(tr("%1 gesture enabled").arg(names[i]));
        for(int degrees = 10; degrees <= 80; degrees += 10)
            angle->addItem(tr("%1°").arg(degrees), degrees);
        grid->addWidget(new QLabel(names[i], controls), i + 1, 0);
        grid->addWidget(angle, i + 1, 1);
        grid->addWidget(enabled, i + 1, 2);
        connect(angle, QOverload<int>::of(&QComboBox::activated), this, [this, i, angle](int index){
            const int value = angle->itemData(index).toInt();
            if(value >= 10 && value <= 80 && value % 10 == 0)
                requestSetting(2 * i, value);
        });
        connect(enabled, &QCheckBox::clicked, this, [this, i](bool checked){
            requestSetting(2 * i + 1, checked);
        });
        displaySetting(2 * i, -1);
        displaySetting(2 * i + 1, -1);
    }

    status->setWordWrap(true);
    layout->addWidget(status);
    layout->addWidget(refreshButton, 0, Qt::AlignLeft);
    layout->addStretch();
    connect(refreshButton, &QPushButton::clicked, this, &GestureWidget::refresh);
    connect(device, &Kb::gestureSettingReceived, this, &GestureWidget::receiveSetting);
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this]{
        failRequest(tr("No reply from the daemon. Check the mouse connection and daemon version, then refresh."));
    });
}

void GestureWidget::showEvent(QShowEvent* event){
    QWidget::showEvent(event);
    refresh();
}

void GestureWidget::refresh(){
    if(pendingField >= 0)
        return;
    refreshing = true;
    readFailed = false;
    for(int field = 0; field < 2 * static_cast<int>(directions.size()); ++field)
        displaySetting(field, -1);
    status->setText(tr("Reading gesture settings…"));
    requestSetting(0);
}

void GestureWidget::requestSetting(int field, int value){
    pendingField = field;
    controls->setEnabled(false);
    refreshButton->setEnabled(false);
    if(value >= 0)
        status->setText(tr("Saving gesture setting…"));
    if(!device->requestGestureSetting(++requestId, field, value)){
        failRequest(tr("Could not send the gesture request. Check the mouse connection, then refresh."));
        return;
    }
    // A Bragi write and its readback can each take several transport retries.
    timeout.start(25000);
}

void GestureWidget::receiveSetting(uint id, int field, const QString& result, int value){
    if(id != requestId || field != pendingField)
        return;
    displaySetting(field, value);
    if(result == "unsupported" || result == "inactive"){
        finishRequest(result == "unsupported" ? tr("Gesture configuration is unavailable for this device.")
                                               : tr("The mouse is inactive. Reconnect the mouse, then refresh."));
        return;
    }
    if(refreshing){
        readFailed |= result != "ok" || value < 0;
        if(field + 1 < 2 * static_cast<int>(directions.size())){
            requestSetting(field + 1);
            return;
        }
        finishRequest(readFailed ? tr("Some gesture settings could not be read. Refresh to try again.") : QString());
    } else {
        finishRequest(result == "ok" ? QString() : tr("Could not confirm the gesture change. Refresh to read the current setting."));
    }
}

void GestureWidget::displaySetting(int field, int value){
    const Direction& direction = directions[field / 2];
    if(field % 2 == 0){
        auto* angle = direction.angle;
        const QSignalBlocker blocker(angle);
        // The final item displays an unavailable or off-step firmware value.
        if(angle->count() > 8)
            angle->removeItem(8);
        int index = angle->findData(value);
        if(index < 0){
            index = angle->count();
            angle->addItem(value < 0 ? tr("Unavailable") : tr("%1°").arg(value));
        }
        angle->setCurrentIndex(index);
        angle->setEnabled(value >= 0);
    } else {
        auto* enabled = direction.enabled;
        const QSignalBlocker blocker(enabled);
        enabled->setChecked(value == 1);
        enabled->setText(value < 0 ? tr("Unavailable") : QString());
        enabled->setEnabled(value == 0 || value == 1);
    }
}

void GestureWidget::finishRequest(const QString& message){
    timeout.stop();
    pendingField = -1;
    refreshing = false;
    controls->setEnabled(true);
    refreshButton->setEnabled(true);
    status->setText(message);
}

void GestureWidget::failRequest(const QString& message){
    if(pendingField >= 0)
        displaySetting(pendingField, -1);
    finishRequest(message);
}
