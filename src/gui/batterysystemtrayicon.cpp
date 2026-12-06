#include <QIcon>
#include "batterysystemtrayicon.h"
#include "kb.h"

void BatteryStatusTrayIcon::setBattery(uint battery, BatteryStatus charging){
    const int chglvl = getBatteryString(battery);
    const QString chglvlstr = BATTERY_VALUES[chglvl];
    const QString chgstatstr = BATTERY_STATUS_VALUES[charging];


    QString iconName = charging == BatteryStatus::BATT_STATUS_CHARGING ? QString("charging") : QString::number(chglvl);
    QIcon icon = QIcon(QString(":/img/ckb-next_battery_%1.png").arg(iconName));
    setIcon(icon, QString("ckb-next_battery_%1").arg(iconName));

    const QString batlevelstr = batTrayLevel.arg(chglvlstr, QString::number(battery));
    if(percentOnHover){
        // Hovering shows the percentage first; the device name and status follow
        const QString title = percentText(battery);
        setToolTip(icon, title, QString("%1, %2").arg(name, chgstatstr));
#ifdef USE_DBUS_MENU
        // Some panels show the item title instead of the tooltip
        setTitle(title);
#endif
    } else {
        const QString tooltip = QString("%1:").arg(name);
        const QString subtooltip = QString("%1, %2").arg(batlevelstr, chgstatstr);
        setToolTip(icon, tooltip, subtooltip);
    }

    batLevel->setText(batlevelstr);
    batStatus->setText(batTrayStatus.arg(chgstatstr));
}

void BatteryStatusTrayIcon::showPercentOnHover(bool enable){
    percentOnHover = enable;
#ifdef USE_DBUS_MENU
    // Until the first reading arrives
    if(enable)
        setTitle(tr("Battery: waiting for a reading"));
#endif
}

QString BatteryStatusTrayIcon::percentText(uint battery){
    return tr("Battery %1%").arg(battery);
}

const QString BatteryStatusTrayIcon::BATTERY_VALUES[5] = {tr("Not connected"), tr("Critical"), tr("Low"), tr("Medium"), tr("High")};
const QString BatteryStatusTrayIcon::BATTERY_STATUS_VALUES[4] = {tr("N/A"), tr("Charging"), tr("Discharging"), tr("Fully Charged")};
const QString BatteryStatusTrayIcon::batTrayLevel = tr("Battery: %1 (%2%)");
const QString BatteryStatusTrayIcon::batTrayStatus = tr("Status: %1");
