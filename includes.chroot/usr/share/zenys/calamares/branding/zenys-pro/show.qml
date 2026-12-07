/* Zenys OS Pro - слайдове по време на инсталиране */
import QtQuick 2.15
import calamares.slideshow 1.0

Presentation {
    id: presentation

    function nextSlide() { presentation.goToNextSlide(); }
    Timer {
        id: advanceTimer
        interval: 9000
        running: presentation.activatedInCalamares
        repeat: true
        onTriggered: nextSlide()
    }

    component ZSlide: Slide {
        property string heading
        property string body
        Image { anchors.fill: parent; source: "slide-bg.png"; fillMode: Image.PreserveAspectCrop }
        Column {
            anchors.left: parent.left; anchors.leftMargin: parent.width * 0.08
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.55; spacing: 18
            Image { source: "logo.png"; width: 72; height: 72 }
            Text { text: heading; color: "white"; font.pixelSize: 30; font.bold: true; wrapMode: Text.WordWrap; width: parent.width }
            Text { text: body; color: "#d4cff5"; font.pixelSize: 17; wrapMode: Text.WordWrap; width: parent.width; lineHeight: 1.25 }
        }
    }

    ZSlide { heading: "Добре дошъл в Zenys OS Pro"; body: "Системата за работа и програмиране. Докато копираме файловете, можеш да продължиш да ползваш компютъра." }
    ZSlide { heading: "Готова за код"; body: "Git, компилатори за C и C++, CMake, GDB, Python и Node.js са вътре. VS Code, Docker и Arduino IDE се слагат сами при първото включване с интернет." }
    ZSlide { heading: "Резервни копия и криптиране"; body: "Timeshift пази моментни снимки на системата, а Kup – копия на файловете. Дискът може да се криптира още при инсталирането." }
    ZSlide { heading: "Zenys Pro Инструменти"; body: "От менюто отвори „Zenys Pro Инструменти“ и сложи или махни програмите за разработка с един клик." }

    function onActivate() { presentation.currentSlide = 0; }
    function onLeave() { }
}
