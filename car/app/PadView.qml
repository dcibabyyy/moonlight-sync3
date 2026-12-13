// SPDX-License-Identifier: GPL-3.0-or-later
// One gamepad, live: what is pressed, where the sticks are.
import QtQuick 2.0

Rectangle {
    id: view
    property var pad: ({})
    width: 360
    height: 118
    radius: 10
    color: "#20252D"

    function pressed(bit) { return Math.floor((view.pad.b || 0) / bit) % 2 === 1 }

    Text {
        x: 14; y: 8
        color: "#F2F4F7"
        font.pixelSize: 17
        text: (view.pad.n + 1) + ". " + view.pad.name + (view.pad.live ? "" : "  (press a button)")
    }
    Repeater {
        model: [[view.pad.lx, view.pad.ly], [view.pad.rx, view.pad.ry]]
        Rectangle {
            x: 14 + index * 72; y: 40
            width: 62; height: 62; radius: 31
            color: "#11151A"
            Rectangle {
                x: 23 + (modelData[0] || 0) / 32768 * 23
                y: 23 - (modelData[1] || 0) / 32768 * 23
                width: 16; height: 16; radius: 8
                color: "#8FB4FF"
            }
        }
    }
    Grid {
        x: 166; y: 40
        columns: 6
        spacing: 4
        Repeater {
            model: [["A", 0x1000], ["B", 0x2000], ["X", 0x4000], ["Y", 0x8000], ["LB", 0x100], ["RB", 0x200],
                    ["Up", 1], ["Dn", 2], ["Lt", 4], ["Rt", 8], ["St", 0x10], ["Se", 0x20]]
            Rectangle {
                width: 27; height: 29; radius: 5
                color: view.pressed(modelData[1]) ? "#8FB4FF" : "#11151A"
                Text {
                    anchors.centerIn: parent
                    font.pixelSize: 14
                    color: view.pressed(modelData[1]) ? "#10151D" : "#A3ADBA"
                    text: modelData[0]
                }
            }
        }
    }
    Repeater {
        model: [view.pad.lt || 0, view.pad.rt || 0]
        Rectangle {
            x: 166 + index * 94; y: 106
            width: 88 * modelData / 255; height: 5
            color: "#8FB4FF"
        }
    }
}
