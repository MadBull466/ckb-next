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

    const QString onLimitTip = tr("Seconds of mouse activity before the lights turn off, even while the mouse is still in use. "
                                  "They come back on when the mouse is moved after a pause of a few seconds. 0 = never.");
    batteryTimeoutBox = newSecondsBox(tr("Seconds without mouse activity before the battery lights turn off. 0 = never."),
                                      &KbPerf::batteryTimeout);
    batteryOnLimitBox = newSecondsBox(onLimitTip, &KbPerf::batteryOnLimit);
    // Main lights: every other LED (and the DPI lights when they do not show the battery)
    lightsTimeoutBox = newSecondsBox(tr("Seconds without mouse activity before the mouse's lights turn off. 0 = never."),
                                     &KbPerf::lightsTimeout);
    lightsOnLimitBox = newSecondsBox(onLimitTip, &KbPerf::lightsOnLimit);

    ui->verticalLayout->addLayout(newSettingsRow(tr("Turn the main lights off after being inactive for:"), lightsTimeoutBox,
                                                 tr("Turn the main lights off after being active for:"), lightsOnLimitBox));
    ui->verticalLayout->addWidget(batteryBox);
    ui->verticalLayout->addLayout(newSettingsRow(tr("Turn the battery lights off after being inactive for:"), batteryTimeoutBox,
                                                 tr("Turn the battery lights off after being active for:"), batteryOnLimitBox));

    connect(batteryBox, &QCheckBox::clicked, this, [this](bool checked){
        if(KbPerf* perf = currentPerf())
            perf->batteryIndicator(checked);
        batteryTimeoutBox->setEnabled(checked);
        batteryOnLimitBox->setEnabled(checked);
    });
    updateDarkstarControls();
}

QSpinBox* KbLightWidget::newSecondsBox(const QString& toolTip, void (KbPerf::*setter)(int)){
    QSpinBox* box = new QSpinBox(this);
    box->setRange(0, DarkstarLights::MAX_TIMEOUT_S);
    box->setSuffix(tr(" s"));
    box->setSpecialValueText(tr("Never"));
    box->setToolTip(toolTip);
    connect(box, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, setter](int seconds){
        if(KbPerf* perf = currentPerf())
            (perf->*setter)(seconds);
    });
    return box;
}

QHBoxLayout* KbLightWidget::newSettingsRow(const QString& firstLabel, QSpinBox* firstBox,
                                           const QString& secondLabel, QSpinBox* secondBox){
    // Gap between the two settings on a row, so they read as separate settings
    const int SETTING_GAP = 32;
    QHBoxLayout* row = new QHBoxLayout();
    QLabel* label = new QLabel(firstLabel, this);
    label->setBuddy(firstBox);
    row->addWidget(label);
    row->addWidget(firstBox);
    row->addSpacing(SETTING_GAP);
    label = new QLabel(secondLabel, this);
    label->setBuddy(secondBox);
    row->addWidget(label);
    row->addWidget(secondBox);
    row->addStretch();
    return row;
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
