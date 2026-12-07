// Zenys OS Pro - подредба за работа: плаваща лента отдолу, всичко подравнено вляво
// [ старт PRO | 4 работни плота | програми ] ........ [ CPU и RAM | системни икони | час | покажи десктопа ]
var wallpaper = "file:///usr/share/wallpapers/ZenysPro/";

desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    var d = desktopsArray[j];
    d.wallpaperPlugin = "org.kde.image";
    d.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    d.writeConfig("Image", wallpaper);
}

var bar = new Panel;
bar.location = "bottom";
bar.height = Math.round(gridUnit * 2.4);
try { bar.lengthMode = "fill"; } catch (e) {}
try { bar.floating = true; } catch (e) {}
bar.hiding = "none";

// Старт менюто вляво: логото PRO, менюто с категории (не компактно)
var start = bar.addWidget("org.kde.plasma.kickoff");
start.currentConfigGroup = ["General"];
start.writeConfig("icon", "zenys-pro-logo");
start.writeConfig("menuLabel", "");
// „Предпочитани“ в менюто: менюто ги пренася само при първото пускане,
// затова НЕ пишем favoritesPortedToKAstats тук
var favApps = ["firefox.desktop", "org.kde.dolphin.desktop", "code.desktop", "org.kde.konsole.desktop", "org.kde.kate.desktop", "zenys-pro-tools.desktop", "org.kde.discover.desktop", "systemsettings.desktop"];
var favs = [];
for (var f = 0; f < favApps.length; f++) {
    var have = true;
    try { have = applicationExists(favApps[f]); } catch (e) {}
    if (have) favs.push(favApps[f]);
}
start.writeConfig("favorites", favs.join(","));
start.writeConfig("primaryActions", "1");

// четирите работни плота
try {
    var pager = bar.addWidget("org.kde.plasma.pager");
    pager.currentConfigGroup = ["General"];
    pager.writeConfig("displayedText", "Number");
} catch (e) {}

// програмите за работа + отворените прозорци
var tasks = bar.addWidget("org.kde.plasma.icontasks");
tasks.currentConfigGroup = ["General"];
// показваме само инсталираните (VS Code идва при първото стартиране)
var apps = ["org.kde.dolphin", "firefox", "code", "org.kde.konsole",
            "org.kde.kate", "zenys-pro-tools", "systemsettings"];
var launchers = [];
for (var i = 0; i < apps.length; i++) {
    var ok = true;
    try { ok = applicationExists(apps[i] + ".desktop"); } catch (e) {}
    if (ok) launchers.push("applications:" + apps[i] + ".desktop");
}
tasks.writeConfig("launchers", launchers.join(","));
tasks.writeConfig("iconSpacing", "1");
tasks.writeConfig("maxStripes", "1");
tasks.writeConfig("indicateAudioStreams", "true");

bar.addWidget("org.kde.plasma.panelspacer");

// натоварване на процесора и паметта направо в лентата
try { bar.addWidget("org.kde.plasma.systemmonitor.cpucore"); } catch (e) {}
try { bar.addWidget("org.kde.plasma.systemmonitor.memory"); } catch (e) {}

bar.addWidget("org.kde.plasma.systemtray");
var clock = bar.addWidget("org.kde.plasma.digitalclock");
clock.currentConfigGroup = ["Appearance"];
clock.writeConfig("showDate", "true");
clock.writeConfig("dateDisplayFormat", "BesideTime");
clock.writeConfig("dateFormat", "isoDate");
clock.writeConfig("use24hFormat", "2");
bar.addWidget("org.kde.plasma.showdesktop");
