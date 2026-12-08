// Zenys - екран при влизане: само фонът и лента, докато се зарежда работният плот.
// Зени и „Добре дошли“ се показват веднъж, при стартиране (Plymouth), за да не се повтарят.
import QtQuick 2.15

Image {
    id: root
    // същият тапет като на работния плот: влизането изглежда като плавно появяване на плота
    source: "file:///usr/share/wallpapers/ZenysLyptto/contents/images/1920x1080.jpg"
    fillMode: Image.PreserveAspectCrop
    property int stage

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
                GradientStop { position: 0; color: "#2dd4bf" }
                GradientStop { position: 1; color: "#6366f1" }
            }
            Behavior on width { NumberAnimation { duration: 300 } }
        }
    }
}
