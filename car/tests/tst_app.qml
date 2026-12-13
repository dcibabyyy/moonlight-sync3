// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import QtTest 1.0

Item {
    id: host
    width: 800; height: 480
    property int exits: 0
    property alias backMouseArea: corner
    function back() { exits++ }
    Item { id: corner; enabled: true }
    Loader { id: l; anchors.fill: parent; source: "../app/Main.qml" }

    TestCase {
        id: t
        name: "app"
        when: windowShown
        property var app: l.item
        property string service: "http://127.0.0.1:47899"
        property int shot: 0

        function state() {
            var s = app.empty()
            s.v = "0.1.0"
            s.hosts = [{ name: "GAMING-PC", home: "192.168.1.20", away: "", why: "", online: 1, paired: 1, app: 0 },
                       { name: "Laptop", home: "192.168.1.33", away: "", why: "", online: 1, paired: 0, app: 0 }]
            s.apps_host = 0
            s.apps = [{ title: "Desktop", id: 1 }, { title: "Steam Big Picture", id: 2 }, { title: "Forza Horizon 5", id: 3 },
                      { title: "A game with a very long name indeed, Definitive Edition", id: 4 }]
            s.pads = [{ n: 0, name: "Xbox 360", live: 1, b: 0x1001, lt: 120, rt: 255, lx: 32767, ly: 0, rx: 0, ry: -32768, reports: 9 }]
            s.usb = 1
            return s
        }
        function say(s) {
            var r = new XMLHttpRequest()
            r.open("PUT", service + "/", true)
            r.send(typeof s === "string" ? s : JSON.stringify(s))
            wait(900)
        }
        function asked() {
            var r = new XMLHttpRequest(), done = { text: null }
            r.onreadystatechange = function() { if (r.readyState === 4) done.text = r.responseText }
            r.open("GET", service + "/asked", true)
            r.send()
            for (var i = 0; i < 50 && done.text === null; ++i) wait(20)
            return done.text
        }
        function has(path) {
            wait(250)
            var text = asked()
            verify(("\n" + text + "\n").indexOf("\n" + path + "\n") >= 0, "asked " + path + ", got: " + text)
        }
        function item(name) { var x = findChild(app, name); verify(x, name); return x }
        function tap(name) {
            var x = item(name)
            verify(x.visible, name + " is visible")
            mouseClick(x)
            wait(80)
        }
        function shoot(name) {
            wait(250)
            var path = "/tmp/ml-shots/" + (++shot < 10 ? "0" : "") + shot + "-" + name + ".png", done = { ok: false }
            app.grabToImage(function(r) { done.ok = r.saveToFile(path) })
            for (var i = 0; i < 100 && !done.ok; ++i) wait(20)
            verify(done.ok, path)
        }

        function test_all() {
            compare(l.status, Loader.Ready)
            app.commands = "file:///tmp/ml-commands"
            app.service = service
            // Garbage and silence are not an answer; after three seconds the service is started.
            verify(item("waitPage").visible)
            shoot("wait")
            tryCompare(app, "startAsked", true, 8000)

            var s = state()
            s.hosts = []; s.pads = []
            say(s)
            tryVerify(function() { return !item("waitPage").visible }, 3000)
            shoot("first")
            tap("firstFind")
            has("/find")
            s.found = [{ name: "GAMING-PC", at: "192.168.1.20" }]
            say(s)
            shoot("found")
            tap("found0")
            has("/add?home=192.168.1.20&away=")

            // Type an address.
            tap("firstType")
            "10.0.0.7".split("").forEach(function(c) { tap("key_" + c) })
            tap("key_<")
            tap("key_8")
            mouseClick(item("field1"))
            "a-b.ca".split("").forEach(function(c) { tap("key_" + c) })
            shoot("typed")
            tap("saveButton")
            has("/add?home=10.0.0.8&away=a-b.ca")

            say(state())
            compare(app.page, "home")
            shoot("home")
            mouseClick(app, 300, 240)           // the second PC
            compare(app.page, "pc")
            compare(app.pc, 1)
            has("/refresh?i=1")
            shoot("unpaired")
            tap("pairButton")
            has("/pair?i=1")
            s = state(); s.job = "pair"; s.pin = "0427"
            say(s)
            verify(item("pinPage").visible)
            compare(item("pinText").text, "0427")
            shoot("pin")
            tap("cancelPair")
            has("/stop")
            s = state(); s.msg = "Wrong PIN. Try again."; s.msgn = 1; s.bad = 1
            say(s)
            compare(item("toast").text, s.msg)
            shoot("toast")
            tap("backButton")

            // Play.
            mouseClick(app, 300, 120)
            compare(app.pc, 0)
            s = state(); s.hosts[0].app = 3
            say(s)
            shoot("games")
            tap("quitGame")
            verify(asked().indexOf("/quit") < 0, "one tap does not close a game")
            tap("quitGame")
            has("/quit?i=0")
            mouseClick(app, 24 + 254 * 2 + 100, 80 + 40)
            verify(item("cameraIntro").visible, "full screen is offered before the first game")
            compare(asked().indexOf("/launch"), -1)
            tap("startCamera")
            has("/check?what=camera")
            say(s)
            compare(asked().indexOf("/launch"), -1, "not before the answer")
            s.job = "check"; s.testing = 2; say(s)
            s.job = ""; s.testing = 0; say(s)
            verify(item("cameraQuestion").visible)
            asked()
            tap("cameraYes")
            say(s)
            compare(asked().indexOf("/launch"), -1, "not before the setting is there")
            s.set.full = 1; say(s)
            has("/launch?i=0&app=3")
            s.set.full = 0; say(s)
            compare(asked().indexOf("/launch"), -1, "once")
            app.offered = false
            mouseClick(app, 24 + 254 * 2 + 100, 80 + 40)
            tap("cameraLater")
            say(s)
            has("/launch?i=0&app=3")
            mouseClick(app, 24 + 254 * 2 + 100, 80 + 40)
            verify(!item("cameraIntro").visible, "asked once per visit")
            has("/launch?i=0&app=3")
            s = state(); s.job = "launch"; s.playing = "Forza Horizon 5"
            say(s)
            verify(item("connecting").visible)
            compare(corner.enabled, false)
            shoot("connecting")
            s.stream.live = 1; s.stream.rtt = 24; s.stream.decode_us = 5100
            say(s)
            verify(item("picture").visible)
            shoot("playing")                    // without the service's own window
            asked()
            mousePress(app, 60, 70)             // the picture's corners are the game's corners
            mouseMove(app, 400, 275)
            mouseRelease(app, 739, 477)
            wait(300)
            var text = asked().split("\n")
            compare(text[0], "/touch?t=d&x=0&y=0")
            compare(text[text.length - 1], "/touch?t=u&x=0&y=0")
            verify(text.length >= 3, text)
            mousePress(app, 739, 477)
            mouseRelease(app, 739, 477)
            has("/touch?t=d&x=799&y=479")
            mouseClick(app, 300, 40)            // outside the picture: nothing for the game
            wait(200)
            compare(asked(), "")
            tap("menuButton")
            has("/menu?on=1")
            verify(item("gameMenu").visible)
            verify(!item("picture").visible)
            shoot("menu")
            tap("rightClick")
            mouseClick(app, 400, 275)
            wait(300)
            text = asked()
            verify(text.indexOf("/touch?t=r&x=400&y=241") >= 0, text)
            verify(text.indexOf("t=d") < 0 && text.indexOf("t=u") < 0, text)
            tap("menuButton")
            tap("vk9_1")
            has("/key?vk=9&alt=1")
            tap("menuButton")
            tap("stopButton")
            has("/stop")
            tap("resume")
            asked()

            // Full screen: the corner is the menu when held, a tap otherwise.
            s.set.full = 1
            say(s)
            mouseClick(app, 790, 10)
            wait(300)
            text = asked()
            verify(text.indexOf("/touch?t=d&x=790&y=10") >= 0 && text.indexOf("t=u") > 0, text)
            mousePress(app, 790, 10)
            wait(900)
            mouseRelease(app, 790, 10)
            wait(200)
            text = asked()
            compare(text, "/menu?on=1")
            tap("resume")
            has("/menu?on=0")

            // An empty or broken answer in the middle of a game changes nothing.
            say("")
            verify(item("picture").visible)
            say("{\"v\":")
            verify(app.playing)
            say(s)
            s = state(); s.msg = "Stopped."; s.msgn = 1
            say(s)
            compare(app.page, "pc")
            compare(corner.enabled, true)

            // Addresses, remove.
            tap("editButton")
            compare(item("addressPage").texts[0], "192.168.1.20")
            mouseClick(item("field1"))
            tap("key_7")
            shoot("edit")
            tap("saveButton")
            has("/edit?i=0&home=192.168.1.20&away=7")
            compare(app.page, "pc")
            tap("removeButton")
            verify(asked().indexOf("/remove") < 0)
            tap("removeButton")
            has("/remove?i=0")
            compare(app.page, "home")

            // Settings, tests, the camera.
            tap("settingsButton")
            shoot("settings")
            tap("set_kbps_8000")
            has("/set?kbps=8000")
            tap("set_fps_60")
            has("/set?fps=60")
            tap("set_sound_1")
            has("/set?sound=1")
            tap("fullOn")
            compare(asked().indexOf("/set?full=1"), -1, "full screen only after the camera check")
            shoot("camera")
            tap("startCamera")
            has("/check?what=camera")
            s = state(); s.job = "check"; s.testing = 2
            say(s)
            compare(item("picture").width, 800)
            mouseClick(app, 100, 300)
            has("/stop")
            say(state())
            verify(item("cameraQuestion").visible)
            shoot("question")
            tap("cameraNo")
            has("/set?full=0")
            verify(!item("cameraQuestion").visible)
            s.testing = 2; say(s); say(state())
            tap("cameraYes")
            has("/set?full=1")
            tap("testButton")
            tap("runTest")
            has("/check?what=all")
            s = state()
            s.check = { video: "241 of 241 pictures, decode 5.1 ms, copy 1.2 ms", sound: "Three beeps were sent. Did you hear them?", net: "The Internet answers, also over UDP." }
            say(s)
            shoot("test")
            tap("backButton")
            tap("reportButton")
            has("/report")
            tap("exitButton")
            compare(host.exits, 1)
        }
    }
}
