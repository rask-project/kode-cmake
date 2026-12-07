import QtQuick

Window {
    id: window

    required property string greeting
    required property string style

    width: 360
    height: 160
    visible: true
    title: "hello-qt"

    Text {
        anchors.centerIn: parent
        text: window.greeting
        font.pixelSize: 28
        font.bold: window.style === "Bold"
        font.italic: window.style === "Italic"
    }
}
