#include "backend.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

Backend::Backend(HyprClient *hypr,
                 const QString &monitorsLuaPath,
                 const QString &profilesPath,
                 QObject *parent)
    : QObject(parent),
      m_hypr(hypr),
      m_monitorsLuaPath(monitorsLuaPath.isEmpty() ? DisplayMath::defaultMonitorsLuaPath() : monitorsLuaPath),
      m_profilesPath(profilesPath.isEmpty() ? DisplayMath::defaultProfilesPath() : profilesPath) {
    if (!m_hypr) {
        m_hypr = new HyprClient({}, {}, this);
        m_ownsHypr = true;
    }

    m_revertTimer.setInterval(1000);
    connect(&m_revertTimer, &QTimer::timeout, this, [this] {
        if (!m_pendingConfirm) {
            m_revertTimer.stop();
            return;
        }
        --m_revertSecondsLeft;
        emit previewChanged();
        if (m_revertSecondsLeft <= 0)
            revertPreview();
    });

    m_identifyTimer.setSingleShot(true);
    m_identifyTimer.setInterval(2600);
    connect(&m_identifyTimer, &QTimer::timeout, this, &Backend::dismissIdentify);

    m_brightnessWriteDebounce.setSingleShot(true);
    m_brightnessWriteDebounce.setInterval(120);
    connect(&m_brightnessWriteDebounce, &QTimer::timeout, this, &Backend::startNextBrightnessJob);

    connect(&m_brightnessProc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(m_brightnessProc.readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(m_brightnessProc.readAllStandardError()).trimmed();
        const QString target = m_activeBrightnessOutput;
        const bool wasWrite = m_activeBrightnessIsWrite;
        m_brightnessBusy = false;
        m_activeBrightnessOutput.clear();

        if (code == 0 && status == QProcess::NormalExit) {
            bool ok = false;
            const int pct = out.toInt(&ok);
            if (ok && pct >= 0 && pct <= 100) {
                m_brightnessCache.insert(target, pct);
                m_brightnessSupportCache.insert(target, true);
                if (target == m_selectedOutput)
                    m_brightnessError.clear();
            } else if (wasWrite) {
                m_brightnessSupportCache.insert(target, true);
                if (target == m_selectedOutput)
                    m_brightnessError.clear();
            }
        } else if (!wasWrite) {
            m_brightnessSupportCache.insert(target, false);
            m_brightnessCache.remove(target);
            if (target == m_selectedOutput)
                m_brightnessError = tr("Brightness control unavailable for this display.");
        } else if (target == m_selectedOutput) {
            m_brightnessError = err.isEmpty() ? tr("Failed to update display brightness.") : err;
        }
        emit brightnessChanged();
        startNextBrightnessJob();
    });
    connect(&m_brightnessProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        const QString target = m_activeBrightnessOutput;
        m_brightnessBusy = false;
        m_activeBrightnessOutput.clear();
        if (!target.isEmpty()) {
            m_brightnessSupportCache.insert(target, false);
            if (target == m_selectedOutput)
                m_brightnessError = tr("Could not invoke omarchy-brightness-display.");
        }
        emit brightnessChanged();
        startNextBrightnessJob();
    });

    ensureBrightnessBinary();
    loadProfilesFromDisk();
    refresh();
}

Backend::~Backend() {
    if (m_pendingConfirm)
        revertPreview();
    m_brightnessWriteDebounce.stop();
    m_brightnessProc.disconnect(this);
    if (m_brightnessProc.state() != QProcess::NotRunning) {
        m_brightnessProc.kill();
        m_brightnessProc.waitForFinished(1500);
    }
}

void Backend::setBrightnessEnabled(bool enabled) {
    m_brightnessEnabled = enabled;
    if (!enabled) {
        m_brightnessWriteDebounce.stop();
        m_pendingReadOutput.clear();
        m_pendingWriteOutput.clear();
        if (m_brightnessProc.state() != QProcess::NotRunning) {
            m_brightnessProc.disconnect(this);
            m_brightnessProc.kill();
            m_brightnessProc.waitForFinished(1500);
        }
        m_brightnessBusy = false;
    }
}

void Backend::ensureBrightnessBinary() {
    m_brightnessBin = m_ownsHypr ? QStandardPaths::findExecutable("omarchy-brightness-display") : QString();
}

void Backend::loadProfilesFromDisk() {
    QString err;
    m_profiles = DisplayMath::loadProfiles(m_profilesPath, &err);
    if (!err.isEmpty())
        setStatus("warn", err);
    emit profilesChanged();
}

int Backend::indexOfOutput(const QString &output) const {
    for (int i = 0; i < m_monitors.size(); ++i) {
        if (m_monitors[i].rule.output == output)
            return i;
    }
    return -1;
}

void Backend::pushUndoSnapshot() {
    m_undoStack.append({m_monitors, m_removedOutputs});
    if (m_undoStack.size() > 80)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    emit historyChanged();
}

void Backend::clearGuides() {
    if (m_guides.hasGuideX || m_guides.hasGuideY) {
        m_guides = {};
        emit guidesChanged();
    }
}

void Backend::setStatus(const QString &kind, const QString &message) {
    m_statusKind = kind;
    m_statusMessage = message;
    emit statusChanged();
}

void Backend::recomputeValidation() {
    m_issues = DisplayMath::validateRules(m_monitors);
    for (const QString &pw : m_parseWarnings)
        m_issues.append({"warning", QString(), pw});

    int errs = 0, warns = 0;
    for (const auto &issue : m_issues) {
        if (issue.severity == "error") ++errs;
        else ++warns;
    }
    m_errorCount = errs;
    m_warningCount = warns;
}

void Backend::refresh() {
    if (m_pendingConfirm)
        revertPreview();

    QString configErr;
    QFile luaFile(m_monitorsLuaPath);
    m_originalLuaText.clear();
    if (luaFile.exists()) {
        if (luaFile.open(QIODevice::ReadOnly))
            m_originalLuaText = QString::fromUtf8(luaFile.readAll());
        else
            configErr = tr("Cannot read %1.").arg(m_monitorsLuaPath);
    }

    const ParsedMonitorsLua parsed = DisplayMath::parseMonitorsLua(m_originalLuaText);
    m_parseWarnings = parsed.warnings;

    QString hyprErr;
    QList<MonitorState> live;
    if (m_hypr && m_hypr->isAvailable())
        live = m_hypr->queryMonitorsAll(&hyprErr);
    else
        hyprErr = tr("hyprctl not found. Showing saved rules from monitors.lua only.");

    m_omarchyToggles = m_hypr ? m_hypr->activeOmarchyToggles() : QStringList();
    m_monitors = DisplayMath::mergeMonitors(live, parsed);
    m_baseline = m_monitors;
    m_removedOutputs.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    clearGuides();
    recomputeValidation();

    // Keep current selection when still present, else prefer focused connected display.
    if (indexOfOutput(m_selectedOutput) < 0) {
        QString nextSel;
        for (const auto &m : m_monitors) {
            if (m.connected && m.focused) {
                nextSel = m.rule.output;
                break;
            }
        }
        if (nextSel.isEmpty()) {
            for (const auto &m : m_monitors) {
                if (m.connected) {
                    nextSel = m.rule.output;
                    break;
                }
            }
        }
        if (nextSel.isEmpty() && !m_monitors.isEmpty())
            nextSel = m_monitors.first().rule.output;
        m_selectedOutput = nextSel;
        emit selectionChanged();
    }

    emit historyChanged();
    emit stateChanged();

    if (!configErr.isEmpty())
        setStatus("error", configErr);
    else if (!hyprErr.isEmpty())
        setStatus("warn", hyprErr);
    else if (!m_omarchyToggles.isEmpty())
        setStatus("warn", tr("Active Omarchy toggle (%1) may override the laptop display on reload.")
                              .arg(m_omarchyToggles.join(", ")));
    else
        setStatus("ok", tr("Loaded %n displays.", "", connectedCount()));

    if (!m_selectedOutput.isEmpty())
        refreshBrightness(m_selectedOutput);
}

QVariantMap Backend::monitorToVariantMap(const MonitorState &m) const {
    QVariantMap map;
    map["output"] = m.rule.output;
    map["title"] = m.displayTitle();
    map["description"] = m.description;
    map["make"] = m.make;
    map["model"] = m.model;
    map["serial"] = m.serial;
    map["connected"] = m.connected;
    map["savedInConfig"] = m.savedInConfig;
    map["configUneditable"] = m.configUneditable;
    map["focused"] = m.focused;
    map["isInternal"] = m.isInternal();
    map["disabled"] = m.rule.disabled;
    map["mode"] = m.rule.mode;
    map["width"] = m.modeWidth();
    map["height"] = m.modeHeight();
    map["refreshHz"] = m.modeRefreshHz();
    map["activeWidth"] = m.activeWidth;
    map["activeHeight"] = m.activeHeight;
    map["activeRefreshHz"] = m.activeRefreshHz;
    map["physicalWidthMm"] = m.physicalWidthMm;
    map["physicalHeightMm"] = m.physicalHeightMm;
    map["x"] = m.rule.x;
    map["y"] = m.rule.y;
    map["autoPosition"] = m.rule.autoPosition;
    const QRect lr = m.logicalRect();
    map["logicalWidth"] = lr.width();
    map["logicalHeight"] = lr.height();
    map["scale"] = m.rule.scale;
    map["scaleIsAuto"] = m.rule.scaleIsAuto;
    map["transform"] = m.rule.transform;
    map["transformLabel"] = DisplayMath::transformLabel(m.rule.transform);
    map["isPortrait"] = m.isPortrait();
    map["mirror"] = m.rule.mirror;
    map["vrr"] = m.rule.vrr;
    map["vrrLabel"] = DisplayMath::vrrLabel(m.rule.vrr);
    map["bitdepth"] = m.rule.bitdepth;
    map["colorManagementPreset"] = m.colorManagementPreset;
    map["luaLine"] = DisplayMath::formatRuleLua(m.rule);

    bool modified = false;
    for (const auto &base : m_baseline) {
        if (base.rule.output == m.rule.output) {
            modified = (base.rule != m.rule);
            break;
        }
    }
    map["modified"] = modified;

    // Resolution choices
    QVariantList resList;
    const QStringList uniqueRes = DisplayMath::uniqueResolutions(m.availableModes);
    for (const QString &res : uniqueRes) {
        const auto parts = res.split('x');
        if (parts.size() != 2) continue;
        QVariantMap rm;
        rm["width"] = parts[0].toInt();
        rm["height"] = parts[1].toInt();
        rm["label"] = QString("%1 × %2").arg(parts[0], parts[1]);
        rm["value"] = res;
        resList.append(rm);
    }
    map["resolutions"] = resList;

    // Refresh choices for selected resolution
    QVariantList hzList;
    for (double hz : DisplayMath::refreshRatesForResolution(m.availableModes, m.modeWidth(), m.modeHeight())) {
        QVariantMap hm;
        hm["hz"] = hz;
        hm["label"] = QString("%1 Hz").arg(DisplayMath::formatRefresh(hz));
        hzList.append(hm);
    }
    map["refreshRates"] = hzList;

    // All modes list
    QVariantList modeList;
    for (const auto &dm : m.availableModes) {
        QVariantMap mm;
        mm["mode"] = dm.modeString();
        mm["label"] = dm.label();
        modeList.append(mm);
    }
    map["availableModes"] = modeList;

    // Clean scale presets for current mode
    QVariantList scaleList;
    for (double s : DisplayMath::scalePresetsForMode(m.modeWidth(), m.modeHeight()))
        scaleList.append(s);
    map["scalePresets"] = scaleList;

    return map;
}

QVariantList Backend::monitors() const {
    QVariantList list;
    for (const auto &m : m_monitors) {
        if (!m_showOffline && !m.connected)
            continue;
        list.append(monitorToVariantMap(m));
    }
    return list;
}

QVariantMap Backend::selectedMonitor() const {
    const int idx = indexOfOutput(m_selectedOutput);
    if (idx < 0)
        return {};
    return monitorToVariantMap(m_monitors[idx]);
}

QVariantList Backend::mirrorTargets() const {
    QVariantList list;
    QVariantMap none;
    none["output"] = "";
    none["label"] = tr("None (extended)");
    list.append(none);

    for (const auto &m : m_monitors) {
        if (m.rule.output == m_selectedOutput || !m.connected || m.rule.disabled)
            continue;
        QVariantMap item;
        item["output"] = m.rule.output;
        item["label"] = QString("%1 (%2)").arg(m.rule.output, m.displayTitle());
        list.append(item);
    }
    return list;
}

QVariantList Backend::profiles() const {
    QVariantList list;
    for (const auto &p : m_profiles) {
        QVariantMap map;
        map["name"] = p.name;
        map["updatedAt"] = p.updatedAt;
        map["notes"] = p.notes;
        map["ruleCount"] = p.rules.size();
        QStringList summary;
        for (const auto &r : p.rules) {
            if (r.disabled)
                summary.append(QString("%1 (off)").arg(r.output));
            else
                summary.append(QString("%1 %2").arg(r.output, r.mode));
        }
        map["summary"] = summary.join(" · ");
        list.append(map);
    }
    return list;
}

QVariantList Backend::issues() const {
    QVariantList list;
    for (const auto &issue : m_issues) {
        QVariantMap map;
        map["severity"] = issue.severity;
        map["output"] = issue.output;
        map["message"] = issue.message;
        list.append(map);
    }
    return list;
}

int Backend::connectedCount() const {
    int count = 0;
    for (const auto &m : m_monitors)
        if (m.connected) ++count;
    return count;
}

int Backend::offlineCount() const {
    int count = 0;
    for (const auto &m : m_monitors)
        if (!m.connected) ++count;
    return count;
}

int Backend::changeCount() const {
    int count = m_removedOutputs.size();
    for (const auto &m : m_monitors) {
        bool found = false;
        for (const auto &b : m_baseline) {
            if (b.rule.output == m.rule.output) {
                found = true;
                if (b.rule != m.rule) ++count;
                break;
            }
        }
        if (!found)
            ++count;
    }
    return count;
}

bool Backend::canApply() const {
    return hasChanges() && m_errorCount == 0 && !m_pendingConfirm;
}

int Backend::previewGdkScale() const {
    QList<MonitorRule> rules;
    for (const auto &m : m_monitors) {
        if (m.connected || m.savedInConfig)
            rules.append(m.rule);
    }
    return DisplayMath::computeGdkScale(rules);
}

QString Backend::selectedLuaPreview() const {
    const int idx = indexOfOutput(m_selectedOutput);
    if (idx < 0)
        return {};
    return DisplayMath::formatRuleLua(m_monitors[idx].rule);
}

void Backend::setShowOffline(bool show) {
    if (m_showOffline == show) return;
    m_showOffline = show;
    emit uiOptionsChanged();
    emit stateChanged();
}

void Backend::setSnapEnabled(bool snap) {
    if (m_snapEnabled == snap) return;
    m_snapEnabled = snap;
    if (!m_snapEnabled) clearGuides();
    emit uiOptionsChanged();
}

void Backend::selectMonitor(const QString &output) {
    if (output == m_selectedOutput || indexOfOutput(output) < 0)
        return;
    m_selectedOutput = output;
    emit selectionChanged();
    emit stateChanged();
    emit brightnessChanged();
    refreshBrightness(output);
}

void Backend::setMonitorEnabled(const QString &output, bool enabled) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || m_monitors[idx].rule.disabled == !enabled) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.disabled = !enabled;
    if (!enabled)
        m_monitors[idx].rule.mirror.clear();
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorResolution(const QString &output, int width, int height) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || width <= 0 || height <= 0) return;
    const auto rates = DisplayMath::refreshRatesForResolution(m_monitors[idx].availableModes, width, height);
    const double currentHz = m_monitors[idx].modeRefreshHz();
    double chosenHz = currentHz;
    if (!rates.isEmpty()) {
        double bestDiff = 1e9;
        chosenHz = rates.first();
        for (double hz : rates) {
            const double diff = std::abs(hz - currentHz);
            if (diff < bestDiff) {
                bestDiff = diff;
                chosenHz = hz;
            }
        }
    }
    const QString mode = QString("%1x%2@%3").arg(width).arg(height).arg(DisplayMath::formatRefresh(chosenHz));
    setMonitorMode(output, mode);
}

void Backend::setMonitorRefresh(const QString &output, double hz) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || hz <= 0.0) return;
    const int w = m_monitors[idx].modeWidth();
    const int h = m_monitors[idx].modeHeight();
    const QString mode = QString("%1x%2@%3").arg(w).arg(h).arg(DisplayMath::formatRefresh(hz));
    setMonitorMode(output, mode);
}

void Backend::setMonitorMode(const QString &output, const QString &modeString) {
    const int idx = indexOfOutput(output);
    const QString trimmed = modeString.trimmed();
    if (idx < 0 || trimmed.isEmpty() || m_monitors[idx].rule.mode == trimmed) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.mode = trimmed;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorScale(const QString &output, double scale, bool snapToClean) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || scale <= 0.0) return;
    const double value = snapToClean
        ? DisplayMath::cleanScale(scale, m_monitors[idx].modeWidth(), m_monitors[idx].modeHeight())
        : std::clamp(scale, 0.5, 4.0);
    if (!m_monitors[idx].rule.scaleIsAuto && std::abs(m_monitors[idx].rule.scale - value) < 0.0005)
        return;
    pushUndoSnapshot();
    m_monitors[idx].rule.scaleIsAuto = false;
    m_monitors[idx].rule.scale = value;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorScaleAuto(const QString &output, bool isAuto) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || m_monitors[idx].rule.scaleIsAuto == isAuto) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.scaleIsAuto = isAuto;
    if (!isAuto && m_monitors[idx].rule.scale <= 0.0)
        m_monitors[idx].rule.scale = 1.0;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorTransform(const QString &output, int transform) {
    const int idx = indexOfOutput(output);
    const int clamped = std::clamp(transform, 0, 7);
    if (idx < 0 || m_monitors[idx].rule.transform == clamped) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.transform = clamped;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorPosition(const QString &output, int x, int y, bool autoPosition) {
    const int idx = indexOfOutput(output);
    if (idx < 0) return;
    auto &r = m_monitors[idx].rule;
    if (r.autoPosition == autoPosition && (autoPosition || (r.x == x && r.y == y)))
        return;
    pushUndoSnapshot();
    r.autoPosition = autoPosition;
    if (!autoPosition) {
        r.x = x;
        r.y = y;
        r.position = QString("%1x%2").arg(x).arg(y);
    } else {
        r.position = "auto";
    }
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorMirror(const QString &output, const QString &mirrorTarget) {
    const int idx = indexOfOutput(output);
    const QString cleaned = mirrorTarget.trimmed();
    if (idx < 0 || m_monitors[idx].rule.mirror == cleaned) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.mirror = cleaned;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorVrr(const QString &output, int vrr) {
    const int idx = indexOfOutput(output);
    const int clamped = std::clamp(vrr, 0, 2);
    if (idx < 0 || (m_monitors[idx].rule.vrr == clamped && m_monitors[idx].rule.vrrExplicit)) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.vrr = clamped;
    m_monitors[idx].rule.vrrExplicit = true;
    recomputeValidation();
    emit stateChanged();
}

void Backend::setMonitorBitdepth(const QString &output, int bitdepth) {
    const int idx = indexOfOutput(output);
    const int norm = (bitdepth == 10 || bitdepth == 8) ? bitdepth : 0;
    if (idx < 0 || m_monitors[idx].rule.bitdepth == norm) return;
    pushUndoSnapshot();
    m_monitors[idx].rule.bitdepth = norm;
    recomputeValidation();
    emit stateChanged();
}

void Backend::removeOfflineRule(const QString &output) {
    const int idx = indexOfOutput(output);
    if (idx < 0 || m_monitors[idx].connected || m_monitors[idx].configUneditable) return;
    pushUndoSnapshot();
    m_removedOutputs.append(output);
    m_monitors.removeAt(idx);
    if (m_selectedOutput == output) {
        m_selectedOutput = m_monitors.isEmpty() ? QString() : m_monitors.first().rule.output;
        emit selectionChanged();
    }
    recomputeValidation();
    emit stateChanged();
    setStatus("info", tr("Queued removal of saved rule for %1. Apply to write monitors.lua.").arg(output));
}

void Backend::beginDrag(const QString &output) {
    const int idx = indexOfOutput(output);
    if (idx < 0) return;
    m_dragging = true;
    m_dragRecordedUndo = false;
    m_dragOutput = output;
    selectMonitor(output);
}

void Backend::dragMonitor(const QString &output, int desiredX, int desiredY, int thresholdPx) {
    if (!m_dragging || output != m_dragOutput) return;
    const int idx = indexOfOutput(output);
    if (idx < 0) return;

    int targetX = desiredX;
    int targetY = desiredY;
    SnapResult guides;

    if (m_snapEnabled) {
        QList<QRect> rects;
        QList<int> realIndices;
        int movingSnapIdx = -1;
        for (int i = 0; i < m_monitors.size(); ++i) {
            if (!m_showOffline && !m_monitors[i].connected)
                continue;
            if (m_monitors[i].rule.disabled && i != idx)
                continue;
            if (i == idx)
                movingSnapIdx = rects.size();
            rects.append(m_monitors[i].logicalRect());
            realIndices.append(i);
        }
        if (movingSnapIdx >= 0) {
            guides = DisplayMath::computeSnap(movingSnapIdx, desiredX, desiredY, rects, thresholdPx);
            targetX = guides.x;
            targetY = guides.y;
        }
    }

    auto &r = m_monitors[idx].rule;
    const bool moved = r.autoPosition || r.x != targetX || r.y != targetY;
    if (moved && !m_dragRecordedUndo) {
        pushUndoSnapshot();
        m_dragRecordedUndo = true;
    }
    if (moved) {
        r.autoPosition = false;
        r.x = targetX;
        r.y = targetY;
        r.position = QString("%1x%2").arg(targetX).arg(targetY);
        recomputeValidation();
        emit stateChanged();
    }
    if (guides.hasGuideX != m_guides.hasGuideX || guides.guideX != m_guides.guideX
        || guides.hasGuideY != m_guides.hasGuideY || guides.guideY != m_guides.guideY) {
        m_guides = guides;
        emit guidesChanged();
    }
}

void Backend::endDrag() {
    m_dragging = false;
    m_dragRecordedUndo = false;
    m_dragOutput.clear();
    clearGuides();
}

void Backend::nudgeSelected(int dx, int dy) {
    const int idx = indexOfOutput(m_selectedOutput);
    if (idx < 0 || (dx == 0 && dy == 0)) return;
    const auto &r = m_monitors[idx].rule;
    setMonitorPosition(m_selectedOutput, r.x + dx, r.y + dy, false);
}

void Backend::alignSelected(const QString &alignment) {
    const int idx = indexOfOutput(m_selectedOutput);
    if (idx < 0) return;
    if (alignment == "origin") {
        setMonitorPosition(m_selectedOutput, 0, 0, false);
        return;
    }

    // Align against the first other visible enabled monitor (preferring focused/internal).
    int refIdx = -1;
    for (int i = 0; i < m_monitors.size(); ++i) {
        if (i == idx || (!m_showOffline && !m_monitors[i].connected) || m_monitors[i].rule.disabled)
            continue;
        if (m_monitors[i].isInternal() || refIdx < 0) {
            refIdx = i;
            if (m_monitors[i].isInternal()) break;
        }
    }
    if (refIdx < 0) return;

    const QRect moving = m_monitors[idx].logicalRect();
    const QRect ref = m_monitors[refIdx].logicalRect();
    int nx = moving.left();
    int ny = moving.top();

    if (alignment == "centerAbove") {
        nx = ref.left() + (ref.width() - moving.width()) / 2;
        ny = ref.top() - moving.height();
    } else if (alignment == "centerBelow") {
        nx = ref.left() + (ref.width() - moving.width()) / 2;
        ny = ref.top() + ref.height();
    } else if (alignment == "leftOf") {
        nx = ref.left() - moving.width();
        ny = ref.top() + (ref.height() - moving.height()) / 2;
    } else if (alignment == "rightOf") {
        nx = ref.left() + ref.width();
        ny = ref.top() + (ref.height() - moving.height()) / 2;
    } else if (alignment == "alignTop") {
        ny = ref.top();
    } else if (alignment == "alignBottom") {
        ny = ref.top() + ref.height() - moving.height();
    }
    setMonitorPosition(m_selectedOutput, nx, ny, false);
}

void Backend::normalizeOrigin() {
    if (m_monitors.isEmpty()) return;
    int anchorIdx = indexOfOutput(m_selectedOutput);
    if (anchorIdx < 0) anchorIdx = 0;
    const int ox = m_monitors[anchorIdx].rule.x;
    const int oy = m_monitors[anchorIdx].rule.y;
    if (ox == 0 && oy == 0 && !m_monitors[anchorIdx].rule.autoPosition) return;

    pushUndoSnapshot();
    for (auto &m : m_monitors) {
        m.rule.autoPosition = false;
        m.rule.x -= ox;
        m.rule.y -= oy;
        m.rule.position = QString("%1x%2").arg(m.rule.x).arg(m.rule.y);
    }
    recomputeValidation();
    emit stateChanged();
}

void Backend::undo() {
    if (m_undoStack.isEmpty()) return;
    m_redoStack.append({m_monitors, m_removedOutputs});
    const Snapshot prev = m_undoStack.takeLast();
    m_monitors = prev.monitors;
    m_removedOutputs = prev.removedOutputs;
    recomputeValidation();
    emit historyChanged();
    emit stateChanged();
}

void Backend::redo() {
    if (m_redoStack.isEmpty()) return;
    m_undoStack.append({m_monitors, m_removedOutputs});
    const Snapshot next = m_redoStack.takeLast();
    m_monitors = next.monitors;
    m_removedOutputs = next.removedOutputs;
    recomputeValidation();
    emit historyChanged();
    emit stateChanged();
}

void Backend::discardChanges() {
    if (m_pendingConfirm) {
        revertPreview();
        return;
    }
    if (!hasChanges()) return;
    pushUndoSnapshot();
    m_monitors = m_baseline;
    m_removedOutputs.clear();
    recomputeValidation();
    emit stateChanged();
    setStatus("info", tr("Changes discarded."));
}

bool Backend::applyRulesToHyprland(const QList<MonitorState> &fromStates,
                                   const QList<MonitorState> &toStates,
                                   QString *errorOut) const {
    if (!m_hypr || !m_hypr->isAvailable())
        return true;

    QHash<QString, MonitorRule> prevByOutput;
    for (const auto &s : fromStates)
        prevByOutput.insert(s.rule.output, s.rule);

    // Disable outputs first so coordinates/mirrors don't momentarily conflict.
    for (const auto &s : toStates) {
        if (!s.connected) continue;
        const bool hadRule = prevByOutput.contains(s.rule.output);
        const MonitorRule prev = prevByOutput.value(s.rule.output);
        if (!hadRule || prev == s.rule) continue;
        if (!s.rule.disabled) continue;

        const QString expr = DisplayMath::formatEvalLua(s.rule, false, true);
        if (!m_hypr->evalLua(expr, errorOut))
            return false;
    }

    for (const auto &s : toStates) {
        if (!s.connected || s.rule.disabled) continue;
        const bool hadRule = prevByOutput.contains(s.rule.output);
        const MonitorRule prev = prevByOutput.value(s.rule.output);
        if (hadRule && prev == s.rule) continue;

        const bool clearMirror = hadRule && !prev.mirror.isEmpty() && s.rule.mirror.isEmpty();
        const bool reenable = hadRule && prev.disabled && !s.rule.disabled;
        const QString expr = DisplayMath::formatEvalLua(s.rule, clearMirror, reenable);
        if (!m_hypr->evalLua(expr, errorOut))
            return false;
    }
    return true;
}

bool Backend::applyPreview() {
    recomputeValidation();
    if (m_errorCount > 0) {
        setStatus("error", tr("Resolve validation errors before applying."));
        return false;
    }
    if (!hasChanges()) {
        setStatus("info", tr("No pending changes to apply."));
        return false;
    }

    m_prePreviewSnapshot = m_baseline;
    m_previewTargetSnapshot = m_monitors;

    QString err;
    if (!applyRulesToHyprland(m_prePreviewSnapshot, m_previewTargetSnapshot, &err)) {
        // Attempt best-effort rollback of any partial eval that ran.
        applyRulesToHyprland(m_previewTargetSnapshot, m_prePreviewSnapshot, nullptr);
        setStatus("error", tr("Preview failed: %1").arg(err));
        return false;
    }

    // Check if only offline rules changed (no live display touched).
    bool liveChanged = false;
    for (const auto &m : m_previewTargetSnapshot) {
        if (!m.connected) continue;
        for (const auto &b : m_prePreviewSnapshot) {
            if (b.rule.output == m.rule.output && b.rule != m.rule) {
                liveChanged = true;
                break;
            }
        }
        if (liveChanged) break;
    }

    if (!liveChanged || !hyprctlAvailable()) {
        return confirmApply();
    }

    m_pendingConfirm = true;
    m_revertSecondsLeft = m_revertDuration;
    m_revertTimer.start();
    emit previewChanged();
    emit stateChanged();
    setStatus("warn", tr("Preview active. Keep changes within %n s or they revert automatically.", "", m_revertSecondsLeft));
    return true;
}

bool Backend::confirmApply() {
    m_revertTimer.stop();
    const bool wasPending = m_pendingConfirm;
    m_pendingConfirm = false;
    m_revertSecondsLeft = 0;
    emit previewChanged();

    // Only write rules that are saved already or changed (plus all connected if any changed).
    QList<MonitorRule> rulesToWrite;
    for (const auto &m : m_monitors) {
        if (m.configUneditable) continue;
        bool modified = false;
        bool foundInBaseline = false;
        for (const auto &b : m_baseline) {
            if (b.rule.output == m.rule.output) {
                foundInBaseline = true;
                modified = (b.rule != m.rule);
                break;
            }
        }
        if (m.savedInConfig || modified || !foundInBaseline)
            rulesToWrite.append(m.rule);
    }

    const int gdkScale = previewGdkScale();
    QString err;
    const QString updatedLua = DisplayMath::updateMonitorsLua(
        m_originalLuaText, rulesToWrite, m_removedOutputs, gdkScale, &err);
    if (!err.isEmpty()) {
        if (wasPending)
            applyRulesToHyprland(m_previewTargetSnapshot, m_prePreviewSnapshot, nullptr);
        setStatus("error", err);
        emit stateChanged();
        return false;
    }

    QString backupPath;
    if (!DisplayMath::writeFileAtomic(m_monitorsLuaPath, updatedLua.toUtf8(), true, &backupPath, &err)) {
        if (wasPending)
            applyRulesToHyprland(m_previewTargetSnapshot, m_prePreviewSnapshot, nullptr);
        setStatus("error", err);
        emit stateChanged();
        return false;
    }

    m_originalLuaText = updatedLua;
    if (m_hypr && m_hypr->isAvailable()) {
        if (!m_hypr->reload(&err)) {
            setStatus("error", tr("Saved monitors.lua, but hyprctl reload failed: %1").arg(err));
            emit stateChanged();
            return false;
        }
        const QStringList cfgErrors = m_hypr->configErrors();
        if (!cfgErrors.isEmpty()) {
            setStatus("error", tr("Hyprland config errors: %1").arg(cfgErrors.join(" | ")));
            emit stateChanged();
            return false;
        }
    }

    for (auto &m : m_monitors) {
        if (!m.configUneditable)
            m.savedInConfig = true;
    }
    m_baseline = m_monitors;
    m_removedOutputs.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    recomputeValidation();
    emit historyChanged();
    emit stateChanged();
    setStatus("ok", tr("Saved monitors.lua and reloaded Hyprland."));
    return true;
}

void Backend::revertPreview() {
    m_revertTimer.stop();
    const bool wasPending = m_pendingConfirm;
    m_pendingConfirm = false;
    m_revertSecondsLeft = 0;
    if (wasPending) {
        QString err;
        applyRulesToHyprland(m_previewTargetSnapshot, m_prePreviewSnapshot, &err);
        if (!err.isEmpty())
            setStatus("error", tr("Revert reported an error: %1").arg(err));
        else
            setStatus("info", tr("Reverted to the previous display configuration."));
    }
    emit previewChanged();
    emit stateChanged();
}

bool Backend::restoreLastBackup() {
    QString err;
    if (!DisplayMath::restoreBackupFile(m_monitorsLuaPath, &err)) {
        setStatus("error", err);
        return false;
    }
    if (m_hypr && m_hypr->isAvailable()) {
        m_hypr->reload(&err);
        const QStringList cfgErrors = m_hypr->configErrors();
        if (!cfgErrors.isEmpty()) {
            setStatus("error", tr("Restored backup, but configerrors reported: %1").arg(cfgErrors.join(" | ")));
            refresh();
            return false;
        }
    }
    refresh();
    setStatus("ok", tr("Restored previous monitors.lua backup."));
    return true;
}

void Backend::identifyDisplays() {
    m_identifyVisible = true;
    emit identifyChanged();
    m_identifyTimer.start();
}

void Backend::dismissIdentify() {
    m_identifyTimer.stop();
    if (!m_identifyVisible) return;
    m_identifyVisible = false;
    emit identifyChanged();
}

bool Backend::saveProfile(const QString &name, const QString &notes) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        setStatus("warn", tr("Enter a profile name first."));
        return false;
    }
    LayoutProfile profile;
    profile.name = trimmed;
    profile.notes = notes.trimmed();
    profile.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    for (const auto &m : m_monitors)
        profile.rules.append(m.rule);

    bool replaced = false;
    for (auto &existing : m_profiles) {
        if (existing.name.compare(trimmed, Qt::CaseInsensitive) == 0) {
            existing = profile;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        m_profiles.append(profile);

    QString err;
    if (!DisplayMath::saveProfiles(m_profilesPath, m_profiles, &err)) {
        setStatus("error", err);
        return false;
    }
    emit profilesChanged();
    setStatus("ok", replaced ? tr("Updated profile '%1'.").arg(trimmed)
                             : tr("Saved profile '%1'.").arg(trimmed));
    return true;
}

bool Backend::loadProfile(const QString &name) {
    const LayoutProfile *found = nullptr;
    for (const auto &p : m_profiles) {
        if (p.name.compare(name.trimmed(), Qt::CaseInsensitive) == 0) {
            found = &p;
            break;
        }
    }
    if (!found) {
        setStatus("warn", tr("Profile '%1' not found.").arg(name));
        return false;
    }

    pushUndoSnapshot();
    for (const auto &pr : found->rules) {
        const int idx = indexOfOutput(pr.output);
        if (idx >= 0) {
            MonitorRule updated = pr;
            updated.extraFields = m_monitors[idx].rule.extraFields.isEmpty()
                ? pr.extraFields : m_monitors[idx].rule.extraFields;
            m_monitors[idx].rule = updated;
        } else {
            MonitorState offline;
            offline.rule = pr;
            offline.connected = false;
            offline.savedInConfig = false;
            int w = 0, h = 0;
            double hz = 0.0;
            if (DisplayMath::parseModeString(pr.mode, &w, &h, &hz)) {
                offline.activeWidth = w;
                offline.activeHeight = h;
                offline.activeRefreshHz = hz > 0.0 ? hz : 60.0;
            }
            m_monitors.append(offline);
        }
    }
    recomputeValidation();
    emit stateChanged();
    setStatus("info", tr("Loaded profile '%1'. Click Apply to preview safely.").arg(found->name));
    return true;
}

bool Backend::renameProfile(const QString &oldName, const QString &newName) {
    const QString target = newName.trimmed();
    if (target.isEmpty()) {
        setStatus("warn", tr("Profile name cannot be empty."));
        return false;
    }
    for (const auto &p : m_profiles) {
        if (p.name.compare(target, Qt::CaseInsensitive) == 0
            && p.name.compare(oldName, Qt::CaseInsensitive) != 0) {
            setStatus("warn", tr("A profile named '%1' already exists.").arg(target));
            return false;
        }
    }
    for (auto &p : m_profiles) {
        if (p.name.compare(oldName, Qt::CaseInsensitive) == 0) {
            p.name = target;
            p.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            QString err;
            if (!DisplayMath::saveProfiles(m_profilesPath, m_profiles, &err)) {
                setStatus("error", err);
                return false;
            }
            emit profilesChanged();
            setStatus("ok", tr("Renamed profile to '%1'.").arg(target));
            return true;
        }
    }
    return false;
}

bool Backend::deleteProfile(const QString &name) {
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].name.compare(name.trimmed(), Qt::CaseInsensitive) == 0) {
            const QString removed = m_profiles[i].name;
            m_profiles.removeAt(i);
            QString err;
            if (!DisplayMath::saveProfiles(m_profilesPath, m_profiles, &err)) {
                setStatus("error", err);
                return false;
            }
            emit profilesChanged();
            setStatus("info", tr("Deleted profile '%1'.").arg(removed));
            return true;
        }
    }
    return false;
}

int Backend::brightness() const {
    return m_brightnessCache.value(m_selectedOutput, -1);
}

bool Backend::brightnessSupported() const {
    return m_brightnessSupportCache.value(m_selectedOutput, false);
}

void Backend::refreshBrightness(const QString &output) {
    if (!m_brightnessEnabled) return;
    const QString target = output.isEmpty() ? m_selectedOutput : output;
    if (target.isEmpty()) return;
    const int idx = indexOfOutput(target);
    if (idx < 0 || !m_monitors[idx].connected || m_monitors[idx].rule.disabled) {
        if (target == m_selectedOutput) {
            m_brightnessError = tr("Connect and enable this display to adjust brightness.");
            emit brightnessChanged();
        }
        return;
    }
    if (m_brightnessBin.isEmpty()) {
        if (target == m_selectedOutput) {
            m_brightnessError = tr("omarchy-brightness-display not found.");
            emit brightnessChanged();
        }
        return;
    }
    m_pendingReadOutput = target;
    startNextBrightnessJob();
}

void Backend::setBrightness(const QString &output, int percent) {
    if (!m_brightnessEnabled) return;
    const QString target = output.isEmpty() ? m_selectedOutput : output;
    if (target.isEmpty() || m_brightnessBin.isEmpty()) return;
    const int clamped = std::clamp(percent, 1, 100);
    m_brightnessCache.insert(target, clamped);
    m_brightnessSupportCache.insert(target, true);
    m_pendingWriteOutput = target;
    m_pendingWritePercent = clamped;
    emit brightnessChanged();
    m_brightnessWriteDebounce.start();
}

void Backend::scheduleBrightnessWrite(const QString &output, int percent) {
    setBrightness(output, percent);
}

void Backend::startNextBrightnessJob() {
    if (m_brightnessBusy || m_brightnessProc.state() != QProcess::NotRunning)
        return;
    if (!m_pendingWriteOutput.isEmpty() && m_pendingWritePercent >= 1) {
        m_activeBrightnessOutput = m_pendingWriteOutput;
        m_activeBrightnessIsWrite = true;
        const int pct = m_pendingWritePercent;
        m_pendingWriteOutput.clear();
        m_pendingWritePercent = -1;
        m_brightnessBusy = true;
        emit brightnessChanged();
        m_brightnessProc.start(m_brightnessBin, {"--no-osd", "--monitor", m_activeBrightnessOutput,
                                                   QString("%1%").arg(pct)});
        return;
    }
    if (!m_pendingReadOutput.isEmpty()) {
        m_activeBrightnessOutput = m_pendingReadOutput;
        m_activeBrightnessIsWrite = false;
        m_pendingReadOutput.clear();
        m_brightnessBusy = true;
        emit brightnessChanged();
        m_brightnessProc.start(m_brightnessBin, {"--no-osd", "--monitor", m_activeBrightnessOutput});
    }
}
