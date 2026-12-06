#ifndef KBLIGHTWIDGET_H
#define KBLIGHTWIDGET_H

#include <QWidget>
#include <QColor>
#include <QFile>
#include <QResizeEvent>
#include "kblight.h"
#include "keywidget.h"

class QCheckBox;
class QHBoxLayout;
class QSpinBox;
class KbPerf;

namespace Ui {
class KbLightWidget;
}

class KbLightWidget : public QWidget
{
    Q_OBJECT

public:
    explicit KbLightWidget(QWidget *parent = nullptr);
    ~KbLightWidget();

    void setLight(KbLight* newLight);
    void setMonochrome();
    void setLegacyM95();
    // Darkstar: main-lights timeout and in-use limit, and battery level on the DPI lights
    // (switch, timeout and in-use limit)
    void setDarkStar();

private slots:
    void updateLight();
    void newSelection(const QStringList& selection);
    void changeColor(const QColor& newColor);
    void changeAnim(KbAnim* newAnim);
    void changeAnimKeys(const QStringList& keys);

    void on_brightnessBox_activated(int index);
    void on_animButton_clicked();

    void on_bgButton_clicked();

    void on_showAnimBox_clicked(bool checked);

    void toggleSidelight(); //strafe
    void toggleM95Light();

    void stateChange(Qt::ApplicationState state);

private:
    KbLight* light;
    QStringList currentSelection;

    Ui::KbLightWidget *ui;
    KeyWidget* keyWidget;

    void startAnimationPreview();
    void stopAnimationPreview();

    // Darkstar light settings (created by setDarkStar, owned by this widget)
    QCheckBox* batteryBox = nullptr;
    QSpinBox* batteryTimeoutBox = nullptr;
    QSpinBox* lightsTimeoutBox = nullptr;
    QSpinBox* batteryOnLimitBox = nullptr;
    QSpinBox* lightsOnLimitBox = nullptr;
    // Darkstar: a seconds box (0 = never) that saves its value with the given KbPerf setter
    QSpinBox* newSecondsBox(const QString& toolTip, void (KbPerf::*setter)(int));
    // Darkstar: a row with two labelled settings, kept apart so they read as separate
    QHBoxLayout* newSettingsRow(const QString& firstLabel, QSpinBox* firstBox,
                                const QString& secondLabel, QSpinBox* secondBox);
    KbPerf* currentPerf() const;
    void updateDarkstarControls();
};

#endif // KBLIGHTWIDGET_H
