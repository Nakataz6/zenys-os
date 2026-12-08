// Zenys - екранът при влизане е същият като при стартиране (Plymouth): фон, логото на изданието
// и въртящият се кръг на същите места. Така зареждането изглежда като един екран, а не като няколко.
import QtQuick 2.15

Image {
    id: root
    readonly property string dir: "file:///usr/share/plymouth/themes/zenys-lyptto/"
    readonly property real k: Math.max(0.5, height / 1080)
    property int stage
    source: dir + "background.png"
    fillMode: Image.Stretch

    Image {
        source: root.dir + "zenys.png"
        width: 440 * root.k; height: 340 * root.k
        x: (root.width - width) / 2
        y: root.height * 0.50 - height / 2
        smooth: true
    }

    Image {
        id: spin
        source: root.dir + "spinner.png"
        width: sourceSize.width * root.k; height: sourceSize.height * root.k
        x: (root.width - width) / 2
        y: root.height * 0.80
        smooth: true
        RotationAnimator on rotation { from: 0; to: 360; duration: 1200; loops: Animation.Infinite }
    }
}
