/* Zenys OS Lyptto - слайдове по време на инсталиране */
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
            Text { text: body; color: "#c9d6e8"; font.pixelSize: 17; wrapMode: Text.WordWrap; width: parent.width; lineHeight: 1.25 }
        }
    }

    ZSlide { heading: "Добре дошъл в Zenys OS Lyptto"; body: "Zenys за лаптопи: пести батерията, тъчпадът е готов за работа, а входът може да е с пръстов отпечатък. Докато копираме файловете, можеш да продължиш да ползваш компютъра." }
    ZSlide { heading: "Всичко нужно е вътре"; body: "Firefox за интернет, LibreOffice за документи и таблици, програми за снимки, музика и видео. Без реклами и без излишни неща." }
    ZSlide { heading: "Още приложения с един клик"; body: "Отвори „Магазин“ (Discover) и инсталирай хиляди безплатни програми от Flathub." }
    ZSlide { heading: "Сигурна и обновявана"; body: "Zenys OS е изградена върху Ubuntu 26.04 LTS и получава обновления за сигурност години напред." }

    function onActivate() { presentation.currentSlide = 0; }
    function onLeave() { }
}
