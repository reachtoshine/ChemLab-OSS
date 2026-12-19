import QtQuick
import QtTest
import "../../ui" as Lab

TestCase {
    name: "PhysicsRequestLifecycle"

    QtObject {
        id: backend
        property bool busy: false
        property string errorText: ""
        property var physicsResult: ({})
        property string last: ""
        signal stateChanged()
        signal resultChanged()
        function physics(p) { last = p.operation; busy = true; stateChanged() }
        function cancel() { }
        function deliver(op) {
            physicsResult = {operation:op}
            busy = false
            stateChanged()
            resultChanged()
        }
    }
    Lab.PhysicsClient { id: client; worker: backend }
    SignalSpy { id: replies; target: client; signalName: "changed" }

    function init() {
        client.cancel()
        backend.busy = false
        replies.clear()
    }
    function test_latestSelectionWins() {
        client.request({operation:"first"})
        client.request({operation:"second"})
        client.request({operation:"third"})
        backend.deliver("first")
        compare(replies.count, 0)
        tryCompare(backend, "last", "third")
        backend.deliver("third")
        compare(replies.count, 1)
        compare(client.result.operation, "third")
    }
    function test_projectRestoreCancelsQueuedRequests() {
        client.request({operation:"old-project"})
        client.request({operation:"obsolete"})
        client.cancel()
        backend.deliver("old-project")
        wait(1)
        compare(replies.count, 0)
        compare(backend.last, "old-project")
    }
}
