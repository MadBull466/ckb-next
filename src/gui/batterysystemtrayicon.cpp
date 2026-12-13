#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include "batterysystemtrayicon.h"
#include "darkstarlights.h"
#include "kb.h"

void BatteryStatusTrayIcon::setBattery(uint battery, BatteryStatus charging){
    const int chglvl = getBatteryString(battery);
    const QString chglvlstr = BATTERY_VALUES[chglvl];
    const QString chgstatstr = BATTERY_STATUS_VALUES[charging];


    QString iconName = charging == BatteryStatus::BATT_STATUS_CHARGING ? QString("charging") : QString::number(chglvl);
    QIcon icon;
    if(tenths && charging != BatteryStatus::BATT_STATUS_CHARGING){
        const int filled = DarkstarLights::trayTenths(battery);
        iconName = QString("darkstar_%1").arg(filled * 10);
        icon = tenthsIcon(filled);
    } else {
        icon = QIcon(QString(":/img/ckb-next_battery_%1.png").arg(iconName));
    }
    setIcon(icon, QString("ckb-next_battery_%1").arg(iconName));

    const QString tooltip = QString("%1:").arg(name);
    const QString batlevelstr = batTrayLevel.arg(chglvlstr, QString::number(battery));
    const QString subtooltip = QString("%1, %2").arg(batlevelstr, chgstatstr);
    if(percentOnHover){
        // Hovering shows the percentage first; the device name and status follow
        const QString title = percentText(battery);
        setToolTip(icon, title, QString("%1, %2").arg(name, chgstatstr));
#ifdef USE_DBUS_MENU
        // Some panels show the item title instead of the tooltip
        setTitle(title);
#endif
    } else {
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

QIcon BatteryStatusTrayIcon::tenthsIcon(int filled){
    // Same shapes as ckb-next_battery_*.svg, drawn on their 512 x 512 grid
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(64.0 / 512, 64.0 / 512);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    QPainterPath outline;
    outline.addRect(12, 128, 418, 256);       // body
    outline.addRect(430, 208, 50, 96);        // terminal
    QPainterPath inside;
    inside.addRect(44, 160, 354, 192);
    painter.drawPath(outline.subtracted(inside));
    if(filled > 0)
        painter.drawRect(QRectF(60, 176, 322.0 * qMin(filled, 10) / 10, 160));
    painter.end();
    return QIcon(pixmap);
}

void BatteryStatusTrayIcon::notifyLowBattery(uint battery){
    const QString summary = tr("Mouse battery low");
    const QString text = tr("%1: %2% left. Charge it soon.").arg(name, QString::number(battery));
#ifdef USE_DBUS_MENU
    // The title is sent as the application name, and the Darkstar's is its battery percentage
    const QString previousTitle = title();
    setTitle(QStringLiteral("ckb-next"));
    showMessage(summary, text, QStringLiteral("battery-low"));
    setTitle(previousTitle);
#else
    showMessage(summary, text, QSystemTrayIcon::Warning);
#endif
}

QString BatteryStatusTrayIcon::percentText(uint battery){
    return tr("Battery %1%").arg(battery);
}

const QString BatteryStatusTrayIcon::BATTERY_VALUES[5] = {tr("Not connected"), tr("Critical"), tr("Low"), tr("Medium"), tr("High")};
const QString BatteryStatusTrayIcon::BATTERY_STATUS_VALUES[4] = {tr("N/A"), tr("Charging"), tr("Discharging"), tr("Fully Charged")};
const QString BatteryStatusTrayIcon::batTrayLevel = tr("Battery: %1 (%2%)");
const QString BatteryStatusTrayIcon::batTrayStatus = tr("Status: %1");
