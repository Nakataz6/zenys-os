// Zenys - екранът след паролата, като в Windows: фонът на екрана за вход, „Добре дошли“
// и въртящ се кръг, докато се зарежда работният плот. Логото се показва веднъж - при стартиране.
import QtQuick 2.15

Rectangle {
    id: root
    color: "#050807"
    readonly property string dir: "file:///usr/share/plymouth/themes/zenys-security/"
    readonly property real k: Math.max(0.5, height / 1080)
    property int stage

    Image {
        id: bg
        anchors.fill: parent
        // същият фон като на екрана за вход (според изданието)
        source: "file:///var/lib/zenys/login-background"
        fillMode: Image.PreserveAspectCrop
        onStatusChanged: if (status === Image.Error) source = root.dir + "background.png"
    }
    Rectangle { anchors.fill: parent; color: "#000"; opacity: 0.25 }

    Text {
        id: hello
        text: "Добре дошли"
        color: "white"
        font.pixelSize: 46 * root.k
        font.weight: Font.Light
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.46 - height / 2
        style: Text.Raised; styleColor: "#55000000"
    }

    Image {
        source: root.dir + "spinner.png"
        width: sourceSize.width * root.k; height: sourceSize.height * root.k
        anchors.horizontalCenter: parent.horizontalCenter
        y: hello.y + hello.height + 36 * root.k
        smooth: true
        RotationAnimator on rotation { from: 0; to: 360; duration: 1200; loops: Animation.Infinite }
    }
}
