// Zenys OS - глобална тема „Zenys Код“: Черно и зелено, лента по цялата ширина и монитор на системата на работния плот
var wallpaper = "file:///usr/share/wallpapers/ZenysSecurity/";

desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    var d = desktopsArray[j];
    d.wallpaperPlugin = "org.kde.image";
    d.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    d.writeConfig("Image", wallpaper);
}

function has(id) {
    try {
        var k = (typeof knownWidgetTypes === "function") ? knownWidgetTypes() : knownWidgetTypes;
        return k.indexOf(id) >= 0;
    } catch (e) { return true; }
}

function addStart(p) {
    var start = p.addWidget("org.kde.plasma.kickoff");
    start.currentConfigGroup = ["General"];
    start.writeConfig("icon", "zenys-logo");
    start.writeConfig("menuLabel", "");
    var favApps = ["firefox.desktop", "org.kde.dolphin.desktop", "libreoffice-writer.desktop", "libreoffice-calc.desktop", "zenys-music.desktop", "org.kde.discover.desktop", "org.kde.konsole.desktop", "systemsettings.desktop"];
    var favs = [];
    for (var f = 0; f < favApps.length; f++) {
        var ok = true;
        try { ok = applicationExists(favApps[f]); } catch (e) {}
        if (ok) favs.push(favApps[f]);
    }
    start.writeConfig("favorites", favs.join(","));
    start.writeConfig("primaryActions", "1");
    return start;
}

function addTasks(p, list) {
    var tasks = p.addWidget("org.kde.plasma.icontasks");
    tasks.currentConfigGroup = ["General"];
    tasks.writeConfig("launchers", list.map(function (a) { return "applications:" + a; }).join(","));
    tasks.writeConfig("iconSpacing", "1");
    tasks.writeConfig("maxStripes", "1");
    tasks.writeConfig("indicateAudioStreams", "true");
    return tasks;
}

function addClock(p, below) {
    var clock = p.addWidget("org.kde.plasma.digitalclock");
    clock.currentConfigGroup = ["Appearance"];
    clock.writeConfig("showDate", "true");
    clock.writeConfig("dateDisplayFormat", below ? "BelowTime" : "BesideTime");
    clock.writeConfig("dateFormat", "shortDate");
    clock.writeConfig("use24hFormat", "2");
    return clock;
}

// джаджа на работния плот в горния десен ъгъл (x, y от десния край)
function deskWidget(id, w, h, top, cfg) {
    if (!has(id) || desktopsArray.length == 0) return null;
    var d = desktopsArray[0];
    var sw = 1920;
    try { sw = screenGeometry(d.screen).width; } catch (e) {}
    var wd = d.addWidget(id, sw - w - 32, top, w, h);
    if (wd && cfg) {
        for (var g in cfg) {
            wd.currentConfigGroup = g.split("/");
            for (var k in cfg[g]) wd.writeConfig(k, cfg[g][k]);
        }
    }
    return wd;
}

var apps = ["org.kde.dolphin.desktop", "firefox.desktop", "libreoffice-writer.desktop", "zenys-music.desktop",
            "org.kde.discover.desktop", "org.kde.konsole.desktop", "systemsettings.desktop"];

// плаващ док в средата
function dock(loc) {
    var p = new Panel;
    p.location = loc || "bottom";
    p.height = Math.round(gridUnit * 3);
    try { p.floating = true; } catch (e) {}
    try { p.lengthMode = "fit"; } catch (e) {}
    try { p.alignment = "center"; } catch (e) {}
    p.hiding = "none";
    return p;
}

var bar = new Panel;
bar.location = "bottom";
bar.height = Math.round(gridUnit * 2.2);
try { bar.floating = false; } catch (e) {}
try { bar.lengthMode = "fill"; } catch (e) {}
bar.hiding = "none";
addStart(bar);
addTasks(bar, ["org.kde.dolphin.desktop", "firefox.desktop", "org.kde.konsole.desktop", "org.kde.plasma-systemmonitor.desktop", "systemsettings.desktop"]);
bar.addWidget("org.kde.plasma.panelspacer");
if (has("org.kde.plasma.keyboardlayout")) bar.addWidget("org.kde.plasma.keyboardlayout");
bar.addWidget("org.kde.plasma.systemtray");
addClock(bar, false);

// монитор на процесора и паметта горе вдясно
deskWidget("org.kde.plasma.systemmonitor.cpu", 420, 230, 32, null);
deskWidget("org.kde.plasma.systemmonitor.memory", 420, 230, 290, null);
