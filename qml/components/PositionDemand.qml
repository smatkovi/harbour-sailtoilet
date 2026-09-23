import QtQuick 2.0
import harbour.sailtoilet 1.0

// Holds PositionService demand for one page while `active` is true.
// Evaluated both on completion and on every change, because the initial page
// may already be Active before its handlers are connected.
//
// The only place in qml/ allowed to call PositionService.acquire()/release()
// (a gate enforces this). `_held` keeps acquire and release balanced.
// Imports no Sailfish.Silica so a host test can drive it. Renders nothing.
Item {
    property string who
    property bool active: false
    property bool _held: false

    visible: false
    width: 0
    height: 0

    onActiveChanged: _sync()
    Component.onCompleted: _sync()          // status may already be Active for the initial page
    Component.onDestruction: if (_held) PositionService.release(who)

    function _sync() {
        if (active && !_held) {
            PositionService.acquire(who)
            _held = true
        } else if (!active && _held) {
            PositionService.release(who)
            _held = false
        }
    }
}
