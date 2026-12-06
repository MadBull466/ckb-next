#include "animadddialog.h"
#include "ckbsettings.h"
#include "kblightwidget.h"
#include "ui_kblightwidget.h"
#include "mainwindow.h"
#include "keywidgetlayout.h"
#include "kbmode.h"
#include "kbperf.h"
#include "darkstarlights.h"
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

KbLightWidget::KbLightWidget(QWidget *parent) :
    QWidget(parent), light(nullptr),
    ui(new Ui::KbLightWidget), keyWidget(new KeyWidget(this))
{
    ui->setupUi(this);
    if(AnimScript::count() == 0)
        ui->animButton->setEnabled(false);

    connect(ui->bgButton, SIGNAL(colorChanged(QColor)), this, SLOT(changeColor(QColor)));
    connect(keyWidget, SIGNAL(selectionChanged(QStringList)), this, SLOT(newSelection(QStringList)));
    connect(keyWidget, SIGNAL(sidelightToggled()), this, SLOT(toggleSidelight())); // click on a toggle button, like sidelight
    connect(ui->animWidget, SIGNAL(animChanged(KbAnim*)), this, SLOT(changeAnim(KbAnim*)));
    connect(ui->animWidget, SIGNAL(didUpdateSelection(QStringList)), this, SLOT(changeAnimKeys(QStringList)));
    connect(keyWidget, SIGNAL(M95LightToggled()), this, SLOT(toggleM95Light()));
    connect(qApp, SIGNAL(applicationStateChanged(Qt::ApplicationState)), this, SLOT(stateChange(Qt::ApplicationState)));

    // Restore "show animated" setting
    ui->showAnimBox->setChecked(!CkbSettings::get("UI/Light/ShowBaseOnly").toBool());

    // Make a new KeyWidgetLayout that preserves the aspect ratio and add it
    KeyWidgetLayout* l = new KeyWidgetLayout();
    l->addWidget(keyWidget);
    ui->verticalLayout->removeWidget(ui->controlWidget);
    l->addWidget(ui->controlWidget);

    keyWidget->setFocusPolicy(Qt::ClickFocus);
    ui->verticalLayout->insertLayout(2, l);
    ui->verticalLayout->setStretchFactor(l, 2);
    ui->verticalLayout->setStretchFactor(ui->animWidget, 1);
}

KbLightWidget::~KbLightWidget(){
    delete ui;
}

void KbLightWidget::setLight(KbLight* newLight){
    keyWidget->clearSelection();
    keyWidget->clearAnimation();
    ui->animWidget->clearSelection();
    if(light == newLight)
        return;
    if(light){
        disconnect(light, SIGNAL(updated()), this, SLOT(updateLight()));
        // Disabled animated colors for previous light
        on_showAnimBox_clicked(false);
    }
    connect(newLight, SIGNAL(updated()), this, SLOT(updateLight()));
    light = newLight;
    updateLight();
    keyWidget->setAnimation(QStringList());
    ui->animWidget->setLight(newLight);
    if(ui->showAnimBox->isChecked())
        on_showAnimBox_clicked(true);
    updateDarkstarControls();
}

void KbLightWidget::setMonochrome(){
    keyWidget->monochrome(true);
}

void KbLightWidget::on_showAnimBox_clicked(bool checked){
    // FIXME: set globally if there's more than one KbLightWidget active
    // Connect/disconnect animation slot
    if(checked){
        if(light)
            startAnimationPreview();
    } else {
        if(light)
            stopAnimationPreview();
        keyWidget->displayColorMap(ColorMap(), QSet<QString>(), std::numeric_limits<quint64>::max());
    }
    CkbSettings::set("UI/Light/ShowBaseOnly", !checked);
}

void KbLightWidget::updateLight(){
    keyWidget->map(light->map());
    keyWidget->colorMap(light->colorMap());
    ui->brightnessBox->setCurrentIndex(light->dimming());
}

void KbLightWidget::newSelection(const QStringList& selection){
    if(light == nullptr)
        return;
    // Determine selected color (invalid color if no selection or if they're not all the same)
    QColor selectedColor;
    const QColorMap& colorMap = light->colorMap();
    foreach(const QString& key, selection){
        QColor color = colorMap.value(key);
        if(!selectedColor.isValid())
            selectedColor = color;
        else if(color != selectedColor){
            selectedColor = QColor();
            break;
        }
    }

    currentSelection = selection;
    ui->animWidget->setSelectedKeys(selection);
    ui->bgButton->color(selectedColor);
    int count = selection.count();
    if(count == 0){
        ui->selLabel->setText(tr("Click to select"));
    } else if(count == 1) {
        // This is done this way to aid translation
        if(!light->map().isKeyboard() || light->map().model() == KeyMap::K55 || light->map().model() == KeyMap::K55PRO)
            ui->selLabel->setText(tr("1 zone selected"));
        else
            ui->selLabel->setText(tr("1 key selected"));
    } else {
        if(!light->map().isKeyboard() || light->map().model() == KeyMap::K55 || light->map().model() == KeyMap::K55PRO)
            ui->selLabel->setText(tr("%1 zones selected").arg(count));
        else
            ui->selLabel->setText(tr("%1 keys selected").arg(count));
    }
}

void KbLightWidget::changeColor(const QColor& newColor){
    if(light){
        foreach(QString key, currentSelection)
            light->color(key, newColor);
        keyWidget->colorMap(light->colorMap());
    }
}

void KbLightWidget::toggleSidelight(){
    if(light){
        if (light->colorMap()["lsidel"] == 0xFF000000){
                light->color("lsidel",QRgb(0xFFFFFFFF));
                light->color("rsidel",QRgb(0xFFFFFFFF));
        } else {
                light->color("lsidel", QRgb(0xFF000000));
                light->color("rsidel", QRgb(0xFF000000));
        }
        keyWidget->colorMap(light->colorMap());
    }
}

// TODO: Merge with above
void KbLightWidget::toggleM95Light(){
    if(light){
        if (light->colorMap()["back"] == 0xFF000000)
            light->color("back",QRgb(0xFFFFFFFF));
        else
            light->color("back", QRgb(0xFF000000));
        keyWidget->colorMap(light->colorMap());
    }
}
void KbLightWidget::changeAnim(KbAnim *newAnim){
    if(newAnim)
        keyWidget->setSelection(newAnim->keys());
    else
        keyWidget->clearSelection();
    keyWidget->setAnimationToSelection();
}

void KbLightWidget::changeAnimKeys(const QStringList& keys){
    keyWidget->setAnimation(keys);
}

void KbLightWidget::stateChange(Qt::ApplicationState state){
    if(!CkbSettings::get("Program/DisablePreviewOnFocusLoss", true).toBool())
        return;
    if (state == Qt::ApplicationActive) {
        if(light && ui->showAnimBox->isChecked())
            startAnimationPreview();
    } else {
        if(light)
            stopAnimationPreview();
        keyWidget->displayColorMap(ColorMap(), QSet<QString>(), std::numeric_limits<quint64>::max());
    }
}

void KbLightWidget::on_brightnessBox_activated(int index){
    if(light)
        light->dimming(index);
}

void KbLightWidget::on_bgButton_clicked(){
    if(currentSelection.isEmpty())
        keyWidget->selectAll();
}

void KbLightWidget::on_animButton_clicked(){
    if(AnimScript::count() == 0)
        return;
    if(currentSelection.isEmpty())
        keyWidget->selectAll();
    AnimAddDialog dialog(this, light, currentSelection);
    dialog.exec();
    if(dialog.result() != QDialog::Accepted)
        return;
    const AnimScript* script = dialog.chosenScript();
    int presetId = dialog.chosenPreset();
    QString animName = script->presets()[presetId];
    // If the preset is named "Default", then just use the script name
    if(!animName.compare("Default", Qt::CaseInsensitive))
        animName = script->name();
    else if(animName.compare(script->name(), Qt::CaseInsensitive)){
        // Append the animation script name otherwise, and only if preset and script name are not identical
        animName.append(" (");
        animName.append(script->name());
        animName.append(")");
    }
    ui->animWidget->addAnim(script, currentSelection, animName, script->preset(presetId));
    light->restartAnimation();
}

void KbLightWidget::setLegacyM95(){
    ui->animButton->setEnabled(false);
    ui->bgButton->setEnabled(false);
}

void KbLightWidget::setDarkStar(){
    if(batteryBox)
        return;
    // Battery level on the three DPI lights. When it is off, those lights are coloured here
    // like any other zone.
    batteryBox = new QCheckBox(tr("Show battery level on DPI lights"), this);
    batteryBox->setToolTip(tr("3 green: 66 % or more, 2 blue: 33 % to 65 %, 1 red: below 33 %."));

    // Gap between the two settings on a row, so they read as separate settings
    const int SETTING_GAP = 32;

    QLabel* timeoutLabel = new QLabel(tr("Turn the battery lights off after being inactive for:"), this);
    batteryTimeoutBox = new QSpinBox(this);
    batteryTimeoutBox->setRange(0, DarkstarLights::MAX_TIMEOUT_S);
    batteryTimeoutBox->setSuffix(tr(" s"));
    batteryTimeoutBox->setSpecialValueText(tr("Never"));
    batteryTimeoutBox->setToolTip(tr("Seconds without mouse activity before the battery lights turn off. 0 = never."));
    timeoutLabel->setBuddy(batteryTimeoutBox);

    QLabel* batteryOnLimitLabel = new QLabel(tr("Turn the battery lights off after being active for:"), this);
    batteryOnLimitBox = newOnLimitBox();
    batteryOnLimitLabel->setBuddy(batteryOnLimitBox);

    QHBoxLayout* timeoutRow = new QHBoxLayout();
    timeoutRow->addWidget(timeoutLabel);
    timeoutRow->addWidget(batteryTimeoutBox);
    timeoutRow->addSpacing(SETTING_GAP);
    timeoutRow->addWidget(batteryOnLimitLabel);
    timeoutRow->addWidget(batteryOnLimitBox);
    timeoutRow->addStretch();

    // Main lights: every other LED (and the DPI lights when they do not show the battery)
    QLabel* lightsTimeoutLabel = new QLabel(tr("Turn the main lights off after being inactive for:"), this);
    lightsTimeoutBox = new QSpinBox(this);
    lightsTimeoutBox->setRange(0, DarkstarLights::MAX_TIMEOUT_S);
    lightsTimeoutBox->setSuffix(tr(" s"));
    lightsTimeoutBox->setSpecialValueText(tr("Never"));
    lightsTimeoutBox->setToolTip(tr("Seconds without mouse activity before the mouse's lights turn off. 0 = never."));
    lightsTimeoutLabel->setBuddy(lightsTimeoutBox);
    QLabel* lightsOnLimitLabel = new QLabel(tr("Turn the main lights off after being active for:"), this);
    lightsOnLimitBox = newOnLimitBox();
    lightsOnLimitLabel->setBuddy(lightsOnLimitBox);
    QHBoxLayout* lightsTimeoutRow = new QHBoxLayout();
    lightsTimeoutRow->addWidget(lightsTimeoutLabel);
    lightsTimeoutRow->addWidget(lightsTimeoutBox);
    lightsTimeoutRow->addSpacing(SETTING_GAP);
    lightsTimeoutRow->addWidget(lightsOnLimitLabel);
    lightsTimeoutRow->addWidget(lightsOnLimitBox);
    lightsTimeoutRow->addStretch();

    ui->verticalLayout->addLayout(lightsTimeoutRow);
    ui->verticalLayout->addWidget(batteryBox);
    ui->verticalLayout->addLayout(timeoutRow);

    connect(batteryBox, &QCheckBox::clicked, this, [this](bool checked){
        if(KbPerf* perf = currentPerf())
            perf->batteryIndicator(checked);
        batteryTimeoutBox->setEnabled(checked);
        batteryOnLimitBox->setEnabled(checked);
    });
    connect(batteryTimeoutBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int seconds){
        if(KbPerf* perf = currentPerf())
            perf->batteryTimeout(seconds);
    });
    connect(lightsTimeoutBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int seconds){
        if(KbPerf* perf = currentPerf())
            perf->lightsTimeout(seconds);
    });
    connect(batteryOnLimitBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int seconds){
        if(KbPerf* perf = currentPerf())
            perf->batteryOnLimit(seconds);
    });
    connect(lightsOnLimitBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int seconds){
        if(KbPerf* perf = currentPerf())
            perf->lightsOnLimit(seconds);
    });
    updateDarkstarControls();
}

QSpinBox* KbLightWidget::newOnLimitBox(){
    QSpinBox* box = new QSpinBox(this);
    box->setRange(0, DarkstarLights::MAX_TIMEOUT_S);
    box->setSuffix(tr(" s"));
    box->setSpecialValueText(tr("Never"));
    box->setToolTip(tr("Seconds of mouse activity before the lights turn off, even while the mouse is still in use. "
                       "They come back on when the mouse is moved after a pause of a few seconds. 0 = never."));
    return box;
}

KbPerf* KbLightWidget::currentPerf() const {
    // A KbLight belongs to a mode, which also owns the performance settings
    KbMode* mode = light ? qobject_cast<KbMode*>(light->parent()) : nullptr;
    return mode ? mode->perf() : nullptr;
}

void KbLightWidget::updateDarkstarControls(){
    if(!batteryBox)
        return;
    KbPerf* perf = currentPerf();
    const QSignalBlocker blockBox(batteryBox), blockTimeout(batteryTimeoutBox), blockLights(lightsTimeoutBox);
    const QSignalBlocker blockBatteryOn(batteryOnLimitBox), blockLightsOn(lightsOnLimitBox);
    batteryBox->setEnabled(perf);
    batteryBox->setChecked(perf && perf->batteryIndicator());
    batteryTimeoutBox->setValue(perf ? perf->batteryTimeout() : DarkstarLights::DEFAULT_BATTERY_TIMEOUT_S);
    batteryTimeoutBox->setEnabled(perf && perf->batteryIndicator());
    lightsTimeoutBox->setEnabled(perf);
    lightsTimeoutBox->setValue(perf ? perf->lightsTimeout() : DarkstarLights::DEFAULT_LIGHTS_TIMEOUT_S);
    batteryOnLimitBox->setValue(perf ? perf->batteryOnLimit() : DarkstarLights::DEFAULT_BATTERY_ON_LIMIT_S);
    batteryOnLimitBox->setEnabled(perf && perf->batteryIndicator());
    lightsOnLimitBox->setEnabled(perf);
    lightsOnLimitBox->setValue(perf ? perf->lightsOnLimit() : DarkstarLights::DEFAULT_LIGHTS_ON_LIMIT_S);
}

void KbLightWidget::startAnimationPreview(){
    connect(light, &KbLight::frameDisplayed, keyWidget, &KeyWidget::displayColorMap);
}

void KbLightWidget::stopAnimationPreview(){
    disconnect(light, &KbLight::frameDisplayed, keyWidget, &KeyWidget::displayColorMap);
}
