#include "cli.h"

#include "hypr_client.h"
#include "monitors_model.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace {

void writeOut(const QString &text) {
    QTextStream(stdout) << text << '\n';
}

void writeErr(const QString &text) {
    QTextStream(stderr) << text << '\n';
}

void printJson(const QJsonObject &obj) {
    writeOut(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)).trimmed());
}

void printHelp() {
    writeOut(
        "display-setup — Visual display configuration tool for Omarchy and Hyprland\n\n"
        "Usage:\n"
        "  display-setup [open]                          Launch the graphical display manager\n"
        "  display-setup list [--json]                   List connected and saved monitors\n"
        "  display-setup check [--json]                  Validate monitors.lua and Hyprland config\n"
        "  display-setup profiles [--json]               List saved layout profiles\n"
        "  display-setup save-profile <name> [--json]    Save current display rules as a profile\n"
        "  display-setup apply-profile <name> [--dry-run] [--json]\n"
        "                                                Apply a profile atomically and reload Hyprland\n"
        "  display-setup delete-profile <name> [--json]  Delete a saved profile\n"
        "  display-setup skill install                   Install the agent skill for display-setup\n"
        "  display-setup --help | --version\n"
    );
}

QList<MonitorState> loadCurrentState(const HyprClient &hypr,
                                     const QString &monitorsLuaPath,
                                     ParsedMonitorsLua *parsedOut,
                                     QString *rawLuaOut,
                                     QString *hyprErrOut) {
    QString rawLua;
    QFile f(monitorsLuaPath);
    if (f.exists() && f.open(QIODevice::ReadOnly))
        rawLua = QString::fromUtf8(f.readAll());
    if (rawLuaOut) *rawLuaOut = rawLua;

    const ParsedMonitorsLua parsed = DisplayMath::parseMonitorsLua(rawLua);
    if (parsedOut) *parsedOut = parsed;

    QList<MonitorState> live;
    if (hypr.isAvailable())
        live = hypr.queryMonitorsAll(hyprErrOut);
    else if (hyprErrOut)
        *hyprErrOut = "hyprctl not found";

    return DisplayMath::mergeMonitors(live, parsed);
}

int installSkill() {
    const QString dir = QDir::homePath() + "/.agents/skills/display-setup";
    const QString skillFile = dir + "/SKILL.md";
    const QByteArray content =
        "---\n"
        "name: display-setup\n"
        "description: Inspect, validate, and apply Omarchy/Hyprland monitor layouts via display-setup CLI.\n"
        "---\n\n"
        "# display-setup CLI\n\n"
        "Use `display-setup` headless commands (all support `--json`):\n\n"
        "- `display-setup list --json`: inspect connected and saved displays, modes, and scale presets.\n"
        "- `display-setup check --json`: validate `~/.config/hypr/monitors.lua`, mirror cycles, overlaps, and `hyprctl configerrors`.\n"
        "- `display-setup profiles --json`: list saved layout profiles in `~/.config/display-setup/profiles.json`.\n"
        "- `display-setup save-profile <name> --json`: snapshot current rules into a profile.\n"
        "- `display-setup apply-profile <name> --dry-run --json`: preview generated Lua without writing.\n"
        "- `display-setup apply-profile <name> --json`: atomically write `monitors.lua` (with backup), reload Hyprland, and roll back on `configerrors`.\n"
        "- `display-setup open`: launch the graphical editor.\n";

    QString err;
    if (!DisplayMath::writeFileAtomic(skillFile, content, false, nullptr, &err)) {
        writeErr(err);
        return 1;
    }
    writeOut(QString("Installed skill to %1").arg(skillFile));
    return 0;
}

} // namespace

namespace Cli {

bool isCliCommand(const QStringList &args) {
    if (args.size() < 2)
        return false;
    const QString cmd = args[1];
    if (cmd == "open")
        return false;
    static const QStringList known{
        "list", "check", "profiles", "save-profile", "apply-profile", "delete-profile",
        "skill", "-h", "--help", "-v", "--version"
    };
    return known.contains(cmd);
}

int run(const QStringList &args) {
    const QString cmd = args.value(1);
    const bool json = args.contains("--json");
    const bool dryRun = args.contains("--dry-run");
    QStringList positionals;
    for (int i = 2; i < args.size(); ++i) {
        if (!args[i].startsWith('-'))
            positionals.append(args[i]);
    }

    if (cmd == "-h" || cmd == "--help") {
        printHelp();
        return 0;
    }
    if (cmd == "-v" || cmd == "--version") {
        writeOut(QString("display-setup %1").arg(QCoreApplication::applicationVersion()));
        return 0;
    }
    if (cmd == "skill") {
        if (positionals.value(0) == "install")
            return installSkill();
        writeErr("Usage: display-setup skill install");
        return 1;
    }

    const QString luaPath = DisplayMath::defaultMonitorsLuaPath();
    const QString profilesPath = DisplayMath::defaultProfilesPath();
    HyprClient hypr;

    if (cmd == "list") {
        ParsedMonitorsLua parsed;
        QString rawLua, hyprErr;
        const auto states = loadCurrentState(hypr, luaPath, &parsed, &rawLua, &hyprErr);
        if (json) {
            QJsonArray arr;
            for (const auto &m : states)
                arr.append(DisplayMath::monitorStateToJson(m));
            QJsonObject out;
            out["monitorsLuaPath"] = luaPath;
            out["gdkScale"] = parsed.gdkScale;
            out["hyprctlAvailable"] = hypr.isAvailable();
            if (!hyprErr.isEmpty()) out["hyprError"] = hyprErr;
            out["monitors"] = arr;
            printJson(out);
        } else {
            for (const auto &m : states) {
                writeOut(QString("%1  [%2]  %3  pos=%4  scale=%5  transform=%6%7")
                             .arg(m.rule.output,
                                  m.connected ? (m.rule.disabled ? "disabled" : "connected") : "offline",
                                  m.rule.mode,
                                  m.rule.autoPosition ? "auto" : QString("%1x%2").arg(m.rule.x).arg(m.rule.y),
                                  m.rule.scaleIsAuto ? "auto" : DisplayMath::formatNumber(m.rule.scale, 3),
                                  QString::number(m.rule.transform),
                                  m.rule.mirror.isEmpty() ? "" : QString("  mirror=%1").arg(m.rule.mirror)));
            }
        }
        return 0;
    }

    if (cmd == "check") {
        ParsedMonitorsLua parsed;
        QString rawLua, hyprErr;
        const auto states = loadCurrentState(hypr, luaPath, &parsed, &rawLua, &hyprErr);
        auto issues = DisplayMath::validateRules(states);
        for (const auto &w : parsed.warnings)
            issues.append({"warning", QString(), w});

        QStringList cfgErrors;
        if (hypr.isAvailable())
            cfgErrors = hypr.configErrors();
        for (const auto &e : cfgErrors)
            issues.append({"error", QString(), QString("hyprctl configerrors: %1").arg(e)});

        const QStringList toggles = hypr.activeOmarchyToggles();
        for (const auto &t : toggles)
            issues.append({"warning", QString(), QString("Active Omarchy toggle: %1").arg(t)});

        bool hasErrors = false;
        for (const auto &i : issues)
            if (i.severity == "error") hasErrors = true;

        if (json) {
            QJsonArray issueArr;
            for (const auto &i : issues) {
                QJsonObject io;
                io["severity"] = i.severity;
                io["output"] = i.output;
                io["message"] = i.message;
                issueArr.append(io);
            }
            QJsonObject out;
            out["ok"] = !hasErrors;
            out["monitorsLuaPath"] = luaPath;
            out["configErrors"] = QJsonArray::fromStringList(cfgErrors);
            out["omarchyToggles"] = QJsonArray::fromStringList(toggles);
            out["issues"] = issueArr;
            printJson(out);
        } else {
            if (issues.isEmpty())
                writeOut("OK — no display or config issues found.");
            for (const auto &i : issues)
                writeOut(QString("[%1] %2").arg(i.severity.toUpper(), i.message));
        }
        return hasErrors ? 1 : 0;
    }

    if (cmd == "profiles") {
        QString err;
        const auto profiles = DisplayMath::loadProfiles(profilesPath, &err);
        if (!err.isEmpty()) {
            writeErr(err);
            return 1;
        }
        if (json) {
            QJsonArray arr;
            for (const auto &p : profiles) {
                QJsonObject po;
                po["name"] = p.name;
                po["updatedAt"] = p.updatedAt;
                po["notes"] = p.notes;
                QJsonArray rules;
                for (const auto &r : p.rules)
                    rules.append(DisplayMath::ruleToJson(r));
                po["rules"] = rules;
                arr.append(po);
            }
            QJsonObject out;
            out["profilesPath"] = profilesPath;
            out["profiles"] = arr;
            printJson(out);
        } else if (profiles.isEmpty()) {
            writeOut("No saved profiles.");
        } else {
            for (const auto &p : profiles)
                writeOut(QString("%1 (%2 rules) — %3").arg(p.name).arg(p.rules.size()).arg(p.updatedAt));
        }
        return 0;
    }

    if (cmd == "save-profile") {
        const QString name = positionals.value(0).trimmed();
        if (name.isEmpty()) {
            writeErr("Usage: display-setup save-profile <name> [--json]");
            return 1;
        }
        ParsedMonitorsLua parsed;
        QString rawLua, hyprErr;
        const auto states = loadCurrentState(hypr, luaPath, &parsed, &rawLua, &hyprErr);
        QString err;
        auto profiles = DisplayMath::loadProfiles(profilesPath, &err);
        if (!err.isEmpty()) {
            writeErr(err);
            return 1;
        }
        LayoutProfile profile;
        profile.name = name;
        profile.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        for (const auto &m : states)
            profile.rules.append(m.rule);

        bool replaced = false;
        for (auto &existing : profiles) {
            if (existing.name.compare(name, Qt::CaseInsensitive) == 0) {
                existing = profile;
                replaced = true;
                break;
            }
        }
        if (!replaced) profiles.append(profile);

        if (!DisplayMath::saveProfiles(profilesPath, profiles, &err)) {
            writeErr(err);
            return 1;
        }
        if (json) {
            QJsonObject out;
            out["ok"] = true;
            out["name"] = name;
            out["replaced"] = replaced;
            out["ruleCount"] = profile.rules.size();
            printJson(out);
        } else {
            writeOut(QString("%1 profile '%2' (%3 rules).")
                         .arg(replaced ? "Updated" : "Saved", name)
                         .arg(profile.rules.size()));
        }
        return 0;
    }

    if (cmd == "delete-profile") {
        const QString name = positionals.value(0).trimmed();
        if (name.isEmpty()) {
            writeErr("Usage: display-setup delete-profile <name> [--json]");
            return 1;
        }
        QString err;
        auto profiles = DisplayMath::loadProfiles(profilesPath, &err);
        if (!err.isEmpty()) {
            writeErr(err);
            return 1;
        }
        int idx = -1;
        for (int i = 0; i < profiles.size(); ++i) {
            if (profiles[i].name.compare(name, Qt::CaseInsensitive) == 0) {
                idx = i;
                break;
            }
        }
        if (idx < 0) {
            writeErr(QString("Profile '%1' not found.").arg(name));
            return 1;
        }
        profiles.removeAt(idx);
        if (!DisplayMath::saveProfiles(profilesPath, profiles, &err)) {
            writeErr(err);
            return 1;
        }
        if (json) {
            QJsonObject out;
            out["ok"] = true;
            out["deleted"] = name;
            printJson(out);
        } else {
            writeOut(QString("Deleted profile '%1'.").arg(name));
        }
        return 0;
    }

    if (cmd == "apply-profile") {
        const QString name = positionals.value(0).trimmed();
        if (name.isEmpty()) {
            writeErr("Usage: display-setup apply-profile <name> [--dry-run] [--json]");
            return 1;
        }
        QString err;
        const auto profiles = DisplayMath::loadProfiles(profilesPath, &err);
        if (!err.isEmpty()) {
            writeErr(err);
            return 1;
        }
        const LayoutProfile *found = nullptr;
        for (const auto &p : profiles) {
            if (p.name.compare(name, Qt::CaseInsensitive) == 0) {
                found = &p;
                break;
            }
        }
        if (!found) {
            writeErr(QString("Profile '%1' not found.").arg(name));
            return 1;
        }

        ParsedMonitorsLua parsed;
        QString rawLua, hyprErr;
        auto states = loadCurrentState(hypr, luaPath, &parsed, &rawLua, &hyprErr);
        for (const auto &pr : found->rules) {
            bool matched = false;
            for (auto &m : states) {
                if (m.rule.output == pr.output) {
                    MonitorRule merged = pr;
                    if (!m.rule.extraFields.isEmpty())
                        merged.extraFields = m.rule.extraFields;
                    m.rule = merged;
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                MonitorState off;
                off.rule = pr;
                states.append(off);
            }
        }

        const auto issues = DisplayMath::validateRules(states);
        for (const auto &i : issues) {
            if (i.severity == "error") {
                writeErr(i.message);
                return 1;
            }
        }

        QList<MonitorRule> rulesToWrite;
        for (const auto &m : states)
            if (!m.configUneditable)
                rulesToWrite.append(m.rule);

        const int gdkScale = DisplayMath::computeGdkScale(rulesToWrite);
        const QString updatedLua = DisplayMath::updateMonitorsLua(rawLua, rulesToWrite, {}, gdkScale, &err);
        if (!err.isEmpty()) {
            writeErr(err);
            return 1;
        }

        if (dryRun) {
            if (json) {
                QJsonObject out;
                out["ok"] = true;
                out["dryRun"] = true;
                out["profile"] = found->name;
                out["gdkScale"] = gdkScale;
                out["lua"] = updatedLua;
                printJson(out);
            } else {
                writeOut(updatedLua.trimmed());
            }
            return 0;
        }

        QString backupPath;
        if (!DisplayMath::writeFileAtomic(luaPath, updatedLua.toUtf8(), true, &backupPath, &err)) {
            writeErr(err);
            return 1;
        }
        if (hypr.isAvailable()) {
            if (!hypr.reload(&err)) {
                DisplayMath::writeFileAtomic(luaPath, rawLua.toUtf8(), false);
                writeErr(QString("hyprctl reload failed (rolled back): %1").arg(err));
                return 1;
            }
            const QStringList cfgErrors = hypr.configErrors();
            if (!cfgErrors.isEmpty()) {
                DisplayMath::writeFileAtomic(luaPath, rawLua.toUtf8(), false);
                hypr.reload();
                writeErr(QString("Hyprland config errors (rolled back): %1").arg(cfgErrors.join(" | ")));
                return 1;
            }
        }
        if (json) {
            QJsonObject out;
            out["ok"] = true;
            out["profile"] = found->name;
            out["gdkScale"] = gdkScale;
            out["backupPath"] = backupPath;
            printJson(out);
        } else {
            writeOut(QString("Applied profile '%1' and reloaded Hyprland.").arg(found->name));
        }
        return 0;
    }

    writeErr(QString("Unknown command: %1").arg(cmd));
    printHelp();
    return 1;
}

} // namespace Cli
