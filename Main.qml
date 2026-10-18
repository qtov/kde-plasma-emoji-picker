import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: root
    width: 520
    height: 640
    visible: false
    title: "Emoji"
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "#111111"
    opacity: 0.98

    readonly property int basePx: Math.max(12, Qt.application.font.pixelSize || 12)
    readonly property int pxSm: Math.round(basePx * 0.95)
    readonly property int pxMd: Math.round(basePx * 1.10)
    readonly property int pxLg: Math.round(basePx * 1.55)
    readonly property int hField: Math.round(basePx * 2.8)
    readonly property int hRow: Math.round(basePx * 2.6)

    readonly property bool haveKdotool: Sys.haveKdotool
    readonly property bool haveWlCopy: Sys.haveWlCopy
    readonly property bool haveYdotool: Sys.haveYdotool

    property string queued: ""
    property bool allowAutoClose: false

    function queueEmoji(emoji) {
        if (emoji) queued += emoji
    }

    function popEmoji() {
        if (queued.length > 0) queued = Sys.popLastGrapheme(queued)
    }

    function showPicker() {
        allowAutoClose = false
        queued = ""
        search.text = ""
        EmojiModel.setFilter("")
        list.currentIndex = 0
        Sys.capturePrevWindowAsync()
        Sys.positionOnActiveScreen(root)
        root.visible = true
        root.raise()
        root.requestActivate()
        search.forceActiveFocus()
    }

    function hidePicker() {
        allowAutoClose = false
        root.visible = false
        queued = ""
        search.text = ""
        EmojiModel.setFilter("")
        list.currentIndex = 0
        if (Sys.isSingleShot) {
            Qt.quit()
        }
    }

    function pasteQueueAndClose() {
        if (queued.length > 0) {
            root.visible = false
            Sys.pasteQueue(queued)
        }
        hidePicker()
    }

    onActiveChanged: {
        if (root.active) {
            allowAutoClose = true
            search.forceActiveFocus()
        } else if (allowAutoClose && root.visible) {
            focusLostTimer.restart()
        }
    }

    Timer {
        id: focusLostTimer
        interval: 80
        onTriggered: {
            if (root.visible && allowAutoClose && !root.active) {
                hidePicker()
            }
        }
    }

    Connections {
        target: Sys
        function onShowRequested() { root.showPicker() }
        function onHideRequested() { root.hidePicker() }
        function onToggleRequested() {
            if (root.visible) root.hidePicker()
            else root.showPicker()
        }
    }

    Component.onCompleted: {
        if (!Sys.isDaemonOnly) {
            root.showPicker()
        }
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: function(ev) {
            if (ev.key === Qt.Key_Q && (ev.modifiers & Qt.ControlModifier)) {
                if (ev.modifiers & Qt.ShiftModifier) Qt.quit()
                else hidePicker()
                ev.accepted = true
            }
            if (ev.key === Qt.Key_Escape) {
                if ((ev.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0) hidePicker()
                else pasteQueueAndClose()
                ev.accepted = true
            }
            if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                if (list.currentIndex >= 0 && list.count > 0) queueEmoji(EmojiModel.getEmoji(list.currentIndex))
                ev.accepted = true
            }
            if (ev.key === Qt.Key_Backspace) { popEmoji(); ev.accepted = true }
            if (ev.key === Qt.Key_Down) { list.currentIndex = Math.min(list.currentIndex + 1, list.count - 1); ev.accepted = true }
            if (ev.key === Qt.Key_Up) { list.currentIndex = Math.max(list.currentIndex - 1, 0); ev.accepted = true }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: hField
                radius: 12; color: "#1c1c1c"; border.color: "#2a2a2a"
                TextField {
                    id: search
                    focus: true
                    width: parent.width
                    placeholderText: "Search..."
                    font.pixelSize: pxMd; color: "white"
                    leftPadding: 14; rightPadding: 14
                    background: Item {}
                    onTextChanged: { EmojiModel.setFilter(text); list.currentIndex = 0 }
                    Keys.onPressed: function(ev) {
                        if ((ev.modifiers & Qt.ShiftModifier) && ev.key === Qt.Key_Backspace || (ev.modifiers & Qt.ControlModifier) && ev.key === Qt.Key_W) {
                            popEmoji(); ev.accepted = true
                        }
                        if ((ev.modifiers & Qt.ControlModifier) && ev.key === Qt.Key_U) {
                            queued = ""; ev.accepted = true
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: hField
                radius: 10; color: "#151515"; border.color: "#2a2a2a"
                RowLayout {
                    anchors.fill: parent; anchors.margins: 10
                    Text { text: "Queue:"; color: "#888888"; font.pixelSize: pxSm }
                    Text { text: queued; color: "white"; font.pixelSize: pxLg; elide: Text.ElideRight; Layout.fillWidth: true }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; model: EmojiModel; currentIndex: 0
                delegate: Rectangle {
                    width: list.width; height: hRow; radius: 8
                    color: (index === list.currentIndex) ? "#2a2a2a" : "transparent"
                    MouseArea {
                        anchors.fill: parent
                        onClicked: list.currentIndex = index
                        onDoubleClicked: queueEmoji(model.emoji)
                    }
                    Text {
                        id: emojiTxt
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: pxLg * 2
                        text: model.emoji
                        font.pixelSize: pxLg
                        color: "white"
                    }
                    Text {
                        anchors.left: emojiTxt.right
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: model.label
                        font.pixelSize: pxMd
                        color: "white"
                        elide: Text.ElideRight
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: "Enter = add to queue   Shift+Backspace | Ctrl+w = remove last emoji"
                    color: "#888888"
                    font.pixelSize: pxSm
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: "Ctrl+u = clear emoji queue"
                    color: "#888888"
                    font.pixelSize: pxSm
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: "Esc = paste & close   Shift+Esc | Ctrl+q = close"
                    color: "#888888"
                    font.pixelSize: pxSm
                    elide: Text.ElideRight
                }
            }
        }
    }
}
