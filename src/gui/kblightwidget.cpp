#include "animadddialog.h"
#include "ckbsettings.h"
#include "kblightwidget.h"
#include "ui_kblightwidget.h"
#include "mainwindow.h"
#include "keywidgetlayout.h"
#include "kbmode.h"
#include "kbperf.h"
#include "darkstarlights.h"
#include "flowlayout.h"
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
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
                                  "They come back on when the mouse is moved after resting for the cool-down. 0 = never.");
    const QString cooldownTip = tr("Seconds the mouse must rest before the lights turn back on after being active for the "
                                   "time set before. Moving it sooner keeps them off.");
    batteryTimeoutBox = newSecondsBox(tr("Seconds without mouse activity before the battery lights turn off. 0 = never."),
                                      &KbPerf::batteryTimeout);
    batteryOnLimitBox = newSecondsBox(onLimitTip, &KbPerf::batteryOnLimit);
    // Main lights: every other LED (and the DPI lights when they do not show the battery)
    lightsTimeoutBox = newSecondsBox(tr("Seconds without mouse activity before the mouse's lights turn off. 0 = never."),
                                     &KbPerf::lightsTimeout);
    lightsOnLimitBox = newSecondsBox(onLimitTip, &KbPerf::lightsOnLimit);
    batteryCooldownBox = newSecondsBox(cooldownTip, &KbPerf::batteryCooldown, DarkstarLights::MIN_COOLDOWN_S);
    lightsCooldownBox = newSecondsBox(cooldownTip, &KbPerf::lightsCooldown, DarkstarLights::MIN_COOLDOWN_S);

    ui->verticalLayout->addLayout(newSettingsRow({
        {tr("Turn the main lights off after being inactive for:"), lightsTimeoutBox},
        {tr("Turn the main lights off after being active for:"), lightsOnLimitBox},
        {tr("Cool-down before the main lights turn back on:"), lightsCooldownBox}}));
    ui->verticalLayout->addWidget(batteryBox);
    ui->verticalLayout->addLayout(newSettingsRow({
        {tr("Turn the battery lights off after being inactive for:"), batteryTimeoutBox},
        {tr("Turn the battery lights off after being active for:"), batteryOnLimitBox},
        {tr("Cool-down before the battery lights turn back on:"), batteryCooldownBox}}));

    // The mouse picture keeps this size (width from the Darkstar map's aspect ratio) and the
    // animations section its minimum height, so neither moves when the window is made taller:
    // the spare height goes below the settings. A long animation list scrolls instead.
    const int PICTURE_HEIGHT = 260;
    const KeyMap darkstarMap(KeyMap::DARKSTAR, KeyMap::US);
    keyWidget->setMinimumSize(PICTURE_HEIGHT * darkstarMap.width() / darkstarMap.height(), PICTURE_HEIGHT);
    for(int i = 0; i < ui->verticalLayout->count(); i++){
        if(KeyWidgetLayout* pictureLayout = dynamic_cast<KeyWidgetLayout*>(ui->verticalLayout->itemAt(i)->layout()))
            ui->verticalLayout->setStretchFactor(pictureLayout, 0);
    }
    ui->verticalLayout->setStretchFactor(ui->animWidget, 0);
    ui->verticalLayout->addStretch(1);
    // The "Animations" heading without its forced height, so the animations sit a little higher
    ui->label_2->setMinimumHeight(0);
    // The animations section is 5 lines tall: the list shows 5 animations and scrolls past
    // that. Only while an animation is selected does it grow, if that animation's settings
    // need more room.
    QListWidget* list = ui->animWidget->findChild<QListWidget*>("animList");
    QStackedWidget* pages = ui->animWidget->findChild<QStackedWidget*>("selectionStack");
    if(list && pages){
        const int VISIBLE_ANIMATIONS = 5;
        int rowHeight;
        {
            // Measure a row with a placeholder item, unseen by the animation widget
            const QSignalBlocker blockList(list), blockModel(list->model());
            list->addItem(QStringLiteral("X"));
            rowHeight = list->sizeHintForRow(0);
            delete list->takeItem(0);
        }
        const int listHeight = VISIBLE_ANIMATIONS * rowHeight + 2 * list->frameWidth();
        list->setFixedHeight(listHeight);
        list->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        ui->animWidget->layout()->setAlignment(list, Qt::AlignTop);
        const auto fitSection = [this, pages, listHeight](){
            const QWidget* page = pages->currentWidget();
            ui->animWidget->setFixedHeight(qMax(listHeight, page ? page->minimumSizeHint().height() : 0));
        };
        connect(pages, &QStackedWidget::currentChanged, this, fitSection);
        fitSection();
    }

    connect(batteryBox, &QCheckBox::clicked, this, [this](bool checked){
        if(KbPerf* perf = currentPerf())
            perf->batteryIndicator(checked);
        batteryTimeoutBox->setEnabled(checked);
        batteryOnLimitBox->setEnabled(checked);
        batteryCooldownBox->setEnabled(checked);
    });
    updateDarkstarControls();
}

QSpinBox* KbLightWidget::newSecondsBox(const QString& toolTip, void (KbPerf::*setter)(int), int minimum){
    QSpinBox* box = new QSpinBox(this);
    box->setRange(minimum, DarkstarLights::MAX_TIMEOUT_S);
    box->setSuffix(tr(" s"));
    if(minimum == 0)
        box->setSpecialValueText(tr("Never"));
    box->setToolTip(toolTip);
    connect(box, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, setter](int seconds){
        if(KbPerf* perf = currentPerf())
            (perf->*setter)(seconds);
    });
    return box;
}

QLayout* KbLightWidget::newSettingsRow(const QList<QPair<QString, QSpinBox*>>& settings){
    // Gap between the settings on a row, so they read as separate settings. A setting that
    // does not fit in the window moves onto the next line, keeping its label and box together.
    const int SETTING_GAP = 32;
    FlowLayout* row = new FlowLayout(SETTING_GAP, 6);
    for(const auto& setting : settings){
        QWidget* item = new QWidget(this);
        QHBoxLayout* itemLayout = new QHBoxLayout(item);
        itemLayout->setContentsMargins(0, 0, 0, 0);
        QLabel* label = new QLabel(setting.first, item);
        label->setBuddy(setting.second);
        itemLayout->addWidget(label);
        itemLayout->addWidget(setting.second);
        row->addWidget(item);
    }
    darkstarRows.append(row);
    return row;
}

void KbLightWidget::resizeEvent(QResizeEvent* event){
    QWidget::resizeEvent(event);
    if(darkstarRows.isEmpty())
        return;
    // The settings rows need more height when they wrap onto more lines. Raise the minimum
    // height to match, so the window cannot be made so short that the rows below push over
    // the colour, animation and brightness controls under the picture.
    const QMargins margins = layout()->contentsMargins();
    const int rowWidth = width() - margins.left() - margins.right();
    int minHeight = layout()->minimumSize().height();
    for(QLayout* row : darkstarRows)
        minHeight += row->heightForWidth(rowWidth) - row->minimumSize().height();
    if(minHeight != minimumHeight())
        setMinimumHeight(minHeight);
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
    const QSignalBlocker blockBatteryCooldown(batteryCooldownBox), blockLightsCooldown(lightsCooldownBox);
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
    batteryCooldownBox->setValue(perf ? perf->batteryCooldown() : DarkstarLights::DEFAULT_COOLDOWN_S);
    batteryCooldownBox->setEnabled(perf && perf->batteryIndicator());
    lightsCooldownBox->setEnabled(perf);
    lightsCooldownBox->setValue(perf ? perf->lightsCooldown() : DarkstarLights::DEFAULT_COOLDOWN_S);
}

void KbLightWidget::startAnimationPreview(){
    connect(light, &KbLight::frameDisplayed, keyWidget, &KeyWidget::displayColorMap);
}

void KbLightWidget::stopAnimationPreview(){
    disconnect(light, &KbLight::frameDisplayed, keyWidget, &KeyWidget::displayColorMap);
}
