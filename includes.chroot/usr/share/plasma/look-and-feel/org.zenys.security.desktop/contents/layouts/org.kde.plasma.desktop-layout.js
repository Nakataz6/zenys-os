// Zenys OS - подредба на десктопа: една лента отдолу, като в Windows 11
// [ старт Z + програми в центъра ] ........ [ системни икони | час и дата | покажи десктопа ]
var wallpaper = "file:///usr/share/wallpapers/ZenysSecurity/";

desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    var d = desktopsArray[j];
    d.wallpaperPlugin = "org.kde.image";
    d.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    d.writeConfig("Image", wallpaper);
}

var bar = new Panel;
bar.location = "bottom";
bar.height = Math.round(gridUnit * 2.6);
try { bar.lengthMode = "fill"; } catch (e) {}
try { bar.floating = false; } catch (e) {}
bar.hiding = "none";

// празно място отляво, за да са старт и програмите в средата
bar.addWidget("org.kde.plasma.panelspacer");

// Старт менюто: бутон с логото Z, отваря се нагоре като в Windows
var start = bar.addWidget("org.kde.plasma.kickoff");
start.currentConfigGroup = ["General"];
start.writeConfig("icon", "zenys-security-logo");
start.writeConfig("menuLabel", "");
// „Предпочитани“ в менюто: менюто ги пренася само при първото пускане,
// затова НЕ пишем favoritesPortedToKAstats тук
var favApps = ["org.kde.konsole.desktop", "zenys-security-tools.desktop", "org.wireshark.Wireshark.desktop", "zenmap.desktop", "firefox.desktop", "torbrowser.desktop", "org.kde.dolphin.desktop", "org.keepassxc.KeePassXC.desktop", "org.kde.discover.desktop", "systemsettings.desktop"];
var favs = [];
for (var f = 0; f < favApps.length; f++) {
    var have = true;
    try { have = applicationExists(favApps[f]); } catch (e) {}
    if (have) favs.push(favApps[f]);
}
start.writeConfig("favorites", favs.join(","));
start.writeConfig("compactMode", "true");
start.writeConfig("primaryActions", "1");   // долу: Изключи / Рестарт

// закачени програми + отворените прозорци
var tasks = bar.addWidget("org.kde.plasma.icontasks");
tasks.currentConfigGroup = ["General"];
tasks.writeConfig("launchers", [
    "applications:org.kde.konsole.desktop",
    "applications:org.kde.dolphin.desktop",
    "applications:firefox.desktop",
    "applications:org.wireshark.Wireshark.desktop",
    "applications:zenys-security-tools.desktop",
    "applications:org.kde.discover.desktop",
    "applications:systemsettings.desktop"
].join(","));
tasks.writeConfig("iconSpacing", "1");
tasks.writeConfig("maxStripes", "1");
tasks.writeConfig("indicateAudioStreams", "true");

bar.addWidget("org.kde.plasma.panelspacer");

// вдясно: системни икони, час над дата, „покажи десктопа“
bar.addWidget("org.kde.plasma.systemtray");
var clock = bar.addWidget("org.kde.plasma.digitalclock");
clock.currentConfigGroup = ["Appearance"];
clock.writeConfig("showDate", "true");
clock.writeConfig("dateDisplayFormat", "BelowTime");
clock.writeConfig("dateFormat", "shortDate");
clock.writeConfig("use24hFormat", "2");
bar.addWidget("org.kde.plasma.showdesktop");
