#ifndef KBLIGHTWIDGET_H
#define KBLIGHTWIDGET_H

#include <QWidget>
#include <QColor>
#include <QFile>
#include <QResizeEvent>
#include "kblight.h"
#include "keywidget.h"

class QCheckBox;
class QLayout;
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

protected:
    void resizeEvent(QResizeEvent* event) override;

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
    QSpinBox* batteryCooldownBox = nullptr;
    QSpinBox* lightsCooldownBox = nullptr;
    // Darkstar: a seconds box that saves its value with the given KbPerf setter. With a
    // minimum of 0, 0 shows as "Never".
    QSpinBox* newSecondsBox(const QString& toolTip, void (KbPerf::*setter)(int), int minimum = 0);
    // Darkstar: a row of labelled settings, kept apart so they read as separate
    QLayout* newSettingsRow(const QList<QPair<QString, QSpinBox*>>& settings);
    // Darkstar: the rows made by newSettingsRow, which wrap in a narrow window
    QList<QLayout*> darkstarRows;
    KbPerf* currentPerf() const;
    void updateDarkstarControls();
};

#endif // KBLIGHTWIDGET_H
