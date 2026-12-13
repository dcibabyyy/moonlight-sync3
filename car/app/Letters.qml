// SPDX-License-Identifier: GPL-3.0-or-later
// Letters and digits for an address.
import QtQuick 2.0

Column {
    id: keys
    signal typed(string letter)
    signal erased()
    spacing: 6

    Repeater {
        model: ["1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm.:<"]
        Row {
            property string letters: modelData
            spacing: 6
            Repeater {
                model: 10
                Btn {
                    property string letter: parent.letters.charAt(index)
                    objectName: "key_" + letter
                    width: 70
                    height: 56
                    size: 26
                    text: letter === "<" ? "Del" : letter
                    onClicked: letter === "<" ? keys.erased() : keys.typed(letter)
                }
            }
        }
    }
}
