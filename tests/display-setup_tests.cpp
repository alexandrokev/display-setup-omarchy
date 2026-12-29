#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "hypr_client.h"
#include "monitors_model.h"
#include "theme.h"
#include "translator.h"

namespace {

bool writeFile(const QString &path, const QByteArray &data, bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(data) != data.size())
        return false;
    file.close();
    if (executable)
        return QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return true;
}

QByteArray sampleMonitorsLua() {
    return
        "-- See https://wiki.hypr.land/Configuring/Basics/Monitors/\n"
        "local omarchy_gdk_scale = 1\n"
        "local omarchy_monitor_scale = 1\n"
        "\n"
        "hl.env(\"GDK_SCALE\", tostring(omarchy_gdk_scale))\n"
        "hl.monitor({ output = \"\", mode = \"preferred\", position = \"auto\", scale = omarchy_monitor_scale })\n"
        "\n"
        "-- External 144Hz centered above laptop\n"
        "-- hl.monitor({ output = \"DP-2\", mode = \"1920x1080@60\", position = \"1920x0\", scale = omarchy_monitor_scale })\n"
        "hl.monitor({ output = \"DP-2\", mode = \"2560x1440@144\", position = \"-320x-1440\", scale = omarchy_monitor_scale })\n"
        "\n"
        "-- Portrait right display\n"
        "hl.monitor({ output = \"DP-1\", mode = \"1680x1050@60\", position = \"1920x0\", scale = omarchy_monitor_scale, transform = 1 })\n"
        "\n"
        "-- Laptop display\n"
        "hl.monitor({ output = \"eDP-1\", mode = \"1920x1200@60\", position = \"0x0\", scale = omarchy_monitor_scale })\n";
}

QByteArray sampleHyprctlMonitorsJson() {
    return R"JSON([
      {
        "id": 0,
        "name": "eDP-1",
        "description": "AU Optronics 0x1068",
        "make": "AU Optronics",
        "model": "0x1068",
        "serial": "",
        "width": 1920,
        "height": 1200,
        "physicalWidth": 260,
        "physicalHeight": 170,
        "refreshRate": 60.076,
        "x": 0,
        "y": 0,
        "scale": 1,
        "transform": 0,
        "focused": true,
        "dpmsStatus": true,
        "vrr": false,
        "disabled": false,
        "currentFormat": "XRGB8888",
        "mirrorOf": "none",
        "availableModes": ["1920x1200@60.08Hz", "1920x1200@48.06Hz"]
      },
      {
        "id": 1,
        "name": "DP-2",
        "description": "SKYDATA H24G30Q",
        "make": "SKYDATA",
        "model": "H24G30Q",
        "serial": "ABC123",
        "width": 2560,
        "height": 1440,
        "physicalWidth": 530,
        "physicalHeight": 300,
        "refreshRate": 144.0,
        "x": -320,
        "y": -1440,
        "scale": 1,
        "transform": 0,
        "focused": false,
        "dpmsStatus": true,
        "vrr": true,
        "disabled": false,
        "currentFormat": "XRGB2101010",
        "mirrorOf": "none",
        "availableModes": ["2560x1440@144.00Hz", "2560x1440@60.00Hz", "1920x1080@120.00Hz", "1920x1080@60.00Hz"]
      }
    ])JSON";
}

} // namespace

class DisplaySetupTests : public QObject {
    Q_OBJECT

private slots:
    void parsesMonitorsLuaPreservingVariablesAndRules()
    {
        const auto parsed = DisplayMath::parseMonitorsLua(QString::fromUtf8(sampleMonitorsLua()));
        QVERIFY(parsed.hasGdkScaleVar);
        QCOMPARE(parsed.gdkScale, 1);
        QVERIFY(parsed.hasCatchAll);
        QCOMPARE(parsed.rules.size(), 3);
        QVERIFY(parsed.warnings.isEmpty());

        QCOMPARE(parsed.rules[0].output, QString("DP-2"));
        QCOMPARE(parsed.rules[0].mode, QString("2560x1440@144"));
        QCOMPARE(parsed.rules[0].x, -320);
        QCOMPARE(parsed.rules[0].y, -1440);
        QCOMPARE(parsed.rules[0].scale, 1.0);

        QCOMPARE(parsed.rules[1].output, QString("DP-1"));
        QCOMPARE(parsed.rules[1].transform, 1);
        QCOMPARE(parsed.rules[1].x, 1920);
        QCOMPARE(parsed.rules[1].y, 0);

        QCOMPARE(parsed.rules[2].output, QString("eDP-1"));
        QCOMPARE(parsed.rules[2].mode, QString("1920x1200@60"));
    }

    void updatesMonitorsLuaPreservingCommentsAndExtraFields()
    {
        const QString original = QString::fromUtf8(sampleMonitorsLua()) +
            "hl.monitor({ output = \"HDMI-A-1\", mode = \"3840x2160@60\", position = \"0x0\", scale = 2, cm = \"hdr\", sdrbrightness = 1.3 })\n";
        const auto parsed = DisplayMath::parseMonitorsLua(original);
        QCOMPARE(parsed.rules.size(), 4);

        MonitorRule updatedDp2 = parsed.rules[0];
        updatedDp2.mode = "1920x1080@60";
        updatedDp2.x = 1920;
        updatedDp2.y = 0;
        updatedDp2.scale = 1.25;
        updatedDp2.vrr = 2;
        updatedDp2.vrrExplicit = true;

        MonitorRule updatedHdmi = parsed.rules[3];
        updatedHdmi.scale = 1.5;

        MonitorRule newOutput;
        newOutput.output = "DP-3";
        newOutput.mode = "2560x1440@120";
        newOutput.autoPosition = false;
        newOutput.x = 3840;
        newOutput.y = 0;
        newOutput.scale = 1.0;

        QString err;
        const QString updated = DisplayMath::updateMonitorsLua(
            original, {updatedDp2, updatedHdmi, newOutput}, {"DP-1"}, 2, &err);
        QVERIFY(err.isEmpty());
        // Comments stay untouched.
        QVERIFY(updated.contains("-- External 144Hz centered above laptop"));
        QVERIFY(updated.contains("-- hl.monitor({ output = \"DP-2\", mode = \"1920x1080@60\""));
        // GDK scale updated.
        QVERIFY(updated.contains("local omarchy_gdk_scale = 2"));
        // Removed offline rule gone.
        QVERIFY(!updated.contains("hl.monitor({ output = \"DP-1\","));
        // Re-parsed values match (original 4 rules - DP-1 + DP-3 = 4 rules).
        const auto reparsed = DisplayMath::parseMonitorsLua(updated);
        QCOMPARE(reparsed.gdkScale, 2);
        QCOMPARE(reparsed.rules.size(), 4);
        QCOMPARE(reparsed.rules[0].output, QString("DP-2"));
        QCOMPARE(reparsed.rules[0].mode, QString("1920x1080@60"));
        QCOMPARE(reparsed.rules[0].scale, 1.25);
        QCOMPARE(reparsed.rules[0].vrr, 2);
        QCOMPARE(reparsed.rules[1].output, QString("eDP-1"));
        QCOMPARE(reparsed.rules[2].output, QString("HDMI-A-1"));
        QCOMPARE(reparsed.rules[2].extraFields.size(), 2);
        QCOMPARE(reparsed.rules[3].output, QString("DP-3"));
        QCOMPARE(reparsed.rules[3].x, 3840);
    }

    void rejectsUnsafeOutputNames()
    {
        QVERIFY(DisplayMath::isSafeOutputName("eDP-1"));
        QVERIFY(DisplayMath::isSafeOutputName("DP-2"));
        QVERIFY(DisplayMath::isSafeOutputName("desc:SKYDATA H24G30Q"));
        QVERIFY(!DisplayMath::isSafeOutputName("DP-1\")); os.execute(\"id\") --"));
        QVERIFY(!DisplayMath::isSafeOutputName(""));
    }

    void computesCleanScalesAndLogicalRects()
    {
        const double s = DisplayMath::cleanScale(1.25, 1920, 1200);
        QVERIFY(std::abs(s - 1.25) < 0.001);
        // 1920 / 1.25 = 1536, 1200 / 1.25 = 960
        QCOMPARE(static_cast<int>(std::llround(1920 / s)), 1536);
        QCOMPARE(static_cast<int>(std::llround(1200 / s)), 960);

        // Portrait rotation swaps logical width and height.
        MonitorRule portrait;
        portrait.output = "DP-1";
        portrait.mode = "1680x1050@60";
        portrait.x = 1920;
        portrait.y = 0;
        portrait.autoPosition = false;
        portrait.scale = 1.0;
        portrait.transform = 1;
        const QRect r = DisplayMath::logicalRectForRule(portrait, 1680, 1050);
        QCOMPARE(r, QRect(1920, 0, 1050, 1680));

        // GDK scale follows minimum active scale rounded to integer >= 1.
        MonitorRule r1, r2;
        r1.scale = 1.6;
        r2.scale = 2.0;
        QCOMPARE(DisplayMath::computeGdkScale({r1, r2}), 2);
        r2.scale = 1.25;
        QCOMPARE(DisplayMath::computeGdkScale({r1, r2}), 1);
    }

    void snapsMonitorEdgesAndCenters()
    {
        const QList<QRect> rects{
            QRect(0, 0, 1920, 1200),
            QRect(-300, -1430, 2560, 1440)
        };
        // Center of 2560 above 1920 is x=-320; bottom flush is y=-1440.
        const SnapResult res = DisplayMath::computeSnap(1, -305, -1428, rects, 24);
        QCOMPARE(res.x, -320);
        QCOMPARE(res.y, -1440);
        QVERIFY(res.hasGuideX);
        QVERIFY(res.hasGuideY);
    }

    void validatesDisableLastAndMirrorCycleAndOverlap()
    {
        MonitorState a, b;
        a.connected = true;
        a.rule.output = "eDP-1";
        a.rule.mode = "1920x1200@60";
        a.rule.autoPosition = false;
        a.rule.x = 0;
        a.rule.y = 0;

        b.connected = true;
        b.rule.output = "DP-2";
        b.rule.mode = "1920x1080@60";
        b.rule.autoPosition = false;
        b.rule.x = 500;
        b.rule.y = 0;

        // Overlap warning
        auto issues = DisplayMath::validateRules({a, b});
        QVERIFY(!issues.isEmpty());
        QCOMPARE(issues.first().severity, QString("warning"));

        // Mirror cycle error
        a.rule.mirror = "DP-2";
        b.rule.mirror = "eDP-1";
        issues = DisplayMath::validateRules({a, b});
        bool foundError = false;
        for (const auto &i : issues)
            if (i.severity == "error") foundError = true;
        QVERIFY(foundError);

        // Disabling last active display error
        a.rule.mirror.clear();
        b.rule.mirror.clear();
        a.rule.disabled = true;
        b.rule.disabled = true;
        issues = DisplayMath::validateRules({a, b});
        foundError = false;
        for (const auto &i : issues)
            if (i.severity == "error") foundError = true;
        QVERIFY(foundError);
    }

    void backendPreviewConfirmAndRevertAndProfiles()
    {
        QTemporaryDir dir;
        const QString luaPath = dir.filePath("monitors.lua");
        const QString profilesPath = dir.filePath("profiles.json");
        const QString logPath = dir.filePath("hyprctl.log");
        const QString jsonPath = dir.filePath("monitors.json");
        const QString fakeHyprctl = dir.filePath("hyprctl");

        QVERIFY(writeFile(luaPath, sampleMonitorsLua()));
        QVERIFY(writeFile(jsonPath, sampleHyprctlMonitorsJson()));
        const QByteArray script =
            "#!/bin/sh\n"
            "echo \"$@\" >> '" + logPath.toUtf8() + "'\n"
            "if [ \"$1\" = \"monitors\" ] && [ \"$2\" = \"all\" ]; then\n"
            "  cat '" + jsonPath.toUtf8() + "'\n"
            "  exit 0\n"
            "fi\n"
            "if [ \"$1\" = \"eval\" ]; then\n"
            "  echo ok\n"
            "  exit 0\n"
            "fi\n"
            "if [ \"$1\" = \"reload\" ]; then\n"
            "  exit 0\n"
            "fi\n"
            "if [ \"$1\" = \"configerrors\" ]; then\n"
            "  exit 0\n"
            "fi\n"
            "exit 0\n";
        QVERIFY(writeFile(fakeHyprctl, script, true));

        HyprClient hypr(fakeHyprctl, dir.filePath("toggles"));
        Backend backend(&hypr, luaPath, profilesPath);
        backend.setRevertDurationSeconds(1);

        QCOMPARE(backend.connectedCount(), 2);
        QCOMPARE(backend.offlineCount(), 1); // DP-1 from monitors.lua
        QVERIFY(!backend.hasChanges());

        backend.selectMonitor("DP-2");
        backend.setMonitorRefresh("DP-2", 60.0);
        backend.setMonitorTransform("DP-2", 1);
        QVERIFY(backend.hasChanges());
        QCOMPARE(backend.changeCount(), 1);
        QVERIFY(backend.canUndo());

        // Undo / Redo (two distinct edits pushed two snapshots)
        backend.undo();
        QVERIFY(backend.hasChanges());
        backend.undo();
        QVERIFY(!backend.hasChanges());
        backend.redo();
        backend.redo();
        QVERIFY(backend.hasChanges());

        // Preview then revert
        QVERIFY(backend.applyPreview());
        QVERIFY(backend.pendingConfirm());
        backend.revertPreview();
        QVERIFY(!backend.pendingConfirm());

        // Preview then confirm writes monitors.lua atomically + creates backup
        QVERIFY(backend.applyPreview());
        QVERIFY(backend.confirmApply());
        QVERIFY(!backend.hasChanges());
        QVERIFY(backend.lastBackupAvailable());

        QFile savedLua(luaPath);
        QVERIFY(savedLua.open(QIODevice::ReadOnly));
        const QString savedText = QString::fromUtf8(savedLua.readAll());
        QVERIFY(savedText.contains("mode = \"2560x1440@60\""));
        QVERIFY(savedText.contains("transform = 1"));
        QVERIFY(savedText.contains("-- External 144Hz centered above laptop"));

        // Save, load, rename, delete profiles
        QVERIFY(backend.saveProfile("Desk Portrait", "DP-2 vertical"));
        QCOMPARE(backend.layoutProfiles().size(), 1);
        QVERIFY(backend.renameProfile("Desk Portrait", "Work Desk"));
        backend.setMonitorTransform("DP-2", 0);
        QVERIFY(backend.hasChanges());
        QVERIFY(backend.loadProfile("Work Desk"));
        QCOMPARE(backend.selectedMonitor().value("transform").toInt(), 1);
        QVERIFY(backend.deleteProfile("Work Desk"));
        QVERIFY(backend.layoutProfiles().isEmpty());

        // Verify eval + reload were called
        QFile logFile(logPath);
        QVERIFY(logFile.open(QIODevice::ReadOnly));
        const QString logText = QString::fromUtf8(logFile.readAll());
        QVERIFY(logText.contains("eval hl.monitor"));
        QVERIFY(logText.contains("reload"));
        QVERIFY(logText.contains("configerrors"));

        // Restore backup reverts monitors.lua
        QVERIFY(backend.restoreLastBackup());
        QFile restored(luaPath);
        QVERIFY(restored.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(restored.readAll()).contains("mode = \"2560x1440@144\""));
    }

    void themeFollowsAccentAndRounding()
    {
        QTemporaryDir dir;
        QVERIFY(writeFile(dir.filePath("theme/colors.toml"), "accent = \"#112233\"\n"));
        const QString response = dir.filePath("response.json");
        const QString command = dir.filePath("hyprctl");
        QVERIFY(writeFile(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n", true));
        QVERIFY(writeFile(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.radius(), 0);
        QVERIFY(writeFile(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorHandlesFallbacksAndPlurals()
    {
        QTemporaryDir dir;
        QVERIFY(writeFile(dir.filePath("language"), "en\n"));
        QVERIFY(writeFile(dir.filePath("en.json"), R"({"%n displays":{"one":"%n display","other":"%n displays"}})"));

        Translator translator(dir.filePath("language"), dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QCOMPARE(translator.translate("Main", "%n displays", nullptr, 1), QString("%n display"));
        QCOMPARE(translator.translate("Main", "%n displays", nullptr, 3), QString("%n displays"));
    }
};

QTEST_MAIN(DisplaySetupTests)
#include "display-setup_tests.moc"
