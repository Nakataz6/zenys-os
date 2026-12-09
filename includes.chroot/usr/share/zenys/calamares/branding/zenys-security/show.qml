/* Zenys OS Lyppo Security - слайдове по време на инсталиране */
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
            Text { text: body; color: "#b7e4c7"; font.pixelSize: 17; wrapMode: Text.WordWrap; width: parent.width; lineHeight: 1.25 }
        }
    }

    ZSlide { heading: "Добре дошъл в Zenys OS Lyppo Security"; body: "Zenys за тестване на сигурността и защита: nmap, Wireshark, John, Hydra, Aircrack-ng, sqlmap, Nikto и Tor са готови още след инсталирането." }
    ZSlide { heading: "Още инструменти по групи"; body: "„Lyppo Security Инструменти“ слага с един клик цели групи: Wi-Fi, пароли, уеб, анализ и форензика, обратно инженерство, Metasploit." }
    ZSlide { heading: "Меню „Сигурност“"; body: "Всички инструменти са подредени в менюто по групи. Командите за терминала се отварят направо с помощта си, а терминалът е в зелено върху черно." }
    ZSlide { heading: "Само с разрешение"; body: "Използвай инструментите само върху свои системи и мрежи или с писмено разрешение от собственика. Неразрешеното проникване в чужди системи е престъпление." }
    ZSlide { heading: "Сигурна и обновявана"; body: "Zenys OS е изградена върху Ubuntu 26.04 LTS и получава обновления за сигурност години напред." }

    function onActivate() { presentation.currentSlide = 0; }
    function onLeave() { }
}
