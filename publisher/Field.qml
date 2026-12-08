import QtQuick
import QtQuick.Controls.Basic

// A text field in Musica's style (its name popup's): a pill on the field
// colour, red-ringed when `problem` says what's wrong.
TextField {
    id: field
    property string problem: ""

    height: Theme.get("Field.height", 41)
    leftPadding: Theme.get("Publisher.field.padding", 20)
    rightPadding: leftPadding
    placeholderTextColor: Theme.fieldPlaceholder
    color: Theme.fieldText
    selectionColor: Theme.accent
    selectedTextColor: Theme.textOnAccent
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontField
    background: Rectangle {
        radius: height / 2
        color: Theme.field
        border.width: field.problem !== "" ? Theme.get("Publisher.field.problemBorder", 2) : 0
        border.color: Theme.error
    }
}
