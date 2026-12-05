// Zenys OS - подредба на десктопа: горна лента + Dock отдолу
var wallpaper = "file:///usr/share/wallpapers/Zenys/";

desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    var d = desktopsArray[j];
    d.wallpaperPlugin = "org.kde.image";
    d.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    d.writeConfig("Image", wallpaper);
}

// ---- Горна лента: лого/меню, меню на прозореца, дата и час, системни икони
var top = new Panel;
top.location = "top";
top.height = Math.round(gridUnit * 1.8);
try { top.floating = false; } catch (e) {}

var launcher = top.addWidget("org.kde.plasma.kickoff");
launcher.currentConfigGroup = ["General"];
launcher.writeConfig("icon", "zenys-logo");
launcher.writeConfig("menuLabel", "Zenys OS");
launcher.writeConfig("favoritesPortedToKAstats", "true");

top.addWidget("org.kde.plasma.appmenu");
top.addWidget("org.kde.plasma.panelspacer");

var clock = top.addWidget("org.kde.plasma.digitalclock");
clock.currentConfigGroup = ["Appearance"];
clock.writeConfig("showDate", "true");
clock.writeConfig("dateDisplayFormat", "BesideTime");
clock.writeConfig("dateFormat", "custom");
clock.writeConfig("customDateFormat", "dddd, d MMMM");
clock.writeConfig("use24hFormat", "2");

top.addWidget("org.kde.plasma.panelspacer");
top.addWidget("org.kde.plasma.systemtray");

// ---- Dock отдолу: плаващ, центриран, само икони
var dock = new Panel;
dock.location = "bottom";
dock.height = Math.round(gridUnit * 3.4);
dock.alignment = "center";
try { dock.lengthMode = "fit"; } catch (e) {}
try { dock.floating = true; } catch (e) {}
dock.hiding = "dodgewindows";

dock.addWidget("org.kde.plasma.kickerdash");
var tasks = dock.addWidget("org.kde.plasma.icontasks");
tasks.currentConfigGroup = ["General"];
tasks.writeConfig("launchers", [
    "applications:org.kde.dolphin.desktop",
    "applications:firefox.desktop",
    "applications:libreoffice-writer.desktop",
    "applications:org.kde.elisa.desktop",
    "applications:org.kde.gwenview.desktop",
    "applications:org.kde.discover.desktop",
    "applications:org.kde.konsole.desktop",
    "applications:systemsettings.desktop"
].join(","));
tasks.writeConfig("iconSpacing", "2");
tasks.writeConfig("maxStripes", "1");
dock.addWidget("org.kde.plasma.marginsseparator");
dock.addWidget("org.kde.plasma.trash");
