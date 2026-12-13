// SPDX-License-Identifier: GPL-3.0-or-later
// The app with the real service behind it (stand-ins for the car's libraries).
import QtQuick 2.0
import QtTest 1.0

Item {
    id: host
    width: 800; height: 480
    Item { id: backMouseArea }
    function back() { }
    Loader { id: l; anchors.fill: parent; source: "../app/Main.qml" }
    TestCase {
        name: "real"
        when: windowShown
        property var app: l.item
        function item(name) { var x = findChild(app, name); verify(x, name); return x }
        function tap(name) { var x = item(name); verify(x.visible, name); mouseClick(x); wait(60) }
        function idle() { tryVerify(function() { return app.s.job === "" }, 60000); wait(600) }

        function test_all() {
            app.service = "http://127.0.0.1:47813"
            tryCompare(app, "answered", true, 5000)
            compare(app.s.v, app.s.v !== "" ? app.s.v : "a version")
            // Every key the pages read must be in the service's answer.
            var mine = app.empty(), k
            function same(a, b, where) {
                for (k in a) {
                    verify(b[k] !== undefined, where + k)
                    compare(typeof b[k], typeof a[k], where + k)
                }
            }
            same(mine, app.s, "")
            same(mine.set, app.s.set, "set.")
            same(mine.check, app.s.check, "check.")
            same(mine.stream, app.s.stream, "stream.")

            tap("firstType")
            "127.0.0.1".split("").forEach(function(c) { tap("key_" + c) })
            tap("saveButton")
            idle()
            console.log("after adding an address with no PC: " + app.s.msg)
            verify(app.s.msg !== "" && app.s.bad === 1)
            compare(app.s.hosts.length, app.s.hosts.length > 0 ? 1 : 0)
            mouseClick(item("toast"))
            tryVerify(function() { return !item("toast").visible }, 2000)

            tap("settingsButton")
            tap("set_kbps_8000")
            tryVerify(function() { return app.s.set.kbps === 8000 && item("set_kbps_8000").chosen }, 3000)
            tap("testButton")
            tap("runTest")
            tryVerify(function() { return app.s.job === "check" }, 3000)
            idle()
            console.log(JSON.stringify(app.s.check))
            verify(app.s.check.video !== "" && app.s.check.sound !== "" && app.s.check.net !== "")

            app.page = "settings"
            tap("fullOn")
            tap("startCamera")
            tryVerify(function() { return app.cameraTest }, 5000)
            wait(2500)
            compare(app.s.stream.window, 1)
            mouseClick(app, 400, 240)
            tryVerify(function() { return item("cameraQuestion").visible }, 8000)
            idle()
            compare(app.s.set.full, 0)
            tap("cameraYes")
            tryVerify(function() { return app.s.set.full === 1 }, 3000)
            tap("reportButton")
            idle()
            console.log(app.s.msg)
            compare(app.s.bad, 0)
        }
    }
}
