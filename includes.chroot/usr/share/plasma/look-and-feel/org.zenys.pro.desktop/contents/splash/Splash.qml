// Zenys OS Pro - екран при влизане в десктопа
import QtQuick 2.15

Image {
    id: root
    source: "images/background.png"
    fillMode: Image.PreserveAspectCrop
    property int stage

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.08
        spacing: 4
        Image {
            id: logo
            source: "images/logo.png"
            anchors.horizontalCenter: parent.horizontalCenter
            SequentialAnimation on opacity {
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 0.6; duration: 900; easing.type: Easing.InOutQuad }
                NumberAnimation { from: 0.6; to: 1; duration: 900; easing.type: Easing.InOutQuad }
            }
        }
        Image { source: "images/title.png"; anchors.horizontalCenter: parent.horizontalCenter }
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.72
        width: 240; height: 4; radius: 2
        color: "#221d3d"
        Rectangle {
            width: parent.width * Math.min(1, root.stage / 6)
            height: parent.height; radius: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#8b5cf6" }
                GradientStop { position: 1; color: "#22d3ee" }
            }
            Behavior on width { NumberAnimation { duration: 300 } }
        }
    }
}
