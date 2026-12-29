#include "hypr_client.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

HyprClient::HyprClient(const QString &hyprctlPath, const QString &omarchyToggleDir, QObject *parent)
    : QObject(parent),
      m_hyprctl(!hyprctlPath.isEmpty() ? hyprctlPath : QStandardPaths::findExecutable("hyprctl")),
      m_toggleDir(!omarchyToggleDir.isEmpty()
                      ? omarchyToggleDir
                      : (qEnvironmentVariable("XDG_STATE_HOME").isEmpty()
                             ? QDir::homePath() + "/.local/state"
                             : qEnvironmentVariable("XDG_STATE_HOME"))
                            + "/omarchy/toggles/hypr") {}

bool HyprClient::run(const QStringList &args, QByteArray *stdoutOut, QByteArray *stderrOut,
                     int *exitCodeOut, int timeoutMs) const {
    if (m_hyprctl.isEmpty())
        return false;

    QProcess proc;
    proc.start(m_hyprctl, args);
    if (!proc.waitForStarted(1500))
        return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        return false;
    }
    if (stdoutOut) *stdoutOut = proc.readAllStandardOutput();
    if (stderrOut) *stderrOut = proc.readAllStandardError();
    if (exitCodeOut) *exitCodeOut = proc.exitCode();
    return proc.exitStatus() == QProcess::NormalExit;
}

QList<MonitorState> HyprClient::parseMonitorsJson(const QByteArray &json, QString *errorOut) {
    QList<MonitorState> result;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isArray()) {
        if (errorOut) *errorOut = QObject::tr("Could not parse hyprctl monitors JSON: %1").arg(pe.errorString());
        return result;
    }

    for (const auto &val : doc.array()) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        MonitorState m;
        m.connected = true;
        m.rule.output = obj.value("name").toString();
        m.description = obj.value("description").toString();
        m.make = obj.value("make").toString();
        m.model = obj.value("model").toString();
        m.serial = obj.value("serial").toString();
        m.physicalWidthMm = obj.value("physicalWidth").toInt();
        m.physicalHeightMm = obj.value("physicalHeight").toInt();
        m.activeWidth = obj.value("width").toInt();
        m.activeHeight = obj.value("height").toInt();
        m.activeRefreshHz = obj.value("refreshRate").toDouble();
        m.focused = obj.value("focused").toBool();
        m.dpmsStatus = obj.value("dpmsStatus").toBool(true);
        m.liveVrr = obj.value("vrr").toBool(false);
        const QString mirror = obj.value("mirrorOf").toString();
        m.liveMirrorOf = (mirror == "none") ? QString() : mirror;
        m.currentFormat = obj.value("currentFormat").toString();
        m.colorManagementPreset = obj.value("colorManagementPreset").toString();

        m.rule.x = obj.value("x").toInt(0);
        m.rule.y = obj.value("y").toInt(0);
        m.rule.autoPosition = false;
        m.rule.position = QString("%1x%2").arg(m.rule.x).arg(m.rule.y);
        m.rule.scale = obj.value("scale").toDouble(1.0);
        if (m.rule.scale <= 0.0) m.rule.scale = 1.0;
        m.rule.scaleIsAuto = false;
        m.rule.transform = std::clamp(obj.value("transform").toInt(0), 0, 7);
        m.rule.mirror = m.liveMirrorOf;
        m.rule.vrr = m.liveVrr ? 1 : 0;
        m.rule.disabled = obj.value("disabled").toBool(false);
        if (m.currentFormat.contains("2101010"))
            m.rule.bitdepth = 10;

        QList<DisplayMode> rawModes;
        for (const auto &mv : obj.value("availableModes").toArray()) {
            const DisplayMode dm = DisplayMath::parseAvailableMode(mv.toString());
            if (dm.width > 0 && dm.height > 0)
                rawModes.append(dm);
        }
        m.availableModes = DisplayMath::uniqueSortedModes(rawModes);

        if (m.activeWidth > 0 && m.activeHeight > 0) {
            const DisplayMode active{m.activeWidth, m.activeHeight, m.activeRefreshHz};
            const QString candidate = active.modeString();
            const int idx = DisplayMath::findMatchingModeIndex(m.availableModes, candidate);
            m.rule.mode = idx >= 0 ? m.availableModes[idx].modeString() : candidate;
        } else if (!m.availableModes.isEmpty()) {
            m.rule.mode = m.availableModes.first().modeString();
        }

        if (!m.rule.output.isEmpty())
            result.append(m);
    }
    return result;
}

QList<MonitorState> HyprClient::queryMonitorsAll(QString *errorOut) const {
    if (!isAvailable()) {
        if (errorOut) *errorOut = QObject::tr("hyprctl was not found on PATH.");
        return {};
    }
    QByteArray out, err;
    int code = -1;
    if (!run({"monitors", "all", "-j"}, &out, &err, &code) || code != 0) {
        if (errorOut) {
            const QString detail = QString::fromUtf8(err.isEmpty() ? out : err).trimmed();
            *errorOut = detail.isEmpty()
                ? QObject::tr("hyprctl monitors all -j failed.")
                : QObject::tr("hyprctl failed: %1").arg(detail);
        }
        return {};
    }
    return parseMonitorsJson(out, errorOut);
}

bool HyprClient::evalLua(const QString &luaExpr, QString *errorOut) const {
    if (!isAvailable()) {
        if (errorOut) *errorOut = QObject::tr("hyprctl was not found on PATH.");
        return false;
    }
    QByteArray out, err;
    int code = -1;
    if (!run({"eval", luaExpr}, &out, &err, &code)) {
        if (errorOut) *errorOut = QObject::tr("Timed out running hyprctl eval.");
        return false;
    }
    const QString outText = QString::fromUtf8(out).trimmed();
    const QString errText = QString::fromUtf8(err).trimmed();
    const bool looksLikeError = code != 0
        || !errText.isEmpty()
        || outText.startsWith("error", Qt::CaseInsensitive)
        || outText.startsWith("err:", Qt::CaseInsensitive)
        || outText.startsWith("Invalid", Qt::CaseInsensitive)
        || outText.startsWith("Unknown", Qt::CaseInsensitive)
        || outText.contains("lua error", Qt::CaseInsensitive);
    if (looksLikeError) {
        if (errorOut) {
            const QString msg = !errText.isEmpty() ? errText : outText;
            *errorOut = msg.isEmpty() ? QObject::tr("hyprctl eval failed.") : msg;
        }
        return false;
    }
    return true;
}

bool HyprClient::reload(QString *errorOut) const {
    if (!isAvailable()) {
        if (errorOut) *errorOut = QObject::tr("hyprctl was not found on PATH.");
        return false;
    }
    QByteArray out, err;
    int code = -1;
    if (!run({"reload"}, &out, &err, &code) || code != 0) {
        if (errorOut) {
            const QString detail = QString::fromUtf8(err.isEmpty() ? out : err).trimmed();
            *errorOut = detail.isEmpty() ? QObject::tr("hyprctl reload failed.") : detail;
        }
        return false;
    }
    return true;
}

QStringList HyprClient::configErrors(QString *errorOut) const {
    if (!isAvailable()) {
        if (errorOut) *errorOut = QObject::tr("hyprctl was not found on PATH.");
        return {};
    }
    QByteArray out, err;
    int code = -1;
    if (!run({"configerrors"}, &out, &err, &code) || code != 0) {
        if (errorOut) *errorOut = QObject::tr("Failed checking hyprctl configerrors.");
        return {};
    }
    QStringList lines;
    for (const QString &line : QString::fromUtf8(out).split('\n')) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            lines.append(trimmed);
    }
    return lines;
}

QStringList HyprClient::activeOmarchyToggles() const {
    QStringList active;
    const QStringList candidates{"internal-monitor-disable", "internal-monitor-mirror"};
    for (const QString &name : candidates) {
        if (QFileInfo::exists(m_toggleDir + "/" + name + ".lua"))
            active.append(name);
    }
    return active;
}
