// Zenys - екран при влизане: надпис „Zenys“, Зени зад него маха, „Добре дошли“
import QtQuick 2.15

Image {
    id: root
    source: "images/background.png"
    fillMode: Image.PreserveAspectCrop
    property int stage
    readonly property real k: Math.max(0.5, height / 1080)

    Item {
        id: group
        anchors.centerIn: parent
        width: title.width
        height: title.height

        // Зени: долната част е зад надписа
        Item {
            id: zeni
            width: body.width; height: body.height
            x: (group.width - width) / 2
            property real rise: 0
            property real bob: 0
            y: title.height * 0.42 - height * 0.80 + (1 - rise) * height * 0.55 + bob
            opacity: rise
            Image {
                id: arm
                source: "images/zeni-arm.png"
                width: sourceSize.width * root.k; height: sourceSize.height * root.k
                smooth: true
                x: body.width * 96 / 120 - width / 2
                y: body.height * 78 / 132 - height / 2
                rotation: -8
                SequentialAnimation on rotation {
                    loops: Animation.Infinite
                    PauseAnimation { duration: 600 }
                    SequentialAnimation {
                        loops: 4
                        NumberAnimation { to: -40; duration: 260; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 22; duration: 260; easing.type: Easing.InOutSine }
                    }
                    NumberAnimation { to: -8; duration: 300 }
                    PauseAnimation { duration: 2600 }
                }
            }
            Image {
                id: body
                source: blink.running && blink.shut ? "images/zeni-blink.png" : "images/zeni.png"
                width: sourceSize.width * root.k; height: sourceSize.height * root.k
                smooth: true
            }
            // показва се, маха 3 секунди и се прибира обратно зад надписа
            SequentialAnimation on rise {
                NumberAnimation { from: 0; to: 1; duration: 700; easing.type: Easing.OutBack }
                PauseAnimation { duration: 2300 }
                NumberAnimation { to: 0; duration: 500; easing.type: Easing.InCubic }
            }
            SequentialAnimation on bob {
                loops: Animation.Infinite
                PauseAnimation { duration: 700 }
                NumberAnimation { to: -6 * root.k; duration: 900; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0; duration: 900; easing.type: Easing.InOutSine }
            }
            Timer {
                id: blink
                property bool shut: false
                interval: 140; running: true; repeat: true
                property int n: 0
                onTriggered: { n = (n + 1) % 26; shut = (n === 25) }
            }
        }

        Image {
            id: title
            source: "images/zenys.png"
            width: sourceSize.width * root.k; height: sourceSize.height * root.k
            smooth: true
        }

        Image {
            id: welcome
            source: "images/welcome.png"
            width: sourceSize.width * root.k; height: sourceSize.height * root.k
            smooth: true
            x: (group.width - width) / 2
            y: title.height * 0.92 + shift
            property real shift: 18 * root.k
            opacity: 0
            SequentialAnimation {
                running: true
                PauseAnimation { duration: 800 }
                ParallelAnimation {
                    NumberAnimation { target: welcome; property: "opacity"; to: 1; duration: 600 }
                    NumberAnimation { target: welcome; property: "shift"; to: 0; duration: 600; easing.type: Easing.OutCubic }
                }
            }
        }
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.80
        width: 240; height: 4; radius: 2
        color: "#1d2c48"
        Rectangle {
            width: parent.width * Math.min(1, root.stage / 6)
            height: parent.height; radius: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#3b8cff" }
                GradientStop { position: 1; color: "#ff8c28" }
            }
            Behavior on width { NumberAnimation { duration: 300 } }
        }
    }
}
