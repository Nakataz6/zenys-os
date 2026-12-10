// Zenys Update Center (тестова версия) - интерфейс
// Цветовете са на Zenys OS Lite: нощно синьо (Zenys Dark) с оранжев акцент 255,138,101.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 760; height: 680
    minimumWidth: 620; minimumHeight: 560
    visible: true
    title: "Zenys Update Center"
    color: c.bg
    font.family: "Noto Sans"
    font.pixelSize: 14

    QtObject {
        id: c
        readonly property color bg: "#090f1c"
        readonly property color panel: "#0d1525"
        readonly property color card: "#141e32"
        readonly property color hover: "#1b2945"
        readonly property color line: Qt.rgba(0.59, 0.7, 1, 0.12)
        readonly property color text: "#eef3ff"
        readonly property color dim: "#9fb0d6"
        readonly property color accent: "#ff8a65"
        readonly property color accent2: "#ffb199"
        readonly property color ok: "#4ade80"
        readonly property color bad: "#f87171"
        readonly property color blue: "#3b8cff"
    }

    readonly property bool busy: upd.state === "working" || upd.state === "checking"

    function sizeText(b) {
        if (!b) return ""
        return b > 1048576 ? (b / 1048576).toFixed(1) + " MB" : Math.max(1, Math.round(b / 1024)) + " KB"
    }

    component Card: Rectangle {
        color: c.card
        radius: 14
        border.color: c.line
        border.width: 1
    }

    component ZButton: Rectangle {
        id: zb
        property string text: ""
        property bool primary: false
        property bool enabledBtn: true
        signal clicked()
        implicitHeight: 42
        implicitWidth: lbl.implicitWidth + 40
        radius: 10
        opacity: enabledBtn ? 1 : 0.45
        color: primary ? (ma.pressed ? Qt.darker(c.accent, 1.15) : ma.containsMouse ? c.accent2 : c.accent)
                       : (ma.containsMouse ? c.hover : "transparent")
        border.color: primary ? "transparent" : c.line
        border.width: 1
        Behavior on color { ColorAnimation { duration: 120 } }
        Text {
            id: lbl
            anchors.centerIn: parent
            text: zb.text
            color: zb.primary ? "#1a0e08" : c.text
            font.pixelSize: 14; font.weight: Font.DemiBold
        }
        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: zb.enabledBtn ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: if (zb.enabledBtn) zb.clicked()
        }
    }

    component ZCheck: RowLayout {
        id: zc
        property bool checked: false
        property string text: ""
        property string hint: ""
        property bool enabledBox: true
        signal toggled(bool v)
        spacing: 12
        opacity: enabledBox ? 1 : 0.5
        Rectangle {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 2
            width: 20; height: 20; radius: 6
            color: zc.checked ? c.accent : "transparent"
            border.color: zc.checked ? c.accent : c.dim
            border.width: 1.5
            Text { anchors.centerIn: parent; text: "✓"; visible: zc.checked; color: "#1a0e08"; font.pixelSize: 13; font.bold: true }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (zc.enabledBox) zc.toggled(!zc.checked) }
        }
        ColumnLayout {
            spacing: 2
            Layout.fillWidth: true
            Text { text: zc.text; color: c.text; font.pixelSize: 14; Layout.fillWidth: true; wrapMode: Text.WordWrap
                   MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (zc.enabledBox) zc.toggled(!zc.checked) } }
            Text { text: zc.hint; visible: text !== ""; color: c.dim; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }

    // ---------- горна лента
    Rectangle {
        id: head
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 92
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#101b34" }
            GradientStop { position: 1; color: "#1a1830" }
        }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: c.line }
        RowLayout {
            anchors { fill: parent; leftMargin: 26; rightMargin: 26 }
            spacing: 16
            Image {
                source: logoUrl
                visible: logoUrl !== ""
                Layout.preferredWidth: 48; Layout.preferredHeight: 48
                sourceSize: Qt.size(96, 96)
                smooth: true
            }
            ColumnLayout {
                spacing: 2
                RowLayout {
                    spacing: 10
                    Text { text: "Zenys Update Center"; color: c.text; font.pixelSize: 22; font.weight: Font.Bold }
                    Rectangle {
                        radius: 9; height: 20; width: betaTxt.implicitWidth + 16
                        color: Qt.rgba(1, 0.54, 0.4, 0.15)
                        border.color: Qt.rgba(1, 0.54, 0.4, 0.5)
                        Text { id: betaTxt; anchors.centerIn: parent; text: "ТЕСТОВА ВЕРСИЯ"; color: c.accent2; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.8 }
                    }
                }
                Text { text: "Актуализации на " + upd.product + " направо от GitHub"; color: c.dim; font.pixelSize: 13 }
            }
            Item { Layout.fillWidth: true }
            ZButton {
                text: upd.state === "checking" ? "Проверявам…" : "Провери отново"
                enabledBtn: !win.busy
                onClicked: upd.check()
            }
        }
    }

    // ---------- съдържание
    Flickable {
        id: flick
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom }
        contentHeight: col.implicitHeight + 48
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: col
            x: 26; y: 24
            width: flick.width - 52
            spacing: 18

            // ---- версии
            Card {
                Layout.fillWidth: true
                implicitHeight: verRow.implicitHeight + 44
                RowLayout {
                    id: verRow
                    anchors { fill: parent; margins: 22 }
                    spacing: 18
                    ColumnLayout {
                        spacing: 4
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Text { text: "ИНСТАЛИРАНА СЕГА"; color: c.dim; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 1 }
                        Text { text: upd.currentVersion; color: c.text; font.pixelSize: 34; font.weight: Font.Bold }
                        Text { text: (upd.codename ? "„" + upd.codename + "“ · " : "") + (upd.edition || "Zenys OS")
                               color: c.dim; font.pixelSize: 13 }
                        Text { text: "zenys-desktop " + (upd.currentPkg || "–"); color: c.dim; opacity: 0.7; font.pixelSize: 11; font.family: "monospace" }
                    }
                    Text {
                        text: "→"
                        color: upd.state === "available" ? c.accent : c.dim
                        font.pixelSize: 30
                        Layout.alignment: Qt.AlignVCenter
                    }
                    ColumnLayout {
                        spacing: 4
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Text { text: "НАЙ-НОВА В GITHUB"; color: c.dim; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 1 }
                        Text {
                            text: upd.state === "checking" || upd.state === "idle" ? "…" : (upd.newVersion || "–")
                            color: upd.state === "available" ? c.accent : c.text
                            font.pixelSize: 34; font.weight: Font.Bold
                        }
                        Text { text: upd.releaseName ? upd.releaseName + (upd.releaseDate ? " · " + upd.releaseDate : "") : " "
                               color: c.dim; font.pixelSize: 13; elide: Text.ElideRight; Layout.fillWidth: true }
                        Text { text: upd.newPkg ? "zenys-desktop " + upd.newPkg + (upd.sizeBytes ? " · " + sizeText(upd.sizeBytes) : "") : " "
                               color: c.dim; opacity: 0.7; font.pixelSize: 11; font.family: "monospace" }
                    }
                }
            }

            // ---- състояние, бутон и прогрес
            Card {
                Layout.fillWidth: true
                implicitHeight: stCol.implicitHeight + 44
                ColumnLayout {
                    id: stCol
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
                    spacing: 14

                    RowLayout {
                        spacing: 12
                        Layout.fillWidth: true
                        Rectangle {
                            id: dot
                            width: 12; height: 12; radius: 6
                            Layout.alignment: Qt.AlignVCenter
                            color: upd.state === "uptodate" || (upd.state === "done") ? c.ok
                                 : upd.state === "error" ? c.bad
                                 : upd.state === "available" ? c.accent : c.blue
                            SequentialAnimation on opacity {
                                running: win.busy; loops: Animation.Infinite
                                NumberAnimation { to: 0.3; duration: 600 }
                                NumberAnimation { to: 1; duration: 600 }
                                onStopped: dot.opacity = 1
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: c.text; font.pixelSize: 17; font.weight: Font.DemiBold
                            text: upd.live ? "Това е live сесия от флашка"
                                : upd.state === "checking" ? "Проверявам за нова версия…"
                                : upd.state === "uptodate" ? "Zenys OS е актуална ✅"
                                : upd.state === "available" ? (upd.newPkg && upd.newPkg !== upd.currentPkg
                                        ? "Има нова версия на Zenys OS"
                                        : "Има обновления на програмите (" + upd.ubuntuUpdates + ")")
                                : upd.state === "working" ? (upd.testMode ? "Пробна проверка…" : "Актуализирам…")
                                : upd.state === "done" ? (upd.testMode ? "Пробният режим приключи" : "Готово")
                                : upd.state === "error" ? "Нещо не стана"
                                : "Zenys Update Center"
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: upd.state === "error" ? "#fecaca" : c.dim
                        font.pixelSize: 13
                        visible: text !== ""
                        text: upd.live ? "Инсталирай Zenys OS на диска и актуализирай оттам."
                            : upd.state === "working" || upd.state === "checking" ? upd.status
                            : upd.message
                    }

                    // прогрес
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: upd.state === "working" || (upd.state === "done" && !upd.testMode)
                        Rectangle {
                            Layout.fillWidth: true
                            height: 10; radius: 5
                            color: Qt.rgba(1, 1, 1, 0.07)
                            Rectangle {
                                height: parent.height; radius: 5
                                width: Math.max(10, parent.width * upd.percent / 100)
                                Behavior on width { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: "#ff7043" }
                                    GradientStop { position: 1; color: c.accent2 }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Repeater {
                                model: [["backup", "Резервно копие", 0], ["refresh", "Проверка", 10],
                                        ["download", "Изтегляне", 26], ["install", "Инсталиране", 60], ["finish", "Готово", 96]]
                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: index === 0 ? Text.AlignLeft : index === 4 ? Text.AlignRight : Text.AlignHCenter
                                    text: modelData[1]
                                    font.pixelSize: 11
                                    font.weight: upd.phase === modelData[0] ? Font.Bold : Font.Normal
                                    color: upd.percent >= modelData[2] && upd.phase !== "auth" ? c.accent2 : c.dim
                                }
                            }
                            Text { text: Math.round(upd.percent) + "%"; color: c.text; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.leftMargin: 8 }
                        }
                    }

                    // опции
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        visible: upd.state === "available" || upd.state === "uptodate" || upd.state === "error"
                                 || (upd.state === "done" && upd.testMode)
                        Rectangle { Layout.fillWidth: true; height: 1; color: c.line }
                        ZCheck {
                            Layout.fillWidth: true
                            text: "Обнови и програмите от Ubuntu" + (upd.ubuntuUpdates ? " (" + upd.ubuntuUpdates + " чакат)" : "")
                            hint: "Firefox, LibreOffice, ядрото и останалото. Без отметка се обновява само Zenys."
                            checked: upd.withSystem
                            onToggled: v => upd.withSystem = v
                        }
                        ZCheck {
                            Layout.fillWidth: true
                            text: "Пробен режим – само покажи какво ще се смени"
                            hint: "Нищо не се изтегля и не се инсталира."
                            checked: upd.testMode
                            onToggled: v => upd.testMode = v
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: !upd.live && upd.state !== "working" && upd.state !== "checking"
                        ZButton {
                            primary: true
                            visible: !(upd.state === "done" && !upd.testMode)
                            text: upd.testMode ? "Пробна проверка" : "Изтегли и инсталирай"
                            enabledBtn: upd.state === "available" || upd.testMode || upd.state === "error"
                            onClicked: upd.install()
                        }
                        ZButton {
                            text: "Рестартирай сега"
                            visible: upd.state === "done" && upd.rebootNeeded && !upd.testMode
                            onClicked: upd.reboot()
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "🛡 Преди всяка промяна се прави резервно копие"
                            color: c.dim; font.pixelSize: 12
                            visible: !upd.testMode && upd.state !== "done"
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: upd.backup !== "" && upd.state !== "working"
                        text: "Резервно копие: " + upd.backup
                        color: c.dim; font.pixelSize: 12; font.family: "monospace"
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }

            // ---- какво ще се смени (пробен режим / след инсталиране)
            Card {
                Layout.fillWidth: true
                visible: upd.changes.length > 0
                implicitHeight: chCol.implicitHeight + 40
                ColumnLayout {
                    id: chCol
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 8
                    Text { text: (upd.testMode ? "Ще се обновят " : "Обновени ") + upd.changes.length + " пакета"
                           color: c.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Repeater {
                        model: upd.changes.slice(0, 40)
                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: modelData.name; color: modelData.name === "zenys-desktop" ? c.accent2 : c.text; font.pixelSize: 12; font.family: "monospace"; Layout.fillWidth: true; elide: Text.ElideRight }
                            Text { text: (modelData.from || "ново") + "  →  " + modelData.to; color: c.dim; font.pixelSize: 12; font.family: "monospace" }
                        }
                    }
                    Text { visible: upd.changes.length > 40; text: "… и още " + (upd.changes.length - 40); color: c.dim; font.pixelSize: 12 }
                }
            }

            // ---- бележки към изданието
            Card {
                Layout.fillWidth: true
                visible: upd.notes !== ""
                implicitHeight: nCol.implicitHeight + 40
                ColumnLayout {
                    id: nCol
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "Какво ново"; color: c.text; font.pixelSize: 15; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        Text {
                            text: "Виж в GitHub ↗"; color: c.accent2; font.pixelSize: 13
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: upd.openUrl(upd.releasesPage) }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: upd.notes
                        textFormat: Text.MarkdownText
                        wrapMode: Text.WordWrap
                        color: c.dim; font.pixelSize: 13
                        onLinkActivated: link => upd.openUrl(link)
                    }
                }
            }

            // ---- предишни актуализации и връщане
            Card {
                Layout.fillWidth: true
                visible: upd.history.length > 0
                implicitHeight: hCol.implicitHeight + 40
                ColumnLayout {
                    id: hCol
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Text { text: "Предишни актуализации"; color: c.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Text { text: "Ако нещо не е наред след актуализация, върни настройките на Zenys от резервното копие."
                           color: c.dim; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Repeater {
                        model: upd.history
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: modelData.date; color: c.text; font.pixelSize: 13; Layout.preferredWidth: 140 }
                            Text { text: modelData.from === modelData.to ? modelData.to : modelData.from + " → " + modelData.to
                                   color: c.dim; font.pixelSize: 13; Layout.fillWidth: true }
                            ZButton {
                                text: "Възстанови"
                                implicitHeight: 32
                                enabledBtn: !win.busy
                                onClicked: confirm.ask(modelData.id, modelData.date)
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------- потвърждение за връщане
    Popup {
        id: confirm
        property string ident: ""
        property string when: ""
        function ask(i, d) { ident = i; when = d; open() }
        anchors.centerIn: parent
        width: 440
        modal: true
        padding: 24
        background: Rectangle { color: c.card; radius: 14; border.color: c.line }
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: 14
            Text { text: "Да върна ли настройките?"; color: c.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: c.dim; font.pixelSize: 13
                text: "Настройките на Zenys и версията на системата ще станат както бяха на " + confirm.when
                      + ". Файловете, паролите и потребителите ти не се пипат."
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                ZButton { text: "Отказ"; onClicked: confirm.close() }
                ZButton { text: "Възстанови"; primary: true; onClicked: { confirm.close(); upd.restore(confirm.ident) } }
            }
        }
    }
}
