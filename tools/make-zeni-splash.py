#!/usr/bin/env python3
"""Екраните при стартиране със Зени: надпис „Zenys“, Зени зад него маха и „Добре дошли“.

Прави картинките и скриптовете за Plymouth (зареждане) и KSplash (влизане
в десктопа) за Home и Pro. Пуска се след make-artwork.py и make-artwork-pro.py.

Употреба: python3 tools/make-zeni-splash.py
Нужно: python3-pil, cairosvg (pip install cairosvg)
"""
import io
import os

import cairosvg
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "includes.chroot")
FONT_TITLE = "/usr/share/fonts/opentype/inter/InterDisplay-Bold.otf"
FONT_TEXT = "/usr/share/fonts/opentype/inter/InterDisplay-SemiBold.otf"
SCALE = 2.4            # Зени за екран 1080 реда: около 300 точки висок

EDITIONS = {
    "home": dict(
        g1="#2a74ff", g2="#ffa53a", arm="#ffa53a", arm2="#2a74ff", brow="#ffd27a",
        lid1="#2a6ef0", lid2="#3f78e8", glow=(255, 170, 60), welcome=(255, 214, 130),
        dot=(140, 185, 255),
        plymouth="usr/share/plymouth/themes/zenys", script="zenys.script",
        ksplash="usr/share/plasma/look-and-feel/org.zenys.desktop/contents/splash",
        bar=("#3b8cff", "#ff8c28"), track="#1d2c48", avatar_bg=("#13213f", "#0a1120"),
        avatar="usr/share/zenys/avatar.png"),
    "pro": dict(
        g1="#8b5cf6", g2="#22d3ee", arm="#22d3ee", arm2="#8b5cf6", brow="#c4b5fd",
        lid1="#7c4dee", lid2="#6d5cf0", glow=(139, 92, 246), welcome=(165, 243, 252),
        dot=(34, 211, 238),
        plymouth="usr/share/plymouth/themes/zenys-pro", script="zenys-pro.script",
        ksplash="usr/share/plasma/look-and-feel/org.zenys.pro.desktop/contents/splash",
        bar=("#8b5cf6", "#22d3ee"), track="#251d48", avatar_bg=("#231a44", "#0e0b1a"),
        avatar="usr/share/zenys/avatar-pro.png"),
}

# Зени от сайта (viewBox 0 0 120 132), без махащата ръка и без сянката
BODY = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 120 132" width="{w}" height="{h}">
<defs>
<linearGradient id="zg" x1="0" y1="0" x2="1" y2="1"><stop offset=".35" stop-color="{g1}"/><stop offset="1" stop-color="{g2}"/></linearGradient>
<radialGradient id="zs" cx=".35" cy=".3" r=".6"><stop offset="0" stop-color="#fff" stop-opacity=".45"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient>
</defs>
<path d="M30 112q-2 12 10 12h8v-10zM90 112q2 12-10 12h-8v-10z" fill="#0b1226"/>
<path d="M24 80q-14 6-14 20" stroke="{arm2}" stroke-width="8" stroke-linecap="round" fill="none"/>
<circle cx="60" cy="72" r="44" fill="url(#zg)"/>
<circle cx="60" cy="72" r="44" fill="url(#zs)"/>
<path d="M44 34q16-14 32 0" stroke="{brow}" stroke-width="4" stroke-linecap="round" fill="none" opacity=".9"/>
{eyes}
<circle cx="34" cy="84" r="5" fill="#ff7a8a" opacity=".55"/><circle cx="86" cy="84" r="5" fill="#ff7a8a" opacity=".55"/>
<path d="M50 86q10 9 20 0" stroke="#0b1226" stroke-width="3.5" stroke-linecap="round" fill="none"/>
<path d="M50 96h20l-20 12h20" stroke="#0b1226" stroke-width="4" stroke-linecap="round" stroke-linejoin="round" fill="none" opacity=".75"/>
</svg>'''
EYES_OPEN = '''<ellipse cx="45" cy="64" rx="11" ry="13" fill="#fff"/><circle cx="45" cy="66" r="6" fill="#0b1226"/><circle cx="47" cy="62" r="2" fill="#fff"/>
<ellipse cx="75" cy="64" rx="11" ry="13" fill="#fff"/><circle cx="75" cy="66" r="6" fill="#0b1226"/><circle cx="77" cy="62" r="2" fill="#fff"/>'''
EYES_SHUT = '''<ellipse cx="45" cy="64" rx="11" ry="13" fill="{lid1}"/><path d="M36 66q9 6 18 0" stroke="#0b1226" stroke-width="3" stroke-linecap="round" fill="none"/>
<ellipse cx="75" cy="64" rx="11" ry="13" fill="{lid2}"/><path d="M66 66q9 6 18 0" stroke="#0b1226" stroke-width="3" stroke-linecap="round" fill="none"/>'''
# Ръката: рамото (96,78) е точно в центъра, за да се върти около него
ARM = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="66 48 60 60" width="{s}" height="{s}">
<path d="M96 78q16-6 18-22" stroke="{arm}" stroke-width="8" stroke-linecap="round" fill="none"/></svg>'''


def svg_png(svg):
    return Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg.encode()))).convert("RGBA")


def save(img, *parts):
    path = os.path.join(INC, *parts)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)


def glow_text(text, font, size, fill, glow, pad=40, shadow=True):
    f = ImageFont.truetype(font, size)
    tmp = ImageDraw.Draw(Image.new("RGBA", (1, 1)))
    x0, y0, x1, y1 = tmp.textbbox((0, 0), text, font=f)
    w, h = x1 - x0 + 2 * pad, y1 - y0 + 2 * pad
    base = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    txt = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(txt).text((pad - x0, pad - y0), text, font=f, fill=fill + (255,))
    a = txt.split()[3]
    if shadow:   # тъмна сянка, за да се чете върху Зени
        sh = Image.new("RGBA", (w, h), (2, 4, 12, 0))
        sh.putalpha(a.filter(ImageFilter.GaussianBlur(9)).point(lambda v: min(255, int(v * 1.6))))
        base = Image.alpha_composite(base, sh)
    gl = Image.new("RGBA", (w, h), glow + (0,))
    gl.putalpha(a.filter(ImageFilter.GaussianBlur(18)).point(lambda v: int(v * 0.8)))
    base = Image.alpha_composite(base, gl)
    return Image.alpha_composite(base, txt)


PLYMOUTH = r'''# Zenys - екран при стартиране: надпис „Zenys“, Зени зад него маха, „Добре дошли“
sw = Window.GetWidth(); sh = Window.GetHeight();
Window.SetBackgroundTopColor(0.024, 0.04, 0.08);
Window.SetBackgroundBottomColor(0.024, 0.04, 0.08);
k = sh / 1080;
if (k < 0.5) k = 0.5;

bg = Sprite(Image("background.png").Scale(sw, sh));
bg.SetZ(-100);

body_img = Image("zeni.png");
body_img = body_img.Scale(body_img.GetWidth() * k, body_img.GetHeight() * k);
blink_img = Image("zeni-blink.png");
blink_img = blink_img.Scale(blink_img.GetWidth() * k, blink_img.GetHeight() * k);
arm_img = Image("zeni-arm.png");
arm_img = arm_img.Scale(arm_img.GetWidth() * k, arm_img.GetHeight() * k);
title_img = Image("zenys.png");
title_img = title_img.Scale(title_img.GetWidth() * k, title_img.GetHeight() * k);
wel_img = Image("welcome.png");
wel_img = wel_img.Scale(wel_img.GetWidth() * k, wel_img.GetHeight() * k);

bw = body_img.GetWidth(); bh = body_img.GetHeight();
aw = arm_img.GetWidth();
ty = sh * 0.50 - title_img.GetHeight() / 2;
# Зени стои зад надписа: долната част на тялото е скрита зад „Zenys“
zx = sw / 2 - bw / 2;
zy = ty + title_img.GetHeight() * 0.42 - bh * 0.80;
# рамото е в (96,78) от 120x132
shx = zx + bw * 96 / 120; shy = zy + bh * 78 / 132;

body = Sprite(body_img); body.SetZ(10);
arm = Sprite(arm_img); arm.SetZ(9);
title = Sprite(title_img);
title.SetPosition(sw / 2 - title_img.GetWidth() / 2, ty, 20);
wel = Sprite(wel_img);
wel.SetPosition(sw / 2 - wel_img.GetWidth() / 2, ty + title_img.GetHeight() * 0.92, 20);
wel.SetOpacity(0);

dim = Image("dot0.png"); lit = Image("dot1.png");
for (i = 0; i < 5; i++) {
    dots[i] = Sprite(dim);
    dots[i].SetPosition(sw / 2 - 60 + i * 26, sh * 0.80, 10);
}

t = 0;
fun refresh_cb() {
    t++;
    # 1) Зени изскача иззад надписа
    rise = t / 30;
    if (rise > 1) rise = 1;
    e = 1 - (1 - rise) * (1 - rise) * (1 - rise);
    bob = Math.Sin(t / 18) * 4 * k;
    if (t < 30) bob = 0;
    oy = (1 - e) * bh * 0.55 + bob;
    body.SetPosition(zx, zy + oy, 10);
    body.SetOpacity(e);
    # мига от време на време
    ph = Math.Int(t / 6) - Math.Int(t / 150) * 25;
    if (ph == 20) body.SetImage(blink_img); else body.SetImage(body_img);
    # 2) маха с ръка, после почива и пак маха
    cyc = t - Math.Int(t / 300) * 300;
    ang = 0;
    if (t > 28 && cyc < 130) ang = Math.Sin(t / 5) * 0.55;
    if (t <= 28) ang = 0;
    arm.SetImage(arm_img.Rotate(ang - 0.15));
    arm.SetPosition(shx - aw / 2, shy - aw / 2 + oy, 9);
    arm.SetOpacity(e);
    # 3) „Добре дошли“
    if (t > 40) {
        wa = (t - 40) / 30;
        if (wa > 1) wa = 1;
        wel.SetOpacity(wa);
        wel.SetY(ty + title_img.GetHeight() * 0.92 + (1 - wa) * 18 * k);
    }
    kk = Math.Int(t / 12) - Math.Int(t / 60) * 5;
    for (i = 0; i < 5; i++) {
        if (i == kk) dots[i].SetImage(lit); else dots[i].SetImage(dim);
    }
}
Plymouth.SetRefreshFunction(refresh_cb);

# Парола за шифрован диск
fun display_password_cb(prompt, bullets) {
    pmsg = Image.Text(prompt, 0.8, 0.85, 0.95);
    pm = Sprite(pmsg);
    pm.SetPosition(sw / 2 - pmsg.GetWidth() / 2, sh * 0.70, 30);
    s = "";
    for (i = 0; i < bullets; i++) s += "● ";
    bimg = Image.Text(s, 1, 1, 1);
    global.bsprite = Sprite(bimg);
    global.bsprite.SetPosition(sw / 2 - bimg.GetWidth() / 2, sh * 0.74, 30);
    global.psprite = pm;
}
Plymouth.SetDisplayPasswordFunction(display_password_cb);
fun display_normal_cb() { global.bsprite = NULL; global.psprite = NULL; }
Plymouth.SetDisplayNormalFunction(display_normal_cb);
'''

KSPLASH = r'''// Zenys - екран при влизане: надпис „Zenys“, Зени зад него маха, „Добре дошли“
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
            NumberAnimation on rise { from: 0; to: 1; duration: 700; easing.type: Easing.OutBack }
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
        color: "@TRACK@"
        Rectangle {
            width: parent.width * Math.min(1, root.stage / 6)
            height: parent.height; radius: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "@BAR1@" }
                GradientStop { position: 1; color: "@BAR2@" }
            }
            Behavior on width { NumberAnimation { duration: 300 } }
        }
    }
}
'''


def avatar(e, size=256):
    """Снимка на потребителя: Зени маха на тъмен фон (вместо инициали като „ZO“)."""
    s = size / 150
    bg = Image.new("RGBA", (size, size))
    top, bot = (Image.new("RGB", (1, 1), c).getpixel((0, 0)) for c in e["avatar_bg"])
    d = ImageDraw.Draw(bg)
    for y in range(size):
        t = y / (size - 1)
        d.line([(0, y), (size, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(top, bot)) + (255,))
    body = svg_png(BODY.format(w=round(120 * s), h=round(132 * s), eyes=EYES_OPEN, **e))
    arm = svg_png(ARM.format(s=round(60 * s), **e))
    ox, oy = round((size - 120 * s) / 2) - round(6 * s), round(14 * s)
    bg.alpha_composite(body, (ox, oy))
    bg.alpha_composite(arm, (ox + round(66 * s), oy + round(48 * s)))
    return bg


def main():
    for name, e in EDITIONS.items():
        print("Зени:", name)
        w, h = round(120 * SCALE), round(132 * SCALE)
        body = svg_png(BODY.format(w=w, h=h, eyes=EYES_OPEN, **e))
        blink = svg_png(BODY.format(w=w, h=h, eyes=EYES_SHUT.format(**e), **e))
        arm = svg_png(ARM.format(s=round(60 * SCALE), **e))
        title = glow_text("Zenys", FONT_TITLE, 120, (255, 255, 255), e["glow"])
        welcome = glow_text("Добре дошли", FONT_TEXT, 46, e["welcome"], e["glow"], pad=28)
        for d in (e["plymouth"], os.path.join(e["ksplash"], "images")):
            save(body, d, "zeni.png")
            save(blink, d, "zeni-blink.png")
            save(arm, d, "zeni-arm.png")
            save(title, d, "zenys.png")
            save(welcome, d, "welcome.png")
        save(avatar(e), e["avatar"])
        dot0 = Image.new("RGBA", (14, 14), (0, 0, 0, 0))
        ImageDraw.Draw(dot0).ellipse([1, 1, 12, 12], fill=e["dot"] + (70,))
        dot1 = Image.new("RGBA", (14, 14), (0, 0, 0, 0))
        ImageDraw.Draw(dot1).ellipse([1, 1, 12, 12], fill=e["dot"] + (255,))
        save(dot0, e["plymouth"], "dot0.png")
        save(dot1, e["plymouth"], "dot1.png")
        with open(os.path.join(INC, e["plymouth"], e["script"]), "w") as f:
            f.write(PLYMOUTH)
        qml = (KSPLASH.replace("@TRACK@", e["track"]).replace("@BAR1@", e["bar"][0])
               .replace("@BAR2@", e["bar"][1]))
        with open(os.path.join(INC, e["ksplash"], "Splash.qml"), "w") as f:
            f.write(qml)
        # старите логото и надписът „Zenys OS“ вече не се ползват
        for d in (e["plymouth"], os.path.join(e["ksplash"], "images")):
            for old in ("logo.png", "title.png"):
                p = os.path.join(INC, d, old)
                if os.path.exists(p):
                    os.remove(p)


if __name__ == "__main__":
    main()
