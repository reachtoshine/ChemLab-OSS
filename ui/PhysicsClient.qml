import QtQuick

QtObject {
    id: client
    required property var worker
    readonly property bool busy: worker.busy
    readonly property string errorText: worker.errorText
    property var result: ({})
    property var queued: null
    property bool accepting: false
    signal changed()

    function request(payload) {
        if (busy) {
            accepting = false
            queued = payload
            worker.cancel()
        } else {
            queued = null
            accepting = true
            worker.physics(payload)
        }
    }
    function cancel() {
        queued = null
        accepting = false
        worker.cancel()
    }
    property Connections events: Connections {
        target: client.worker
        function onStateChanged() {
            if (!client.busy && client.queued)
                Qt.callLater(function() {
                    if (!client.busy && client.queued) client.request(client.queued)
                })
        }
        function onResultChanged() {
            if (!client.accepting || client.busy || !Object.keys(client.worker.physicsResult).length) return
            client.accepting = false
            client.result = client.worker.physicsResult
            client.changed()
        }
    }
}
