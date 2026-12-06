// Link-time stand-ins for the parts of the GUI that keyaction.cpp calls when a key
// action is triggered. The tests only use KeyAction's static helpers, so none of
// these are expected to run; each one aborts the test if it does.
//
// Fidelity: models nothing; strict by construction (any call ends the test with qFatal).
// Source: the undefined references of keyaction.cpp when built without USE_XCB.

#include "kb.h"
#include "kbanim.h"
#include "kbbind.h"
#include "kblight.h"
#include "kbperf.h"

void Kb::setCurrentMode(KbMode*) { qFatal("unexpected call to Kb::setCurrentMode"); }
void KbAnim::stop() { qFatal("unexpected call to KbAnim::stop"); }
void KbAnim::trigger(quint64, bool) { qFatal("unexpected call to KbAnim::trigger"); }
KbPerf* KbBind::perf() { qFatal("unexpected call to KbBind::perf"); return nullptr; }
KbLight* KbBind::light() { qFatal("unexpected call to KbBind::light"); return nullptr; }
void KbPerf::baseDpiIdx(int) { qFatal("unexpected call to KbPerf::baseDpiIdx"); }
void KbPerf::dpiUp() { qFatal("unexpected call to KbPerf::dpiUp"); }
void KbPerf::dpiDown() { qFatal("unexpected call to KbPerf::dpiDown"); }
void KbPerf::dpiCycleUp() { qFatal("unexpected call to KbPerf::dpiCycleUp"); }
void KbPerf::dpiCycleDown() { qFatal("unexpected call to KbPerf::dpiCycleDown"); }
quint64 KbPerf::pushDpi(const QPoint&, bool) { qFatal("unexpected call to KbPerf::pushDpi"); return 0; }
void KbPerf::popDpi(quint64) { qFatal("unexpected call to KbPerf::popDpi"); }
void KbLight::dimming(int, bool) { qFatal("unexpected call to KbLight::dimming"); }
