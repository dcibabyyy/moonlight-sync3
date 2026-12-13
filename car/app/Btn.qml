// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0

Rectangle {
    id: button
    property string text: ""
    property string note: ""            // a second, smaller line
    property bool strong: false         // the one thing to do on this page
    property bool danger: false
    property bool chosen: false
    property int size: 22
    signal clicked()

    width: 160
    height: 64
    radius: 10
    opacity: enabled ? 1 : 0.4
    color: strong ? (area.pressed ? "#BCD3FF" : "#8FB4FF")
                  : area.pressed ? "#3A4350" : chosen ? "#34445F" : "#262C35"
    border.width: chosen ? 2 : 0
    border.color: "#8FB4FF"

    Column {
        anchors.centerIn: parent
        width: parent.width - 20
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: button.strong ? "#10151D" : button.danger ? "#FF8A80" : "#F2F4F7"
            font.pixelSize: button.size
            text: button.text
        }
        Text {
            width: parent.width
            visible: button.note !== ""
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: button.strong ? "#33405A" : "#A3ADBA"
            font.pixelSize: 15
            text: button.note
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: button.clicked()
    }
}
