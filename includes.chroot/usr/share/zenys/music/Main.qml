// Zenys Музика - интерфейс
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    width: 1180; height: 740
    minimumWidth: 860; minimumHeight: 560
    visible: true
    title: player.hasTrack ? player.track.title + " – Zenys Музика" : "Zenys Музика"
    color: c.bg
    font.family: "Noto Sans"
    font.pixelSize: 14

    QtObject {
        id: c
        readonly property color bg: "#070d1d"
        readonly property color side: "#0a1226"
        readonly property color panel: "#0f1932"
        readonly property color hover: "#16244a"
        readonly property color line: Qt.rgba(0.59, 0.7, 1, 0.12)
        readonly property color text: "#eef3ff"
        readonly property color dim: "#9fb0d6"
        readonly property color gold: "#f6bd3c"
        readonly property color gold2: "#ffdd7a"
        readonly property color blue: "#2f7bff"
    }

    property bool nowOpen: false
    property string page: lib.mode

    function fmt(ms) {
        if (!ms || ms < 0) return "0:00"
        var s = Math.floor(ms / 1000)
        return Math.floor(s / 60) + ":" + ("0" + (s % 60)).slice(-2)
    }
    function hue(str) {
        var h = 0
        for (var i = 0; i < str.length; i++) h = (h * 31 + str.charCodeAt(i)) % 360
        return h / 360
    }

    // ---------- икони (собствени, векторни) ----------
    component Icon: Item {
        id: ic
        property string d: ""      // запълнени форми
        property string s: ""      // линии
        property color color: c.text
        property real sw: 2
        implicitWidth: 24; implicitHeight: 24
        Canvas {
            id: cv
            anchors.fill: parent
            renderTarget: Canvas.Image
            antialiasing: true
            onPaint: {
                var g = getContext("2d")
                g.reset()
                g.scale(width / 24, height / 24)
                g.fillStyle = ic.color
                g.strokeStyle = ic.color
                g.lineWidth = ic.sw
                g.lineCap = "round"; g.lineJoin = "round"
                if (ic.d) { g.beginPath(); g.path = ic.d; g.fill() }
                if (ic.s) { g.beginPath(); g.path = ic.s; g.stroke() }
            }
            Connections { target: ic; function onColorChanged() { cv.requestPaint() } function onDChanged() { cv.requestPaint() } function onSChanged() { cv.requestPaint() } }
            onWidthChanged: requestPaint()
        }
    }
    readonly property var ico: ({
        play: "M8 5 L19 12 L8 19 Z",
        pause: "M7 5 h3.5 v14 h-3.5 Z M13.5 5 h3.5 v14 h-3.5 Z",
        next: "M5 5 L14.5 12 L5 19 Z M16 5 h2.6 v14 h-2.6 Z",
        prev: "M19 5 L9.5 12 L19 19 Z M5.4 5 h2.6 v14 h-2.6 Z",
        heart: "M12 20.5 C5 15.6 2.5 12.6 2.5 8.9 C2.5 6.1 4.6 4 7.2 4 C9.2 4 10.9 5.1 12 6.8 C13.1 5.1 14.8 4 16.8 4 C19.4 4 21.5 6.1 21.5 8.9 C21.5 12.6 19 15.6 12 20.5 Z",
        shuffle: "M3 7 h3.5 C11 7 13 17 17.5 17 H21 M3 17 h3.5 C8.3 17 9.6 15.5 10.7 13.6 M13.3 10.4 C14.4 8.5 15.7 7 17.5 7 H21 M18 4 l3 3 l-3 3 M18 14 l3 3 l-3 3",
        repeat: "M4 12 V9.5 C4 7.6 5.6 6 7.5 6 H19 M16 3 l3 3 l-3 3 M20 12 v2.5 C20 16.4 18.4 18 16.5 18 H5 M8 21 l-3 -3 l3 -3",
        vol: "M3.5 9 h4 l5 -4 v14 l-5 -4 h-4 Z",
        volw: "M16 8.5 C17.9 10.4 17.9 13.6 16 15.5 M18.6 6 C21.8 9.3 21.8 14.7 18.6 18",
        mute: "M16 9 l5 6 M21 9 l-5 6",
        search: "M10.5 4 C14.1 4 17 6.9 17 10.5 C17 14.1 14.1 17 10.5 17 C6.9 17 4 14.1 4 10.5 C4 6.9 6.9 4 10.5 4 Z M15.5 15.5 L20 20",
        note: "M9 18 C9 19.7 7.7 21 6 21 C4.3 21 3 19.7 3 18 C3 16.3 4.3 15 6 15 C6.7 15 7.4 15.2 8 15.6 V5.2 L20 3 V15.5 C20 17.2 18.7 18.5 17 18.5 C15.3 18.5 14 17.2 14 15.5 C14 13.8 15.3 12.5 17 12.5 C17.7 12.5 18.4 12.7 19 13.1 V6.9 L9 8.6 Z",
        songs: "M4 6 h11 M4 12 h11 M4 18 h7 M18 5 v10 M18 15 C18 16.7 16.9 18 15.5 18 C14.1 18 13 16.9 13 15.5",
        album: "M12 3 C17 3 21 7 21 12 C21 17 17 21 12 21 C7 21 3 17 3 12 C3 7 7 3 12 3 Z M12 9.5 C13.4 9.5 14.5 10.6 14.5 12 C14.5 13.4 13.4 14.5 12 14.5 C10.6 14.5 9.5 13.4 9.5 12 C9.5 10.6 10.6 9.5 12 9.5 Z",
        dir: "M3 7.5 C3 6.4 3.9 5.5 5 5.5 H9 L11 7.5 H19 C20.1 7.5 21 8.4 21 9.5 V17 C21 18.1 20.1 19 19 19 H5 C3.9 19 3 18.1 3 17 Z",
        folder: "M3 7.5 C3 6.4 3.9 5.5 5 5.5 H9 L11 7.5 H19 C20.1 7.5 21 8.4 21 9.5 V17 C21 18.1 20.1 19 19 19 H5 C3.9 19 3 18.1 3 17 Z M12 10.5 v5.5 M9.2 13.2 h5.6",
        down: "M6 9 l6 6 l6 -6",
        refresh: "M20 12 C20 16.4 16.4 20 12 20 C8.6 20 5.8 17.9 4.6 15 M4 12 C4 7.6 7.6 4 12 4 C15.4 4 18.2 6.1 19.4 9 M20 4 v5 h-5 M4 20 v-5 h5",
        back: "M15 5 l-7 7 l7 7",
        x: "M6 6 L18 18 M18 6 L6 18"
    })

    // ---------- обложка: истинска или красив градиент с нота ----------
    component Cover: Item {
        id: cov
        property string src: ""
        property string seed: ""
        property real radius: 10
        Rectangle {
            id: ph
            anchors.fill: parent
            radius: cov.radius
            visible: img.status !== Image.Ready
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0; color: Qt.hsla(hue(cov.seed), 0.65, 0.45, 1) }
                GradientStop { position: 1; color: Qt.hsla((hue(cov.seed) + 0.12) % 1, 0.7, 0.22, 1) }
            }
            Icon { anchors.centerIn: parent; width: parent.width * 0.42; height: width; d: ico.note; color: Qt.rgba(1, 1, 1, 0.75) }
        }
        Image {
            id: img
            anchors.fill: parent
            source: cov.src ? "file://" + cov.src : ""
            sourceSize.width: 512; sourceSize.height: 512
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true; mipmap: true
            visible: status === Image.Ready
        }
    }

    component IconButton: AbstractButton {
        id: ib
        property string d: ""
        property string s: ""
        property color tint: c.text
        property real size: 22
        property bool active: false
        property real sw: 2
        implicitWidth: 40; implicitHeight: 40
        hoverEnabled: true
        background: Rectangle { radius: width / 2; color: ib.down ? Qt.rgba(1,1,1,0.14) : ib.hovered ? Qt.rgba(1,1,1,0.08) : "transparent" }
        contentItem: Item {
            Icon { anchors.centerIn: parent; width: ib.size; height: ib.size; d: ib.d; s: ib.s; sw: ib.sw; color: ib.active ? c.gold : ib.tint }
            Rectangle { visible: ib.active; width: 4; height: 4; radius: 2; color: c.gold; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 2 }
        }
        ToolTip.visible: hovered && ToolTip.text !== ""
        ToolTip.delay: 600
    }

    component Seek: Slider {
        id: sk
        property color fill: c.gold
        implicitHeight: 20
        background: Rectangle {
            x: sk.leftPadding; y: sk.topPadding + sk.availableHeight / 2 - height / 2
            width: sk.availableWidth; height: sk.hovered || sk.pressed ? 6 : 4; radius: 3
            color: Qt.rgba(1, 1, 1, 0.14)
            Rectangle { width: sk.visualPosition * parent.width; height: parent.height; radius: 3
                gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: c.blue } GradientStop { position: 1; color: sk.fill } } }
        }
        handle: Rectangle {
            x: sk.leftPadding + sk.visualPosition * (sk.availableWidth - width); y: sk.topPadding + sk.availableHeight / 2 - height / 2
            width: 14; height: 14; radius: 7; color: "white"
            scale: sk.hovered || sk.pressed ? 1 : 0
            Behavior on scale { NumberAnimation { duration: 120 } }
        }
    }

    // анимирани „еквалайзерни“ чертички до песента, която свири
    component Eq: Row {
        spacing: 2
        property bool on: false
        Repeater {
            model: 3
            Rectangle {
                width: 3; radius: 1.5; color: c.gold
                anchors.bottom: parent.bottom
                height: 4
                SequentialAnimation on height {
                    running: parent.on; loops: Animation.Infinite
                    NumberAnimation { to: 14; duration: 260 + index * 90 }
                    NumberAnimation { to: 4; duration: 260 + index * 70 }
                }
            }
        }
    }

    FolderDialog {
        id: folderDlg
        title: "Избери папка с музика"
        onAccepted: lib.addFolder(selectedFolder.toString())
    }

    // ---------- оформление ----------
    Item {
        anchors.fill: parent

        // Странично меню
        Rectangle {
            id: side
            width: 230; color: c.side
            anchors { top: parent.top; bottom: bar.top; left: parent.left }
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: c.line }

            ColumnLayout {
                anchors.fill: parent; anchors.margins: 16; spacing: 4
                RowLayout {
                    spacing: 10; Layout.bottomMargin: 18; Layout.topMargin: 4
                    Rectangle {
                        width: 38; height: 38; radius: 19
                        gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0.3; color: c.blue } GradientStop { position: 1; color: "#ffa53a" } }
                        Icon { anchors.centerIn: parent; width: 20; height: 20; d: ico.note; color: "#0b1226" }
                    }
                    Column {
                        Label { text: "Zenys"; color: c.text; font.pixelSize: 17; font.bold: true }
                        Label { text: "Музика"; color: c.gold; font.pixelSize: 13; font.weight: Font.DemiBold }
                    }
                }
                Repeater {
                    model: [
                        { id: "songs", name: "Песни", icon: ico.songs },
                        { id: "albums", name: "Албуми", icon: ico.album },
                        { id: "favs", name: "Любими", icon: "", fill: ico.heart }
                    ]
                    delegate: AbstractButton {
                        id: nb
                        Layout.fillWidth: true; implicitHeight: 42
                        hoverEnabled: true
                        property bool sel: page === modelData.id || (modelData.id === "albums" && page === "album")
                        onClicked: { lib.setMode(modelData.id); search.text = "" }
                        background: Rectangle {
                            radius: 10
                            color: nb.sel ? Qt.rgba(0.96, 0.74, 0.24, 0.14) : nb.hovered ? c.hover : "transparent"
                            Rectangle { visible: nb.sel; width: 3; height: 20; radius: 2; color: c.gold; anchors.verticalCenter: parent.verticalCenter }
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            Item { width: 2 }
                            Icon { width: 20; height: 20; s: modelData.icon; d: modelData.fill || ""; color: nb.sel ? c.gold : c.dim }
                            Label { text: modelData.name; color: nb.sel ? c.text : c.dim; font.weight: nb.sel ? Font.DemiBold : Font.Normal; Layout.fillWidth: true }
                            Label { visible: modelData.id === "favs" && lib.favCount > 0; text: lib.favCount; color: c.dim; font.pixelSize: 12 }
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Label { text: "ПАПКИ С МУЗИКА"; color: c.dim; font.pixelSize: 11; font.letterSpacing: 1; Layout.topMargin: 8 }
                Repeater {
                    model: lib.folders
                    delegate: RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        Icon { width: 16; height: 16; s: ico.dir; sw: 1.6; color: c.dim }
                        Label { text: modelData.split("/").pop() || modelData; color: c.dim; font.pixelSize: 13; elide: Text.ElideMiddle; Layout.fillWidth: true
                            ToolTip.visible: fma.containsMouse; ToolTip.text: modelData
                            MouseArea { id: fma; anchors.fill: parent; hoverEnabled: true } }
                        IconButton { implicitWidth: 26; implicitHeight: 26; size: 14; s: ico.x; tint: c.dim; visible: lib.folders.length > 1; onClicked: lib.removeFolder(modelData); ToolTip.text: "Премахни папката" }
                    }
                }
                AbstractButton {
                    id: addb
                    Layout.fillWidth: true; implicitHeight: 40; Layout.topMargin: 6
                    hoverEnabled: true
                    onClicked: folderDlg.open()
                    background: Rectangle { radius: 10; color: addb.hovered ? c.hover : "transparent"; border.color: c.line }
                    contentItem: RowLayout {
                        spacing: 10
                        Item { width: 4 }
                        Icon { width: 18; height: 18; s: ico.folder; color: c.gold }
                        Label { text: "Добави папка"; color: c.text; Layout.fillWidth: true }
                    }
                }
            }
        }

        // Основна част
        Item {
            id: main
            anchors { top: parent.top; bottom: bar.top; left: side.right; right: parent.right }

            // Горна лента: заглавие и търсене
            RowLayout {
                id: head
                anchors { top: parent.top; left: parent.left; right: parent.right; margins: 24 }
                height: 52; spacing: 14
                IconButton { visible: page === "album"; d: ""; s: ico.back; onClicked: lib.setMode("albums"); ToolTip.text: "Назад към албумите" }
                Column {
                    Layout.fillWidth: true
                    Label {
                        text: page === "albums" ? "Албуми" : page === "favs" ? "Любими" : page === "album" ? lib.albumTitle : "Песни"
                        color: c.text; font.pixelSize: 28; font.bold: true; elide: Text.ElideRight; width: parent.width
                    }
                    Label {
                        text: lib.scanning ? "Търся музика… " + lib.progress + "%" :
                              page === "albums" ? lib.albums.length + " албума" : lib.view.length + (lib.view.length === 1 ? " песен" : " песни")
                        color: c.dim; font.pixelSize: 13
                    }
                }
                Rectangle {
                    Layout.preferredWidth: 280; height: 40; radius: 20
                    color: c.panel; border.color: search.activeFocus ? c.gold : c.line
                    visible: page !== "albums"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 8; spacing: 8
                        Icon { width: 18; height: 18; s: ico.search; color: c.dim }
                        TextField {
                            id: search
                            Layout.fillWidth: true
                            placeholderText: "Търси песен, изпълнител, албум"
                            placeholderTextColor: c.dim
                            color: c.text
                            background: null
                            onTextChanged: lib.setFilter(text)
                        }
                    }
                }
                IconButton { s: ico.refresh; tint: c.dim; onClicked: lib.rescan(); ToolTip.text: "Търси нова музика" }
            }

            // Бутони „Пусни“ и „Разбъркай“
            RowLayout {
                id: actions
                anchors { top: head.bottom; left: parent.left; margins: 24; topMargin: 14 }
                spacing: 10
                visible: page !== "albums" && lib.view.length > 0
                Button {
                    id: playAll
                    text: "Пусни всички"
                    onClicked: player.playList(lib.view, 0)
                    contentItem: RowLayout { spacing: 8; Icon { width: 16; height: 16; d: ico.play; color: "#2a1700" } Label { text: playAll.text; color: "#2a1700"; font.bold: true } }
                    background: Rectangle { implicitHeight: 40; implicitWidth: 150; radius: 20
                        gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: c.gold2 } GradientStop { position: 1; color: c.gold } }
                        opacity: playAll.down ? 0.8 : 1 }
                }
                Button {
                    id: shufAll
                    text: "Разбъркай"
                    onClicked: player.playShuffled(lib.view)
                    contentItem: RowLayout { spacing: 8; Icon { width: 16; height: 16; s: ico.shuffle; color: c.text } Label { text: shufAll.text; color: c.text } }
                    background: Rectangle { implicitHeight: 40; implicitWidth: 140; radius: 20; color: shufAll.hovered ? c.hover : "transparent"; border.color: c.line }
                }
            }

            // Списък с песни
            ListView {
                id: list
                anchors { top: actions.visible ? actions.bottom : head.bottom; topMargin: 14; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 14; rightMargin: 14 }
                visible: page !== "albums" && lib.view.length > 0
                clip: true
                model: lib.view
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                header: RowLayout {
                    width: list.width; height: 34; spacing: 14
                    Label { text: "#"; color: c.dim; Layout.preferredWidth: 30; horizontalAlignment: Text.AlignHCenter; Layout.leftMargin: 10 }
                    Label { text: "ЗАГЛАВИЕ"; color: c.dim; font.pixelSize: 11; font.letterSpacing: 1; Layout.fillWidth: true; Layout.leftMargin: 52 }
                    Label { text: "АЛБУМ"; color: c.dim; font.pixelSize: 11; font.letterSpacing: 1; Layout.preferredWidth: list.width * 0.25; visible: list.width > 700 }
                    Label { text: "⏱"; color: c.dim; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
                    Item { Layout.preferredWidth: 40 }
                }
                delegate: AbstractButton {
                    id: row
                    width: list.width; height: 60
                    hoverEnabled: true
                    property bool cur: player.path === modelData.path
                    onDoubleClicked: player.playList(lib.view, index)
                    onClicked: if (!cur) player.playList(lib.view, index); else player.toggle()
                    background: Rectangle { radius: 10; color: row.cur ? Qt.rgba(0.96, 0.74, 0.24, 0.10) : row.hovered ? c.hover : "transparent" }
                    contentItem: RowLayout {
                        spacing: 14
                        Item {
                            Layout.preferredWidth: 30; Layout.fillHeight: true; Layout.leftMargin: 10
                            Label { anchors.centerIn: parent; visible: !row.cur && !row.hovered; text: index + 1; color: c.dim }
                            Icon { anchors.centerIn: parent; width: 16; height: 16; visible: row.hovered && !(row.cur && player.playing); d: ico.play; color: c.text }
                            Eq { anchors.centerIn: parent; height: 14; visible: row.cur && !(row.hovered); on: player.playing }
                            Icon { anchors.centerIn: parent; width: 16; height: 16; visible: row.cur && row.hovered && player.playing; d: ico.pause; color: c.text }
                        }
                        Cover { Layout.preferredWidth: 42; Layout.preferredHeight: 42; src: modelData.cover; seed: modelData.albumKey; radius: 6 }
                        Column {
                            Layout.fillWidth: true; spacing: 2
                            Label { text: modelData.title; color: row.cur ? c.gold : c.text; font.weight: Font.DemiBold; elide: Text.ElideRight; width: parent.width }
                            Label { text: modelData.artist || "Неизвестен изпълнител"; color: c.dim; font.pixelSize: 13; elide: Text.ElideRight; width: parent.width }
                        }
                        Label { text: modelData.album; color: c.dim; font.pixelSize: 13; elide: Text.ElideRight; Layout.preferredWidth: list.width * 0.25; visible: list.width > 700 }
                        Label { text: fmt(modelData.duration); color: c.dim; font.pixelSize: 13; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
                        IconButton {
                            implicitWidth: 36; implicitHeight: 36; size: 18
                            d: modelData.fav ? ico.heart : ""; s: modelData.fav ? "" : ico.heart; sw: 1.8
                            tint: modelData.fav ? "#ff5c7a" : c.dim
                            opacity: modelData.fav || row.hovered ? 1 : 0
                            onClicked: lib.toggleFav(modelData.path)
                            ToolTip.text: modelData.fav ? "Махни от любими" : "Добави в любими"
                        }
                    }
                }
            }

            // Албуми
            GridView {
                id: grid
                anchors { top: head.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 18; rightMargin: 10 }
                visible: page === "albums" && lib.albums.length > 0
                clip: true
                model: lib.albums
                property int cols: Math.max(2, Math.floor(width / 200))
                cellWidth: width / cols; cellHeight: cellWidth + 58
                ScrollBar.vertical: ScrollBar {}
                delegate: AbstractButton {
                    id: al
                    width: grid.cellWidth; height: grid.cellHeight
                    hoverEnabled: true
                    onClicked: lib.openAlbum(modelData.key)
                    contentItem: Column {
                        spacing: 8
                        Item {
                            width: al.width - 18; height: width
                            Cover { id: alc; anchors.fill: parent; src: modelData.cover; seed: modelData.key; radius: 14
                                scale: al.hovered ? 1.03 : 1; Behavior on scale { NumberAnimation { duration: 160 } } }
                            Rectangle {
                                width: 46; height: 46; radius: 23
                                anchors { right: parent.right; bottom: parent.bottom; margins: 10 }
                                gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: c.gold2 } GradientStop { position: 1; color: c.gold } }
                                opacity: al.hovered ? 1 : 0; Behavior on opacity { NumberAnimation { duration: 140 } }
                                Icon { anchors.centerIn: parent; width: 20; height: 20; d: ico.play; color: "#2a1700" }
                                MouseArea { anchors.fill: parent; onClicked: { lib.openAlbum(modelData.key); player.playList(lib.view, 0) } }
                            }
                        }
                        Label { text: modelData.album; color: c.text; font.weight: Font.DemiBold; elide: Text.ElideRight; width: al.width - 18 }
                        Label { text: (modelData.artist || "Различни изпълнители") + " · " + modelData.count; color: c.dim; font.pixelSize: 13; elide: Text.ElideRight; width: al.width - 18 }
                    }
                }
            }

            // Празно състояние
            Column {
                anchors.centerIn: parent
                spacing: 14
                width: Math.min(440, parent.width - 60)
                visible: !lib.scanning && ((page === "albums" && lib.albums.length === 0) || (page !== "albums" && lib.view.length === 0))
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 110; height: 110; radius: 55
                    gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0.3; color: c.blue } GradientStop { position: 1; color: "#ffa53a" } }
                    Icon { anchors.centerIn: parent; width: 52; height: 52; d: ico.note; color: "#0b1226" }
                    SequentialAnimation on scale { loops: Animation.Infinite; NumberAnimation { to: 1.06; duration: 900; easing.type: Easing.InOutSine } NumberAnimation { to: 1; duration: 900; easing.type: Easing.InOutSine } }
                }
                Label {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                    color: c.text; font.pixelSize: 20; font.bold: true
                    text: search.text ? "Нищо не намерих за „" + search.text + "“" : page === "favs" ? "Още нямаш любими песни" : "Още няма музика"
                }
                Label {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: c.dim
                    text: search.text ? "Пробвай с друга дума." :
                          page === "favs" ? "Натисни сърчицето до песен, за да я добавиш тук." :
                          "Сложи песни в папка „" + (lib.folders[0] || "").split("/").pop() + "“ или добави друга папка. Можеш и да пуснеш файлове тук с мишката."
                }
                Button {
                    id: emptyAdd
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: !search.text && page !== "favs"
                    text: "Добави папка с музика"
                    onClicked: folderDlg.open()
                    contentItem: Label { text: emptyAdd.text; color: "#2a1700"; font.bold: true; horizontalAlignment: Text.AlignHCenter }
                    background: Rectangle { implicitHeight: 44; implicitWidth: 230; radius: 22
                        gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: c.gold2 } GradientStop { position: 1; color: c.gold } } }
                }
            }
            BusyIndicator { anchors.centerIn: parent; running: lib.scanning && lib.count === 0; visible: running }
        }

        // ---------- лента на плейъра отдолу ----------
        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 96
            color: "#0b1430"
            Rectangle { width: parent.width; height: 1; color: c.line }

            // мини визуализатор зад лентата
            Row {
                anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                spacing: 3
                Repeater {
                    model: 32
                    Rectangle {
                        width: (bar.width - 31 * 3) / 32; radius: 2
                        anchors.bottom: parent.bottom
                        height: 2 + (player.levels[index] || 0) * 46
                        color: Qt.rgba(0.96, 0.74, 0.24, 0.10)
                    }
                }
            }

            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 18; anchors.rightMargin: 18; spacing: 18

                // текуща песен
                RowLayout {
                    Layout.preferredWidth: 300; Layout.maximumWidth: 300; spacing: 12
                    AbstractButton {
                        implicitWidth: 60; implicitHeight: 60
                        enabled: player.hasTrack
                        onClicked: nowOpen = true
                        contentItem: Cover { src: player.track.cover || ""; seed: player.track.albumKey || "zenys"; radius: 8 }
                        ToolTip.visible: hovered && player.hasTrack; ToolTip.text: "Отвори „Сега свири“"
                    }
                    Column {
                        Layout.fillWidth: true; spacing: 3
                        Label { text: player.hasTrack ? player.track.title : "Нищо не свири"; color: c.text; font.weight: Font.DemiBold; elide: Text.ElideRight; width: parent.width }
                        Label { text: player.hasTrack ? (player.track.artist || "Неизвестен изпълнител") : "Избери песен"; color: c.dim; font.pixelSize: 13; elide: Text.ElideRight; width: parent.width }
                    }
                    IconButton {
                        visible: player.hasTrack; size: 18
                        property bool fv: player.hasTrack && lib.favCount >= 0 && lib.isFav(player.path)
                        d: fv ? ico.heart : ""; s: fv ? "" : ico.heart; sw: 1.8; tint: fv ? "#ff5c7a" : c.dim
                        onClicked: lib.toggleFav(player.path)
                    }
                }

                // управление
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 4
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter; spacing: 10
                        IconButton { s: ico.shuffle; size: 18; active: player.shuffle; tint: c.dim; onClicked: player.toggleShuffle(); ToolTip.text: player.shuffle ? "Разбъркване: вкл." : "Разбъркване: изкл." }
                        IconButton { d: ico.prev; size: 20; onClicked: player.previous(); ToolTip.text: "Предишна" }
                        AbstractButton {
                            id: pb
                            implicitWidth: 50; implicitHeight: 50
                            onClicked: player.toggle()
                            scale: pb.down ? 0.92 : 1
                            Behavior on scale { NumberAnimation { duration: 90 } }
                            background: Rectangle { radius: 25
                                gradient: Gradient { orientation: Gradient.Vertical; GradientStop { position: 0; color: c.gold2 } GradientStop { position: 1; color: c.gold } } }
                            contentItem: Item { Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: player.playing ? 0 : 1; width: 22; height: 22; d: player.playing ? ico.pause : ico.play; color: "#2a1700" } }
                        }
                        IconButton { d: ico.next; size: 20; onClicked: player.next(); ToolTip.text: "Следваща" }
                        IconButton {
                            s: ico.repeat; size: 18; active: player.repeat > 0; tint: c.dim
                            onClicked: player.cycleRepeat()
                            ToolTip.text: player.repeat === 2 ? "Повтаряй тази песен" : player.repeat === 1 ? "Повтаряй всички" : "Без повтаряне"
                            Label { visible: player.repeat === 2; text: "1"; color: c.gold; font.pixelSize: 9; font.bold: true; anchors.centerIn: parent }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true; Layout.maximumWidth: 640; Layout.alignment: Qt.AlignHCenter; spacing: 10
                        Label { text: fmt(seek.pressed ? seek.value : player.position); color: c.dim; font.pixelSize: 12; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight }
                        Seek {
                            id: seek
                            Layout.fillWidth: true
                            from: 0; to: Math.max(1, player.duration)
                            value: pressed ? value : player.position
                            onMoved: if (!pressed) player.seek(value)
                            onPressedChanged: if (!pressed) player.seek(value)
                        }
                        Label { text: fmt(player.duration); color: c.dim; font.pixelSize: 12; Layout.preferredWidth: 40 }
                    }
                }

                // сила на звука
                RowLayout {
                    Layout.preferredWidth: 200; spacing: 6
                    IconButton {
                        id: vbtn
                        property real last: 0.7
                        size: 20
                        d: ico.vol; s: player.volume < 0.01 ? ico.mute : ico.volw; tint: c.dim
                        onClicked: { if (player.volume > 0.01) { last = player.volume; player.volume = 0 } else player.volume = last }
                        ToolTip.text: "Без звук"
                    }
                    Seek { Layout.fillWidth: true; from: 0; to: 1; value: player.volume; onMoved: player.volume = value; fill: c.gold2 }
                    IconButton { s: ico.down; size: 18; rotation: 180; tint: c.dim; enabled: player.hasTrack; onClicked: nowOpen = true; ToolTip.text: "Сега свири" }
                }
            }
        }

        // ---------- „Сега свири“ на цял екран ----------
        Item {
            id: now
            anchors.fill: parent
            visible: opacity > 0
            opacity: nowOpen ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 260 } }
            y: nowOpen ? 0 : 40
            Behavior on y { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

            Rectangle { anchors.fill: parent; color: c.bg }
            Image {
                id: bgImg
                anchors.fill: parent
                source: (player.track.coverRaw || player.track.cover) ? "file://" + (player.track.coverRaw || player.track.cover) : ""
                fillMode: Image.PreserveAspectCrop
                sourceSize.width: 256; sourceSize.height: 256
                visible: false
            }
            MultiEffect {
                anchors.fill: parent; source: bgImg
                visible: bgImg.status === Image.Ready
                blurEnabled: true; blur: 1.0; blurMax: 64; saturation: 0.3
                opacity: 0.55
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(0.03, 0.05, 0.11, 0.55) }
                    GradientStop { position: 1; color: Qt.rgba(0.03, 0.05, 0.11, 0.95) }
                }
            }
            MouseArea { anchors.fill: parent }   // не пуска кликове към списъка отдолу

            IconButton { anchors { top: parent.top; left: parent.left; margins: 18 } s: ico.down; size: 26; onClicked: nowOpen = false; ToolTip.text: "Затвори" }
            Label { anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: 28 } text: "СЕГА СВИРИ"; color: c.dim; font.pixelSize: 12; font.letterSpacing: 2 }

            Item {
                id: stage
                anchors { top: parent.top; topMargin: 70; horizontalCenter: parent.horizontalCenter }
                width: Math.min(parent.width - 80, parent.height - 300, 520); height: width

                // кръгъл визуализатор около обложката
                Repeater {
                    model: 64
                    Rectangle {
                        property real lv: player.levels[index % 32] || 0
                        width: 5; radius: 2.5
                        height: 6 + lv * stage.width * 0.17
                        x: stage.width / 2 - width / 2
                        y: stage.width / 2 - stage.width * 0.36 - height
                        color: Qt.hsla(0.11 - lv * 0.06, 0.95, 0.55 + lv * 0.15, 0.85)
                        transform: Rotation { origin.x: 2.5; origin.y: stage.width * 0.36 + height; angle: index * 360 / 64 }
                    }
                }
                // сияние, което пулсира с басите
                Rectangle {
                    anchors.centerIn: parent
                    width: stage.width * 0.56; height: width; radius: width / 2
                    color: c.gold; opacity: 0.18 + player.bass * 0.35
                    scale: 1 + player.bass * 0.12
                    layer.enabled: true
                    layer.effect: MultiEffect { blurEnabled: true; blur: 1; blurMax: 48 }
                }
                Cover {
                    id: bigCover
                    anchors.centerIn: parent
                    width: stage.width * 0.5; height: width
                    radius: 18
                    src: player.track.cover || ""; seed: player.track.albumKey || "zenys"
                    scale: 1 + player.bass * 0.04
                }
            }

            ColumnLayout {
                anchors { top: stage.bottom; topMargin: 6; horizontalCenter: parent.horizontalCenter }
                width: Math.min(parent.width - 80, 600)
                spacing: 6
                Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: player.track.title || ""; color: c.text; font.pixelSize: 26; font.bold: true; elide: Text.ElideRight }
                Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: (player.track.artist || "Неизвестен изпълнител") + (player.track.album ? " · " + player.track.album : ""); color: c.dim; font.pixelSize: 15; elide: Text.ElideRight }
                RowLayout {
                    Layout.fillWidth: true; Layout.topMargin: 10; spacing: 10
                    Label { text: fmt(player.position); color: c.dim; font.pixelSize: 12 }
                    Seek { Layout.fillWidth: true; from: 0; to: Math.max(1, player.duration); value: pressed ? value : player.position; onPressedChanged: if (!pressed) player.seek(value) }
                    Label { text: fmt(player.duration); color: c.dim; font.pixelSize: 12 }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter; spacing: 18
                    IconButton { s: ico.shuffle; size: 20; active: player.shuffle; tint: c.dim; onClicked: player.toggleShuffle() }
                    IconButton { d: ico.prev; size: 26; implicitWidth: 52; implicitHeight: 52; onClicked: player.previous() }
                    AbstractButton {
                        id: bigPlay
                        implicitWidth: 68; implicitHeight: 68
                        onClicked: player.toggle()
                        scale: bigPlay.down ? 0.92 : 1
                        background: Rectangle { radius: 34
                            gradient: Gradient { GradientStop { position: 0; color: c.gold2 } GradientStop { position: 1; color: c.gold } } }
                        contentItem: Item { Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: player.playing ? 0 : 2; width: 30; height: 30; d: player.playing ? ico.pause : ico.play; color: "#2a1700" } }
                    }
                    IconButton { d: ico.next; size: 26; implicitWidth: 52; implicitHeight: 52; onClicked: player.next() }
                    IconButton { s: ico.repeat; size: 20; active: player.repeat > 0; tint: c.dim; onClicked: player.cycleRepeat()
                        Label { visible: player.repeat === 2; text: "1"; color: c.gold; font.pixelSize: 9; font.bold: true; anchors.centerIn: parent } }
                }
            }
        }

        // известия
        Rectangle {
            id: toast
            property string msg: ""
            anchors { horizontalCenter: parent.horizontalCenter; bottom: bar.top; bottomMargin: 16 }
            width: tl.implicitWidth + 32; height: 40; radius: 20
            color: "#1b2a4f"; border.color: Qt.rgba(0.96, 0.74, 0.24, 0.5)
            opacity: 0; visible: opacity > 0
            Label { id: tl; anchors.centerIn: parent; text: toast.msg; color: c.text }
            Behavior on opacity { NumberAnimation { duration: 200 } }
            Timer { id: toastT; interval: 3000; onTriggered: toast.opacity = 0 }
            Connections { target: player; function onMessage(m) { toast.msg = m; toast.opacity = 1; toastT.restart() } }
        }

        // пускане на файлове и папки с мишката
        DropArea {
            anchors.fill: parent
            onDropped: function (drop) {
                var files = []
                for (var i = 0; i < drop.urls.length; i++) {
                    var u = drop.urls[i].toString()
                    if (/\.(mp3|flac|ogg|oga|opus|m4a|aac|wav|wma|aiff?|ape|mka|webm)$/i.test(u)) files.push(u)
                    else lib.addFolder(u)
                }
                if (files.length) player.playUrls(files)
            }
        }
    }

    // клавиши
    Shortcut { sequence: "Space"; enabled: !search.activeFocus; onActivated: player.toggle() }
    Shortcut { sequence: "Ctrl+Right"; onActivated: player.next() }
    Shortcut { sequence: "Ctrl+Left"; onActivated: player.previous() }
    Shortcut { sequence: "Ctrl+F"; onActivated: search.forceActiveFocus() }
    Shortcut { sequence: "Escape"; onActivated: nowOpen = false }
}
