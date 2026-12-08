import QtQuick

// Musica's pill button (as in its options › themes and plugins tabs); `accent`
// fills it with the accent colour, for the main action.
Rectangle {
    id: pill
    property alias text: label.text
    property bool accent: false
    signal clicked()

    width: label.implicitWidth + Theme.get("Publisher.button.padding", 48)
    height: Theme.get("Publisher.button.height", 40)
    radius: height / 2
    opacity: enabled ? 1.0 : Theme.disabledOpacity
    color: pill.accent ? (pillMouse.containsMouse ? Theme.accentHover : Theme.accent)
                       : (pillMouse.containsMouse ? Theme.buttonHover : Theme.button)

    Text {
        id: label
        anchors.centerIn: parent
        color: pill.accent ? Theme.textOnAccent : Theme.textPrimary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontField
    }
    MouseArea {
        id: pillMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: pill.clicked()
    }
}
