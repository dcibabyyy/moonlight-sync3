// SPDX-License-Identifier: GPL-3.0-or-later
// Moonlight for SYNC 3: everything you see except the game's picture, which the
// service draws in its own window over this page. JavaScript here is ES5.
import QtQuick 2.0

Rectangle {
    id: app
    width: 800
    height: 480
    color: "#14181E"

    // Changed by the PC tests only.
    property string service: "http://127.0.0.1:47811"
    property string commands: "file:///fs/tmpfs/commands"
    property string startCommand: "/bin/sh /fs/mp/scripts/fmods/Moonlight.sh now &"

    property string page: "home"        // home, pc, address, settings, test
    property int pc: 0                  // which PC is open
    property var s: empty()             // the service's last answer
    property bool answered: false
    property int silent: 0              // polls without an answer, in a row
    property bool startAsked: false
    property int told: -1               // number of the last message shown
    property bool menuOpen: false
    property bool askCamera: false      // the full-screen check has just ended
    property bool sawCamera: false
    property bool confirmRemove: false
    property bool confirmQuit: false

    property bool offered: false        // full screen, before the first game
    property int wanted: 0              // the game that waits for the camera check
    property int wantedFull: -1         // 0 or 1 once the check is answered
    readonly property bool launching: s.job === "launch"
    readonly property bool playing: launching && s.stream.live === 1
    readonly property bool cameraTest: s.testing === 2
    readonly property bool fullPicture: s.set.full === 1 || cameraTest
    readonly property var host: s.hosts[pc] || ({ name: "", home: "", away: "", why: "", online: 0, paired: 0, app: 0 })

    function empty() {
        return { v: "", job: "", msg: "", pin: "", playing: "", msgn: 0, bad: 0, menu: 0, testing: 0, retry: 0,
                 hosts: [], apps_host: -1, apps: [], found: [], set: { fps: 30, kbps: 5000, sound: 0, full: 0 },
                 check: { video: "", sound: "", net: "" },
                 stream: { live: 0, weak: 0, rtt: 0, shown: 0, errors: 0, decode_us: 0, window: 0 },
                 usb: 0, pad_in_use: 0, pads: [] }
    }

    // ---- talking to the service ----

    function get(path, done) {
        var request = new XMLHttpRequest()
        request.onreadystatechange = function() {
            if (request.readyState === XMLHttpRequest.DONE && done)
                done(request.status === 200 ? request.responseText || "" : "")
        }
        try {
            request.open("GET", app.service + path, true)
            request.send()
        } catch (error) {
            if (done) done("")
        }
    }

    property bool asking: false
    property int askingSince: 0

    function poll() {
        if (asking && ++askingSince < 8)
            return
        asking = true
        askingSince = 0
        get("/state?front=" + (app.visible ? 1 : 0), function(text) {
            var next = null
            app.asking = false
            try { next = JSON.parse(text) } catch (error) { }
            if (!next || !next.set || !next.hosts) {    // no news is not bad news, until it lasts
                if (++app.silent === 6 && !app.startAsked)
                    app.startService()
                return
            }
            app.silent = 0
            app.answered = true
            app.take(next)
        })
    }

    function take(next) {
        if (s.testing === 2 && next.testing !== 2)
            askCamera = true
        if (!(next.job === "launch"))
            menuOpen = false
        if (told >= 0 && next.msgn !== told && next.msg !== "")
            toast.show(next.msg, next.bad === 1)
        told = next.msgn
        s = next
        if (wanted !== 0 && wantedFull === next.set.full && next.job === "" && next.testing === 0) {
            job("/launch?i=" + pc + "&app=" + wanted)
            wanted = 0
        }
        if (pc >= next.hosts.length) {
            pc = 0
            if (page === "pc") page = "home"
        }
    }

    // The whole screen is what everybody wants, so the one check it needs comes first.
    function play(game) {
        wanted = 0
        if (s.set.full === 1 || offered)
            return job("/launch?i=" + pc + "&app=" + game)
        offered = true
        wantedFull = -1
        wanted = game
        cameraIntro.visible = true
    }
    function cameraSeen(yes) {
        askCamera = false
        wantedFull = yes
        job("/set?full=" + yes)
    }

    function job(path) {
        get(path, function(text) {
            if (text.indexOf("\"ok\":0") >= 0)
                toast.show("One moment, still busy.", false)
            app.poll()
        })
    }

    function startService() {
        startAsked = true
        var request = new XMLHttpRequest()
        try {
            request.open("PUT", app.commands, true)
            request.send(app.startCommand)
        } catch (error) { }
    }

    Timer {
        interval: app.launching ? 400 : 500
        repeat: true
        running: app.visible
        triggeredOnStart: true
        onTriggered: app.poll()
    }
    onVisibleChanged: if (!visible) get("/state?front=0")
    Component.onDestruction: get("/state?front=0")

    // The loader's hidden corner must not close the app in the middle of a game.
    onLaunchingChanged: { corner(!launching); if (launching) toast.opacity = 0 }
    function corner(on) { try { backMouseArea.enabled = on } catch (error) { } }

    function leave() {
        get("/state?front=0")
        try { backMouseArea.enabled = true } catch (error) { }
        try { back() } catch (error) { toast.show("Use a SYNC button to leave.", false) }
    }

    onPageChanged: toast.opacity = 0

    function open(index) {
        pc = index
        page = "pc"
        confirmRemove = confirmQuit = false
        if (s.hosts[index].paired && s.apps_host !== index)
            job("/apps?i=" + index)
        else
            job("/refresh?i=" + index)
    }

    function menu(on) {
        menuOpen = on
        get("/menu?on=" + (on ? 1 : 0))
    }

    // ---- touches while playing: one request at a time, presses never lost ----

    property var queue: []
    property bool sending: false

    function touch(kind, x, y) {
        var last = queue.length - 1
        var item = "/touch?t=" + kind + "&x=" + x + "&y=" + y
        if (kind === "m" && last >= 0 && queue[last].indexOf("t=m") > 0)
            queue[last] = item
        else
            queue.push(item)
        sendTouch()
    }

    function sendTouch() {
        if (sending || queue.length === 0)
            return
        sending = true
        sendGuard.restart()
        get(queue.shift(), function() { sendGuard.stop(); app.sending = false; app.sendTouch() })
    }
    Timer { id: sendGuard; interval: 2000; onTriggered: { app.sending = false; app.sendTouch() } }

    // ---- pages ----

    Item {                              // the bar every page has
        id: bar
        width: 800; height: 72
        visible: !app.launching
        Btn {
            objectName: "backButton"
            x: 12; y: 8; width: 84; height: 56
            text: "Back"
            size: 20
            visible: app.page !== "home"
            onClicked: app.page = app.page === "address" && address.editing ? "pc"
                                : app.page === "test" ? "settings" : "home"
        }
        Text {
            x: app.page === "home" ? 24 : 112
            anchors.verticalCenter: parent.verticalCenter
            width: 440
            elide: Text.ElideRight
            color: "#F2F4F7"
            font.pixelSize: 30
            text: app.page === "pc" ? app.host.name
                : app.page === "address" ? (address.editing ? "Addresses of this PC" : "Add a PC")
                : app.page === "settings" ? "Settings" : app.page === "test" ? "Test this car" : "Moonlight"
        }
        Row {
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 8
            Btn {
                objectName: "settingsButton"
                width: 124; height: 56
                text: "Settings"
                size: 20
                visible: app.page === "home"
                onClicked: app.page = "settings"
            }
            Btn { objectName: "exitButton"; width: 84; height: 56; text: "Exit"; size: 20; onClicked: app.leave() }
        }
    }

    Item {                              // home
        objectName: "homePage"
        visible: app.page === "home" && !app.launching
        anchors { fill: parent; topMargin: 80 }

        Column {
            visible: app.answered && app.s.hosts.length === 0
            x: 24; width: 752
            spacing: 18
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                color: "#C9D0D9"
                font.pixelSize: 21
                text: "Play your PC's games on this screen.\nThe PC needs Sunshine, a free program. Pair at home first, with the car on your Wi-Fi."
            }
            Row {
                spacing: 12
                Btn { objectName: "firstFind"; width: 300; height: 76; strong: true; text: "Find my PC"; note: "on this Wi-Fi"
                      onClicked: { app.startAddress(-1); app.job("/find") } }
                Btn { objectName: "firstType"; width: 300; height: 76; text: "Type its address"; onClicked: app.startAddress(-1) }
            }
        }
        ListView {
            id: hostList
            objectName: "hostList"
            visible: app.s.hosts.length > 0
            x: 24; width: 752; height: 296
            clip: true
            spacing: 10
            model: app.s.hosts.length
            delegate: Rectangle {
                property var one: app.s.hosts[index] || app.host
                width: 752; height: 84; radius: 10
                color: hostArea.pressed ? "#3A4350" : "#20252D"
                Rectangle { x: 20; y: 35; width: 14; height: 14; radius: 7; color: one.online ? "#6FCF97" : "#5B6470" }
                Text { x: 52; y: 14; width: 520; elide: Text.ElideRight; color: "#F2F4F7"; font.pixelSize: 25; text: one.name }
                Text {
                    x: 52; y: 48; width: 520; elide: Text.ElideRight; color: "#A3ADBA"; font.pixelSize: 16
                    text: !one.paired ? "Not paired yet" : one.app !== 0 ? "A game is open" : one.online ? "Ready" : "Tap to connect"
                }
                Text { anchors { right: parent.right; rightMargin: 22 }
                       y: 31; color: "#8FB4FF"; font.pixelSize: 18; text: one.paired ? "Open" : "Pair" }
                MouseArea { id: hostArea; anchors.fill: parent; onClicked: app.open(index) }
            }
        }
        Row {
            visible: app.s.hosts.length > 0
            x: 24; y: 306
            spacing: 24
            Btn { objectName: "addButton"; width: 200; text: "Add a PC"; enabled: app.s.hosts.length < 4; onClicked: app.startAddress(-1) }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                color: "#A3ADBA"; font.pixelSize: 17
                text: app.padLine()
            }
        }
        Text { x: 24; y: 379; color: "#76808D"; font.pixelSize: 15; text: "Only play while parked." }
    }

    function padLine() {
        return s.pads.length > 0 ? "Gamepad: " + s.pads[0].name + (s.pads.length > 1 ? " and " + (s.pads.length - 1) + " more" : "")
             : s.pad_in_use ? "A gamepad is plugged in, but another program uses it."
             : "No gamepad. Plug one into a USB port, or use the touchscreen."
    }

    Item {                              // one PC
        objectName: "pcPage"
        visible: app.page === "pc" && !app.launching
        anchors { fill: parent; topMargin: 80 }

        Column {                        // not paired, or not there
            visible: !app.host.paired || (!app.host.online && app.s.job === "")
            x: 24; width: 752
            spacing: 18
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                color: "#C9D0D9"; font.pixelSize: 21
                text: !app.host.online ? (app.host.why !== "" ? app.host.why : "Looking for the PC...")
                    : "This PC does not know the car yet. Pairing shows four digits here, which you type in Sunshine's page on the PC."
            }
            Row {
                spacing: 12
                Btn { objectName: "pairButton"; width: 240; strong: true; text: "Pair"; visible: app.host.online === 1 && !app.host.paired
                      onClicked: app.job("/pair?i=" + app.pc) }
                Btn { objectName: "retryButton"; width: 240; text: "Try again"; visible: !app.host.online
                      onClicked: app.job((app.host.paired ? "/apps?i=" : "/refresh?i=") + app.pc) }
            }
        }
        GridView {
            objectName: "gameGrid"
            visible: app.host.paired === 1 && app.host.online === 1
            x: 24; width: 762; height: 306
            cellWidth: 254; cellHeight: 92
            clip: true
            model: app.s.apps_host === app.pc ? app.s.apps.length : 0
            delegate: Item {
                property var game: app.s.apps[index] || ({ title: "", id: 0 })
                width: 254; height: 92
                Btn {
                    width: 244; height: 82
                    text: parent.game.title
                    note: app.host.app !== 0 && app.host.app === parent.game.id ? "Open: tap to continue" : ""
                    chosen: note !== ""
                    size: 20
                    onClicked: app.play(parent.game.id)
                }
            }
        }
        Row {
            x: 24; y: 318
            spacing: 10
            Btn { objectName: "quitGame"; width: 220; danger: true; size: 19; visible: app.host.paired === 1 && app.host.app !== 0
                  text: app.confirmQuit ? "Yes, close it" : "Close the game"; note: app.confirmQuit ? "unsaved progress is lost" : ""
                  onClicked: { if (app.confirmQuit) app.job("/quit?i=" + app.pc); app.confirmQuit = !app.confirmQuit } }
            Btn { width: 150; size: 19; text: "Refresh"; visible: app.host.paired === 1 && app.host.online === 1; onClicked: app.job("/apps?i=" + app.pc) }
            Btn { objectName: "editButton"; width: 150; size: 19; text: "Addresses"; onClicked: app.startAddress(app.pc) }
            Btn { objectName: "removeButton"; width: 190; size: 19; danger: true; text: app.confirmRemove ? "Yes, remove it" : "Remove"
                  onClicked: {
                      if (app.confirmRemove) { app.job("/remove?i=" + app.pc); app.page = "home" }
                      app.confirmRemove = !app.confirmRemove
                  } }
        }
    }

    function startAddress(index) {
        address.editing = index >= 0
        address.which = 0
        address.texts = index >= 0 ? [s.hosts[index].home, s.hosts[index].away] : ["", ""]
        address.searched = false
        page = "address"
    }

    function saveAddress() {
        var query = "home=" + encodeURIComponent(address.texts[0]) + "&away=" + encodeURIComponent(address.texts[1])
        if (address.texts[0] === "" && address.texts[1] === "")
            return
        job(address.editing ? "/edit?i=" + pc + "&" + query : "/add?" + query)
        page = address.editing ? "pc" : "home"
    }

    Item {                              // addresses, with a keyboard
        id: address
        objectName: "addressPage"
        property bool editing: false
        property bool searched: false
        property int which: 0
        property var texts: ["", ""]
        visible: app.page === "address" && !app.launching
        anchors { fill: parent; topMargin: 74 }

        Row {
            x: 24; spacing: 10
            Repeater {
                model: 2
                Rectangle {
                    objectName: "field" + index
                    width: 292; height: 64; radius: 10
                    color: "#20252D"
                    border.width: 2
                    border.color: address.which === index ? "#8FB4FF" : "#20252D"
                    Text { x: 14; y: 7; color: "#A3ADBA"; font.pixelSize: 14; text: index === 0 ? "At home" : "Away from home (optional)" }
                    Text {
                        x: 14; y: 27; width: 264; elide: Text.ElideLeft
                        color: address.texts[index] !== "" ? "#F2F4F7" : "#5B6470"; font.pixelSize: 23
                        text: address.texts[index] !== "" ? address.texts[index] : index === 0 ? "192.168.1.20" : "myhome.example.net"
                    }
                    MouseArea { anchors.fill: parent; onClicked: address.which = index }
                }
            }
            Btn { objectName: "saveButton"; width: 148; strong: true; text: address.editing ? "Save" : "Add"
                  enabled: address.texts[0] !== "" || address.texts[1] !== ""; onClicked: app.saveAddress() }
        }
        Row {                           // found on this Wi-Fi
            x: 24; y: 74; spacing: 10
            visible: !address.editing
            Btn { objectName: "findButton"; width: 200; height: 54; size: 18; text: app.s.job === "find" ? "Searching..." : "Search this Wi-Fi"
                  enabled: app.s.job === ""; onClicked: { address.searched = true; app.job("/find") } }
            Repeater {
                model: Math.min(app.s.found.length, 3)
                Btn {
                    objectName: "found" + index
                    width: 176; height: 54; size: 18
                    text: app.s.found[index] ? app.s.found[index].name : ""
                    note: app.s.found[index] ? app.s.found[index].at : ""
                    onClicked: { address.texts = [app.s.found[index].at, address.texts[1]]; app.saveAddress() }
                }
            }
            Text {
                visible: address.searched && app.s.job !== "find" && app.s.found.length === 0
                anchors.verticalCenter: parent.verticalCenter
                color: "#A3ADBA"; font.pixelSize: 16
                text: "Nothing answered. Type the address shown in Sunshine."
            }
        }
        Letters {
            objectName: "keyboard"
            x: 23; y: address.editing ? 110 : 142
            onTyped: {
                var t = address.texts.slice(0)
                if (t[address.which].length < 100) t[address.which] += letter
                address.texts = t
            }
            onErased: {
                var t = address.texts.slice(0)
                t[address.which] = t[address.which].slice(0, -1)
                address.texts = t
            }
        }
    }

    Item {                              // settings
        objectName: "settingsPage"
        visible: app.page === "settings" && !app.launching
        anchors { fill: parent; topMargin: 80 }
        Column {
            x: 24; spacing: 12
            Repeater {
                model: [
                    { label: "Quality", key: "kbps", values: [2500, 5000, 8000, 10000],
                      names: ["2.5 Mb/s", "5 Mb/s", "8 Mb/s", "10 Mb/s"], notes: ["1.1 GB an hour", "2.3 GB an hour", "3.6 GB an hour", "4.5 GB an hour"] },
                    { label: "Pictures a second", key: "fps", values: [30, 45, 60], names: ["30", "45", "60"], notes: ["safe", "try it", "try it"] },
                    { label: "Sound", key: "sound", values: [0, 1, 2], names: ["Automatic", "Other way", "Off"], notes: ["", "if silent", ""] }
                ]
                Row {
                    property var row: modelData
                    spacing: 10
                    Text { width: 150; anchors.verticalCenter: parent.verticalCenter; color: "#C9D0D9"; font.pixelSize: 18; wrapMode: Text.WordWrap; text: row.label }
                    Repeater {
                        model: row.values.length
                        Btn {
                            objectName: "set_" + row.key + "_" + row.values[index]
                            width: 138; height: 66; size: 20
                            text: row.names[index]
                            note: row.notes[index]
                            chosen: app.s.set[row.key] === row.values[index]
                            onClicked: app.job("/set?" + row.key + "=" + row.values[index])
                        }
                    }
                }
            }
            Row {
                spacing: 10
                Text { width: 150; anchors.verticalCenter: parent.verticalCenter; color: "#C9D0D9"; font.pixelSize: 18; text: "Full screen" }
                Btn { objectName: "fullOff"; width: 138; height: 66; size: 20; text: "Off"; chosen: app.s.set.full === 0; onClicked: app.job("/set?full=0") }
                Btn { objectName: "fullOn"; width: 286; height: 66; size: 20; text: "On"; note: app.s.set.full === 1 ? "reverse camera checked" : "needs the reverse camera check"
                      chosen: app.s.set.full === 1; onClicked: if (app.s.set.full !== 1) cameraIntro.visible = true }
            }
            Row {
                spacing: 10
                Btn { objectName: "testButton"; width: 298; height: 56; size: 20; text: "Test this car"; onClicked: app.page = "test" }
                Btn { objectName: "reportButton"; width: 286; height: 56; size: 20; text: "Save a report to USB"; onClicked: app.job("/report") }
                Text { anchors.verticalCenter: parent.verticalCenter; color: "#76808D"; font.pixelSize: 15; text: app.s.v }
            }
        }
    }

    Item {                              // the car test
        objectName: "testPage"
        visible: app.page === "test" && !app.launching
        anchors { fill: parent; topMargin: 80 }
        Column {
            x: 24; width: 752; spacing: 14
            Row {
                spacing: 16
                Btn { objectName: "runTest"; width: 220; strong: true; text: app.s.job === "check" ? "Testing..." : "Run the test"; enabled: app.s.job === ""; onClicked: app.job("/check?what=all") }
                Text { anchors.verticalCenter: parent.verticalCenter; width: 500; wrapMode: Text.WordWrap; color: "#A3ADBA"; font.pixelSize: 17
                       text: "Takes 15 seconds. You should hear three beeps, then see a short video." }
            }
            Repeater {
                model: [["Internet", app.s.check.net], ["Sound", app.s.check.sound], ["Picture", app.s.check.video]]
                Row {
                    spacing: 12
                    Text { width: 90; color: "#A3ADBA"; font.pixelSize: 19; text: modelData[0] }
                    Text { width: 650; elide: Text.ElideRight; color: "#F2F4F7"; font.pixelSize: 19; text: modelData[1] !== "" ? modelData[1] : "-" }
                }
            }
            Text { visible: app.s.pads.length === 0; color: "#A3ADBA"; font.pixelSize: 17; text: app.padLine() }
            Row {
                spacing: 14
                Repeater { model: app.s.pads.length > 2 ? 2 : app.s.pads.length; PadView { pad: app.s.pads[index] || ({}) } }
            }
        }
    }

    // ---- waiting ----

    Rectangle {                         // no service yet
        objectName: "waitPage"
        anchors.fill: parent
        color: "#14181E"
        visible: !app.answered || app.silent > 10
        MouseArea { anchors.fill: parent }
        Column {
            anchors.centerIn: parent
            width: 620; spacing: 20
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: "#F2F4F7"; font.pixelSize: 24
                   text: app.silent < 24 ? "Starting Moonlight..." : "Moonlight's service does not answer." }
            Text { width: parent.width; visible: app.silent >= 24; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: "#A3ADBA"; font.pixelSize: 18
                   text: "Restart SYNC (hold Power and Seek Up). If it happens again, install Moonlight again from the USB drive." }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12
                Btn { width: 180; text: "Start again"; visible: app.silent >= 24; onClicked: { app.silent = 0; app.startService() } }
                Btn { width: 180; text: "Exit"; onClicked: app.leave() }
            }
        }
    }

    Rectangle {                         // the PIN
        objectName: "pinPage"
        anchors.fill: parent
        color: "#14181E"
        visible: app.s.job === "pair"
        MouseArea { anchors.fill: parent }
        Column {
            anchors.centerIn: parent
            width: 680; spacing: 16
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "#C9D0D9"; font.pixelSize: 20; wrapMode: Text.WordWrap
                   text: "On the PC, open Sunshine's page, choose PIN, and type this number with any name:" }
            Text { objectName: "pinText"; width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "#F2F4F7"; font.pixelSize: 92; font.letterSpacing: 18
                   text: app.s.pin !== "" ? app.s.pin : "..." }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: "#A3ADBA"; font.pixelSize: 17; wrapMode: Text.WordWrap
                   text: "The page is https://localhost:47990 on the PC, or https://" + app.host.home.split(":")[0] + ":47990 from a phone on the same Wi-Fi." }
            Btn { objectName: "cancelPair"; anchors.horizontalCenter: parent.horizontalCenter; width: 200; text: "Cancel"; onClicked: app.get("/stop") }
        }
    }

    // ---- playing: the service's window lies over this, touches arrive here ----

    Rectangle {
        id: play
        objectName: "playPage"
        anchors.fill: parent
        color: "black"
        visible: app.launching || app.cameraTest

        Item {
            visible: !app.fullPicture
            width: 800; height: 70
            Text { x: 60; anchors.verticalCenter: parent.verticalCenter; width: 330; elide: Text.ElideRight; color: "#F2F4F7"; font.pixelSize: 22; text: app.s.playing }
            Text { x: 400; anchors.verticalCenter: parent.verticalCenter; width: 210; horizontalAlignment: Text.AlignRight; color: app.s.stream.weak ? "#FFC46B" : "#76808D"
                   font.pixelSize: 16; text: !app.playing ? "" : app.s.stream.weak ? "Weak connection" : app.s.stream.rtt > 0 ? app.s.stream.rtt + " ms" : "" }
            Btn { objectName: "menuButton"; x: 626; y: 7; width: 116; height: 56; size: 20; text: "Menu"; visible: app.playing; onClicked: app.menu(true) }
        }
        Column {                        // not there yet, or lost
            objectName: "connecting"
            visible: app.launching && !app.playing
            anchors.centerIn: parent
            width: 640; spacing: 22
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: "#F2F4F7"; font.pixelSize: 26
                   text: app.s.retry ? "Connection lost. Trying again..." : "Opening " + (app.s.playing !== "" ? app.s.playing : "the game") + "..." }
            Text { width: parent.width; visible: app.s.set.full === 1; horizontalAlignment: Text.AlignHCenter; color: "#A3ADBA"; font.pixelSize: 18
                   text: "For the menu, hold the top right corner." }
            Text { width: parent.width; visible: app.s.pads.length > 0; horizontalAlignment: Text.AlignHCenter; color: "#A3ADBA"; font.pixelSize: 18
                   text: "To leave with the gamepad: Start + Select + both shoulder buttons." }
            Btn { objectName: "cancelLaunch"; anchors.horizontalCenter: parent.horizontalCenter; width: 200; text: "Cancel"; onClicked: app.get("/stop") }
        }
        MouseArea {                     // the picture
            id: picture
            objectName: "picture"
            property bool waiting: false        // pressed in the corner: menu, or a tap?
            property bool rightNext: false
            x: app.fullPicture ? 0 : 60
            y: app.fullPicture ? 0 : 70
            width: app.fullPicture ? 800 : 680
            height: app.fullPicture ? 480 : 408
            visible: (app.playing && !app.menuOpen) || app.cameraTest
            function px(v) { return Math.max(0, Math.min(799, Math.round(v * 799 / (width - 1)))) }
            function py(v) { return Math.max(0, Math.min(479, Math.round(v * 479 / (height - 1)))) }
            onPressed: {
                if (app.cameraTest) {
                    app.get("/stop")
                } else if (app.fullPicture && mouse.x > 710 && mouse.y < 80) {
                    waiting = true
                    hold.restart()
                } else if (rightNext) {
                    app.touch("r", px(mouse.x), py(mouse.y))
                } else {
                    app.touch("d", px(mouse.x), py(mouse.y))
                }
            }
            onPositionChanged: if (pressed && !waiting && !rightNext && !app.cameraTest) app.touch("m", px(mouse.x), py(mouse.y))
            onReleased: {
                if (waiting) {
                    if (hold.running) {
                        app.touch("d", px(mouse.x), py(mouse.y))
                        app.touch("u", 0, 0)
                    }
                    hold.stop()
                    waiting = false
                } else if (rightNext) {
                    rightNext = false
                } else if (!app.cameraTest) {
                    app.touch("u", 0, 0)
                }
            }
            onCanceled: { hold.stop(); if (!waiting && !app.cameraTest) app.touch("u", 0, 0); waiting = false }
            Timer { id: hold; interval: 700; onTriggered: app.menu(true) }
        }
    }

    Rectangle {                         // the menu in a game
        objectName: "gameMenu"
        anchors.fill: parent
        color: "#14181E"
        visible: app.launching && app.menuOpen
        MouseArea { anchors.fill: parent }
        Column {
            x: 40; y: 30; width: 720; spacing: 16
            Text { width: parent.width; elide: Text.ElideRight; color: "#F2F4F7"; font.pixelSize: 28; text: app.s.playing }
            Text { color: "#A3ADBA"; font.pixelSize: 16
                   text: app.s.stream.rtt + " ms to the PC  |  " + (app.s.stream.decode_us / 1000).toFixed(1) + " ms to decode  |  " + app.s.stream.errors + " broken pictures" }
            Row {
                spacing: 12
                Btn { objectName: "resume"; width: 232; height: 80; strong: true; text: "Back to the game"; onClicked: app.menu(false) }
                Btn { objectName: "stopButton"; width: 232; height: 80; text: "Stop playing"; note: "the game stays open"; onClicked: app.get("/stop") }
                Btn { objectName: "rightClick"; width: 232; height: 80; text: "Right click"; note: "with the next tap"; onClicked: { picture.rightNext = true; app.menu(false) } }
            }
            Text { color: "#A3ADBA"; font.pixelSize: 17; text: "Press a key on the PC" }
            Grid {
                columns: 6; spacing: 12
                Repeater {
                    model: [["Esc", 27, 0], ["Enter", 13, 0], ["Space", 32, 0], ["Tab", 9, 0], ["Alt+Tab", 9, 1], ["Windows", 91, 0],
                            ["Left", 37, 0], ["Up", 38, 0], ["Down", 40, 0], ["Right", 39, 0], ["Alt+Enter", 13, 1], ["F11", 122, 0]]
                    Btn {
                        objectName: "vk" + modelData[1] + "_" + modelData[2]
                        width: 110; height: 62; size: 18
                        text: modelData[0]
                        onClicked: { app.get("/key?vk=" + modelData[1] + "&alt=" + modelData[2]); app.menu(false) }
                    }
                }
            }
        }
    }

    // ---- the reverse camera check ----

    Rectangle {
        id: cameraIntro
        objectName: "cameraIntro"
        anchors.fill: parent
        color: "#14181E"
        visible: false
        MouseArea { anchors.fill: parent }
        Column {
            x: 60; y: 50; width: 680; spacing: 22
            Text { color: "#F2F4F7"; font.pixelSize: 28; text: "Reverse camera check" }
            Text { width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.25; color: "#C9D0D9"; font.pixelSize: 20
                   text: "Full screen needs this once: the video must never hide your reverse camera.\n\n1. Stay parked, engine on, foot firmly on the brake.\n2. Start the video below.\n3. Shift to R. The camera should appear over the video.\n4. Shift back to P, then touch the screen." }
            Row {
                spacing: 12
                Btn { objectName: "startCamera"; width: 260; strong: true; text: "Start the video"; onClicked: { cameraIntro.visible = false; app.job("/check?what=camera") } }
                Btn { objectName: "cameraLater"; width: 160; text: "Not now"; onClicked: { cameraIntro.visible = false; app.wantedFull = app.s.set.full } }
            }
        }
    }
    Rectangle {
        objectName: "cameraQuestion"
        anchors.fill: parent
        color: "#14181E"
        visible: app.askCamera
        MouseArea { anchors.fill: parent }
        Column {
            anchors.centerIn: parent
            width: 680; spacing: 26
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: "#F2F4F7"; font.pixelSize: 26
                   text: "In reverse, did the camera appear over the video?" }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12
                Btn { objectName: "cameraYes"; width: 270; text: "Yes, I saw the camera"; size: 20; onClicked: app.cameraSeen(1) }
                Btn { objectName: "cameraNo"; width: 270; text: "No, or not sure"; size: 20; onClicked: app.cameraSeen(0) }
            }
        }
    }

    Rectangle {                         // what just happened
        id: toast
        objectName: "toast"
        property string text: ""
        property bool bad: false
        function show(message, isBad) { text = message; bad = isBad; opacity = 1; gone.interval = isBad ? 7000 : 3500; gone.restart() }
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom
                  bottomMargin: !app.launching && (app.page === "pc" || app.page === "home") ? 100 : 14 }
        width: Math.min(744, words.implicitWidth + 48)
        height: words.paintedHeight + 28
        radius: 10
        color: bad ? "#4A2628" : "#2C3A52"
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Text { id: words; anchors.centerIn: parent; width: 696 < implicitWidth ? 696 : implicitWidth; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: "#F2F4F7"; font.pixelSize: 19; text: toast.text }
        MouseArea { anchors.fill: parent; onClicked: toast.opacity = 0 }
        Timer { id: gone; onTriggered: toast.opacity = 0 }
    }
}
