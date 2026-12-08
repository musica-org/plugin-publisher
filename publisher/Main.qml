import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtCore
import Musica.Core
import Musica.Publisher

// Musica Plugin Publisher. Step 1 (PLAN.md): pick a plugin, see the checks,
// fill in the catalog details, save the zip and see the catalog entry it
// makes. Drawn in Musica's look (its options pages: 36px section headings
// at the page margin, pill buttons and fields).
ApplicationWindow {
    id: app
    width: Theme.get("Publisher.window.width", 1200)
    height: Theme.get("Publisher.window.height", 860)
    visible: true
    title: (Package.folder !== "" ? Package.name + " — " : "") + qsTr("Musica Plugin Publisher")
    color: Theme.background
    font.family: Theme.fontFamily

    property string message: ""
    property bool messageIsError: false
    function say(text, isError) { message = text; messageIsError = isError }

    function sizeText(bytes) {
        return bytes < 1024 ? qsTr("%1 bytes").arg(bytes)
             : bytes < 1048576 ? qsTr("%1 KB").arg((bytes / 1024).toFixed(1))
             : qsTr("%1 MB").arg((bytes / 1048576).toFixed(1))
    }

    component SectionHeading: Text {
        color: Theme.textPrimary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
    }
    component Line: Text {
        width: parent ? parent.width : 0
        color: Theme.textSecondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        wrapMode: Text.Wrap
    }

    // ---- Left: the plugins to pick from ----
    Rectangle {
        id: side
        width: Theme.get("Publisher.side.width", 320)
        height: parent.height
        color: Theme.surface

        Column {
            id: sideTop
            x: Theme.get("Publisher.side.margin", 24)
            width: parent.width - 2 * x
            topPadding: Theme.get("Publisher.side.top", 24)
            spacing: Theme.get("Publisher.side.spacing", 12)
            SectionHeading { text: qsTr("your plugins") }
            Line {
                text: Package.musicaPlugins.length === 0
                      ? qsTr("Musica's plugins folder is empty: choose a plugin's folder below.")
                      : qsTr("from Musica's plugins folder")
            }
        }

        ListView {
            id: list
            anchors.top: sideTop.bottom
            anchors.topMargin: Theme.get("Publisher.side.listTop", 12)
            anchors.bottom: sideButtons.top
            anchors.bottomMargin: Theme.get("Publisher.side.listBottom", 12)
            width: parent.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: Package.musicaPlugins
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool current: Package.folder === modelData.folder
                width: list.width
                height: Theme.get("Publisher.side.rowHeight", 56)
                color: current ? Theme.surfaceHigh
                       : rowMouse.containsMouse ? Qt.rgba(Theme.hover.r, Theme.hover.g, Theme.hover.b, Theme.get("Publisher.side.hoverOpacity", 0.06))
                       : "transparent"
                Column {
                    x: sideTop.x
                    width: parent.width - 2 * x
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        width: parent.width
                        text: row.modelData.name
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontField
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: row.modelData.id
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { app.say("", false); Package.open(row.modelData.folder) }
                }
            }
        }

        Column {
            id: sideButtons
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.get("Publisher.side.bottom", 24)
            x: sideTop.x
            spacing: Theme.get("Publisher.side.buttonSpacing", 12)
            PillButton { text: qsTr("choose a folder..."); onClicked: folderDialog.open() }
            PillButton { text: qsTr("open plugins folder"); onClicked: Package.showFolder("") }
        }
    }

    // ---- Right: the plugin ----
    Text {
        anchors.centerIn: page
        width: page.width - 2 * Theme.pageMargin
        visible: Package.folder === ""
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: qsTr("pick a plugin to publish it to Musica's plugin catalog.")
        color: Theme.textSecondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontField
    }

    Flickable {
        id: page
        anchors.left: side.right
        anchors.right: parent.right
        height: parent.height
        visible: Package.folder !== ""
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentHeight: column.height + Theme.get("Publisher.page.bottom", 48)

        Column {
            id: column
            x: Theme.pageMargin
            width: page.width - 2 * Theme.pageMargin
            topPadding: Theme.get("Publisher.page.top", 24)
            spacing: Theme.get("Publisher.page.spacing", 16)

            // Who it is
            Text {
                width: parent.width
                text: Package.version !== "" ? qsTr("%1 %2").arg(Package.name || Package.id).arg(Package.version)
                                             : (Package.name || Package.id)
                color: Theme.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontHeading
                elide: Text.ElideRight
            }
            Line {
                text: [Package.author !== "" ? qsTr("by %1").arg(Package.author) : "",
                       qsTr("id: %1").arg(Package.id),
                       Package.permissions.length > 0 ? qsTr("may: %1").arg(Package.permissions.join(", "))
                                                      : qsTr("asks for no permissions")].filter(s => s !== "").join(" · ")
            }
            Line { text: Package.description; color: Theme.textPrimary }
            Line { text: Package.folder; elide: Text.ElideMiddle; wrapMode: Text.NoWrap }
            Row {
                spacing: Theme.get("Publisher.buttonSpacing", 12)
                PillButton { text: qsTr("check again"); onClicked: { app.say("", false); Package.reload() } }
                PillButton { text: qsTr("show folder"); onClicked: Package.showFolder(Package.folder) }
            }

            // The checks
            SectionHeading { text: qsTr("checks"); topPadding: Theme.get("Publisher.section.top", 16) }
            Line {
                visible: Package.problems.length === 0
                text: qsTr("all good: the catalog will take it.")
                color: Theme.accent
                font.pixelSize: Theme.fontField
            }
            Repeater {
                model: Package.problems
                delegate: Line { required property string modelData; text: "✕  " + modelData; color: Theme.errorText; font.pixelSize: Theme.fontField }
            }
            Repeater {
                model: Package.warnings
                delegate: Line { required property string modelData; text: "!  " + modelData }
            }

            // The zip
            SectionHeading { text: qsTr("in the zip"); topPadding: Theme.get("Publisher.section.top", 16) }
            Grid {
                columns: 2
                columnSpacing: Theme.get("Publisher.files.columnSpacing", 24)
                rowSpacing: Theme.get("Publisher.files.rowSpacing", 4)
                Repeater {
                    model: [].concat(...Package.files.map(f => [Package.id + "/" + f.path, app.sizeText(f.size)]))
                    delegate: Text {
                        required property string modelData
                        text: modelData
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                    }
                }
            }
            Line {
                visible: Package.sha256 !== ""
                text: qsTr("%1.zip: %2, sha256 %3").arg(Package.id).arg(app.sizeText(Package.zipSize)).arg(Package.sha256)
            }

            // The catalog details
            SectionHeading { text: qsTr("catalog details"); topPadding: Theme.get("Publisher.section.top", 16) }
            Line { text: qsTr("What the catalog shows besides plugin.json. Remembered for this plugin.") }
            Repeater {
                model: [
                    { key: "license", label: qsTr("license"), hint: qsTr("an SPDX id: MIT, GPL-3.0-or-later, ...") },
                    { key: "homepage", label: qsTr("homepage"), hint: qsTr("by default, its folder in the catalog") },
                    { key: "screenshot", label: qsTr("screenshot"), hint: qsTr("optional: https://... a picture of it") },
                    { key: "musica", label: qsTr("needs Musica"), hint: qsTr("the oldest Musica it works with") },
                ]
                delegate: Row {
                    id: detail
                    required property var modelData
                    spacing: Theme.get("Publisher.detail.spacing", 16)
                    Text {
                        width: Theme.get("Publisher.detail.labelWidth", 160)
                        height: Theme.get("Field.height", 41)
                        verticalAlignment: Text.AlignVCenter
                        text: detail.modelData.label
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontField
                    }
                    Column {
                        spacing: Theme.get("Publisher.detail.hintSpacing", 4)
                        Field {
                            width: Math.min(Theme.get("Publisher.detail.fieldWidth", 560),
                                            column.width - Theme.get("Publisher.detail.labelWidth", 160) - detail.spacing)
                            text: Package[detail.modelData.key]
                            placeholderText: detail.modelData.hint
                            problem: Package.detailProblems[detail.modelData.key] || ""
                            onTextEdited: Package[detail.modelData.key] = text
                        }
                        Text {
                            visible: text !== ""
                            text: Package.detailProblems[detail.modelData.key] || ""
                            color: Theme.errorText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                    }
                }
            }

            // The entry
            SectionHeading { text: qsTr("catalog entry"); topPadding: Theme.get("Publisher.section.top", 16) }
            Line { text: qsTr("entries/%1.json in musica-org/plugins, beside the plugin's files in plugins/%1/. The catalog adds the zip's link and sha256 when it publishes it.").arg(Package.id) }
            Rectangle {
                width: parent.width
                height: entryText.implicitHeight + 2 * Theme.get("Publisher.entry.padding", 16)
                radius: Theme.get("Publisher.entry.radius", 12)
                color: Theme.surface
                TextEdit {
                    id: entryText
                    x: Theme.get("Publisher.entry.padding", 16)
                    y: x
                    width: parent.width - 2 * x
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    text: Package.entry
                    color: Theme.textPrimary
                    selectionColor: Theme.accent
                    selectedTextColor: Theme.textOnAccent
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                }
            }
            Row {
                spacing: Theme.get("Publisher.buttonSpacing", 12)
                PillButton {
                    text: qsTr("save zip...")
                    enabled: Package.sha256 !== "" && Package.problems.length === 0
                    onClicked: saveDialog.open()
                }
                PillButton {
                    text: qsTr("copy entry")
                    onClicked: {
                        entryText.selectAll()
                        entryText.copy()
                        entryText.deselect()
                        app.say(qsTr("the entry is copied."), false)
                    }
                }
            }
            Line {
                visible: app.message !== ""
                text: app.message
                color: app.messageIsError ? Theme.errorText : Theme.textPrimary
            }

            // Publishing: GitHub first
            SectionHeading { text: qsTr("publish"); topPadding: Theme.get("Publisher.section.top", 16) }
            Line {
                visible: GitHub.state === "signedOut" || GitHub.state === "starting"
                text: qsTr("Sign in with GitHub to publish: the catalog, musica-org/plugins, gets a pull request from you with the plugin's files and its entry, made from your copy (fork) of it. Once it's reviewed and merged, it's in Musica's \"get new plugins\". Musica Plugin Publisher only asks to work with public repositories, and forgets the sign-in when it closes.")
            }
            Column { // waiting for the code to be entered
                visible: GitHub.state === "waiting"
                width: parent.width
                spacing: Theme.get("Publisher.signIn.spacing", 12)
                Line { text: qsTr("Enter this code on GitHub (it's copied, and the page is open in your browser):") }
                TextEdit {
                    text: GitHub.userCode
                    readOnly: true
                    selectByMouse: true
                    color: Theme.textPrimary
                    selectionColor: Theme.accent
                    selectedTextColor: Theme.textOnAccent
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSection
                    font.letterSpacing: Theme.get("Publisher.signIn.codeSpacing", 4)
                }
                Line { text: qsTr("Waiting for you to approve it on %1...").arg(GitHub.verificationUri) }
            }
            Row { // signed in
                visible: GitHub.state === "signedIn"
                spacing: Theme.get("Publisher.signIn.spacing", 12)
                Image {
                    width: Theme.get("Publisher.signIn.avatar", 40)
                    height: width
                    sourceSize: Qt.size(width * 2, height * 2)
                    source: GitHub.avatarUrl
                    asynchronous: true
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: GitHub.displayName !== "" ? qsTr("signed in as %1 (%2)").arg(GitHub.displayName).arg(GitHub.login)
                                                    : qsTr("signed in as %1").arg(GitHub.login)
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontField
                }
            }
            Line {
                visible: GitHub.state === "failed"
                text: GitHub.error
                color: Theme.errorText
            }
            Row {
                spacing: Theme.get("Publisher.buttonSpacing", 12)
                PillButton {
                    visible: GitHub.state === "signedOut" || GitHub.state === "starting" || GitHub.state === "failed"
                    enabled: GitHub.state !== "starting"
                    accent: true
                    text: GitHub.state === "starting" ? qsTr("asking GitHub...") : qsTr("sign in with GitHub")
                    onClicked: GitHub.signIn()
                }
                PillButton {
                    visible: GitHub.state === "waiting"
                    text: qsTr("open the page again")
                    onClicked: GitHub.openVerificationPage()
                }
                PillButton {
                    visible: GitHub.state === "waiting"
                    text: qsTr("cancel")
                    onClicked: GitHub.cancel()
                }
                PillButton {
                    visible: GitHub.state === "signedIn"
                    text: qsTr("sign out")
                    onClicked: GitHub.signOut()
                }
            }
            Line {
                visible: GitHub.state === "signedIn" && !Package.publishing && Package.pullRequestUrl === ""
                text: Package.problems.length > 0 ? qsTr("Fix the problems in the checks above to publish it.")
                    : Object.keys(Package.detailProblems).length > 0 ? qsTr("Fix the catalog details above to publish it.")
                    : qsTr("Publishing opens a pull request in musica-org/plugins with plugins/%1/ and entries/%1.json. Publishing again updates it.").arg(Package.id)
            }
            PillButton {
                visible: GitHub.state === "signedIn"
                accent: true
                enabled: !Package.publishing && Package.problems.length === 0 && Package.sha256 !== ""
                         && Object.keys(Package.detailProblems).length === 0
                text: Package.publishing ? Package.publishStatus
                    : Package.pullRequestUrl !== "" ? qsTr("publish again") : qsTr("publish %1 %2").arg(Package.name).arg(Package.version)
                onClicked: Package.publish()
            }
            Line {
                visible: Package.publishError !== ""
                text: Package.publishError
                color: Theme.errorText
            }
            Line {
                visible: Package.pullRequestUrl !== ""
                color: Theme.textPrimary
                font.pixelSize: Theme.fontField
                textFormat: Text.StyledText
                linkColor: Theme.accent
                text: qsTr("Done: the pull request is <a href=\"%1\">%1</a>. It's in the catalog once it's reviewed and merged; to change it, fix the plugin and publish again.").arg(Package.pullRequestUrl)
                onLinkActivated: link => Qt.openUrlExternally(link)
                HoverHandler { cursorShape: parent.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose a plugin's folder")
        onAccepted: { app.say("", false); Package.open(selectedFolder) }
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Save the zip")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Zip files (*.zip)")]
        defaultSuffix: "zip"
        currentFolder: StandardPaths.writableLocation(StandardPaths.DownloadLocation)
        currentFile: currentFolder + "/" + Package.id + ".zip"
        onAccepted: {
            const error = Package.saveZip(selectedFile)
            app.say(error !== "" ? error : qsTr("saved %1").arg(decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, ""))),
                    error !== "")
        }
    }
}
