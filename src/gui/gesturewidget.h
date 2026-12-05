#ifndef GESTUREWIDGET_H
#define GESTUREWIDGET_H

#include <QTimer>
#include <QWidget>
#include <array>

class Kb;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;

class GestureWidget : public QWidget
{
    Q_OBJECT

public:
    explicit GestureWidget(Kb* device, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* event) override;

private:
    void refresh();
    void requestSetting(int field, int value = -1);
    void receiveSetting(uint id, int field, const QString& result, int value);
    void displaySetting(int field, int value);
    void finishRequest(const QString& message);
    void failRequest(const QString& message);

    struct Direction {
        QComboBox* angle;
        QCheckBox* enabled;
    };

    Kb* device;
    QWidget* controls;
    QLabel* status;
    QPushButton* refreshButton;
    std::array<Direction, 4> directions;
    QTimer timeout;
    uint requestId = 0;
    int pendingField = -1;
    bool refreshing = false;
    bool readFailed = false;
};

#endif
