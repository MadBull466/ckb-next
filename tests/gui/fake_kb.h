#ifndef FAKE_KB_H
#define FAKE_KB_H

// Stand-in for the real Kb device class, providing only what GestureWidget uses.
// Defining KB_H makes gesturewidget.cpp's #include "kb.h" a no-op, so the widget
// is compiled against this class instead.
//
// Fidelity
//   Models:      Kb::requestGestureSetting() (records each request and returns whether it
//                was sent; sendSucceeds = false models a closed or failing cmd FIFO) and the
//                Kb::gestureSettingReceived() signal, which the test emits to play the
//                daemon's reply.
//   Source:      src/gui/kb.cpp (requestGestureSetting, readNotify) and the request / reply
//                format in src/daemon/darkstar-gestures.md.
//   Not modelled: the cmd FIFO bytes, the notify node, the daemon itself, timing.
//   Strict:      a request the daemon would answer "invalid" or ignore (field outside 0..7,
//                an angle that is not 10..80 in steps of 10, an enable value other than 0/1,
//                a read value other than -1, a request id that does not increase) is recorded
//                in fakeKbViolations(); each test's cleanup() fails on any.
//   Confidence:  high for the widget's side of the contract.

#define KB_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct GestureRequest {
    uint id;
    int field;
    int value;      // -1 for a read
};

inline QStringList& fakeKbViolations(){
    static QStringList violations;
    return violations;
}

class Kb : public QObject {
    Q_OBJECT

public:
    // Records the request instead of writing to the daemon
    bool requestGestureSetting(uint requestId, int field, int value){
        if(field < 0 || field > 7)
            fakeKbViolations() << QString("field %1 out of range").arg(field);
        else if(value != -1){
            const bool angle = field % 2 == 0;
            const bool ok = angle ? (value >= 10 && value <= 80 && value % 10 == 0) : (value == 0 || value == 1);
            if(!ok)
                fakeKbViolations() << QString("invalid value %1 for field %2").arg(value).arg(field);
        }
        if(value < -1)
            fakeKbViolations() << QString("read with value %1 instead of -1").arg(value);
        if(!requests.isEmpty() && requestId <= requests.last().id)
            fakeKbViolations() << QString("request id %1 does not increase").arg(requestId);
        requests.append({requestId, field, value});
        return sendSucceeds;
    }

    QVector<GestureRequest> requests;
    bool sendSucceeds = true;

signals:
    void gestureSettingReceived(uint requestId, int field, const QString& status, int value);
};

#endif
