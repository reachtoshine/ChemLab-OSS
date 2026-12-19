#pragma once

#include <QtGlobal>

inline void configureWindowUpdates()
{
#ifdef Q_OS_WIN
    // Qt 6.12 can stop scheduling frames when the display stops supplying
    // DXGI callbacks. Use Qt's timer for update requests, keeping D3D presentation.
    if (!qEnvironmentVariableIsSet("QT_D3D_NO_VBLANK_THREAD"))
        qputenv("QT_D3D_NO_VBLANK_THREAD", "1");
#endif
}
