pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// A list of paths (or NAME=value entries) the user grows with a field and an
// Add button and shrinks with Remove; `edited` with the new list.
ColumnLayout {
    id: list

    property list<string> items
    property string placeholder
    property string addText: qsTr("Add")
    property bool trimSlashes: true

    signal edited(list<string> items)

    function add() {
        let entry = field.text.trim();
        if (list.trimSlashes)
            entry = entry.replace(/(.)\/+$/, "$1");
        if (entry === "")
            return;
        list.edited(list.items.filter(kept => kept !== entry).concat([entry]));
        field.clear();
    }

    spacing: 6

    FormGroup {
        Layout.fillWidth: true
        visible: list.items.length > 0

        Repeater {
            model: list.items

            delegate: FormRow {
                id: row

                required property string modelData
                required property int index

                label: row.modelData
                showSeparator: row.index > 0

                Button {
                    text: qsTr("Remove")
                    onClicked: list.edited(list.items.filter((kept, at) => at !== row.index))
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        TextField {
            id: field

            Layout.fillWidth: true
            placeholderText: list.placeholder
            font.family: "Menlo"
            onAccepted: list.add()
        }
        Button {
            text: list.addText
            enabled: field.text.trim() !== ""
            onClicked: list.add()
        }
    }
}
