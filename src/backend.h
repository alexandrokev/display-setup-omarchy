#pragma once

#include "hypr_client.h"
#include "monitors_model.h"

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY stateChanged)
    Q_PROPERTY(QString selectedOutput READ selectedOutput NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectedMonitor READ selectedMonitor NOTIFY stateChanged)
    Q_PROPERTY(QVariantList mirrorTargets READ mirrorTargets NOTIFY stateChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList issues READ issues NOTIFY stateChanged)
    Q_PROPERTY(QStringList omarchyToggles READ omarchyToggles NOTIFY stateChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY stateChanged)
    Q_PROPERTY(int warningCount READ warningCount NOTIFY stateChanged)
    Q_PROPERTY(int connectedCount READ connectedCount NOTIFY stateChanged)
    Q_PROPERTY(int offlineCount READ offlineCount NOTIFY stateChanged)
    Q_PROPERTY(bool showOffline READ showOffline WRITE setShowOffline NOTIFY uiOptionsChanged)
    Q_PROPERTY(bool snapEnabled READ snapEnabled WRITE setSnapEnabled NOTIFY uiOptionsChanged)
    Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY stateChanged)
    Q_PROPERTY(int changeCount READ changeCount NOTIFY stateChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY stateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool pendingConfirm READ pendingConfirm NOTIFY previewChanged)
    Q_PROPERTY(int revertSecondsLeft READ revertSecondsLeft NOTIFY previewChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString statusKind READ statusKind NOTIFY statusChanged)
    Q_PROPERTY(bool lastBackupAvailable READ lastBackupAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool identifyVisible READ identifyVisible NOTIFY identifyChanged)
    Q_PROPERTY(QString monitorsLuaPath READ monitorsLuaPath CONSTANT)
    Q_PROPERTY(int previewGdkScale READ previewGdkScale NOTIFY stateChanged)
    Q_PROPERTY(bool hasGuideX READ hasGuideX NOTIFY guidesChanged)
    Q_PROPERTY(int guideX READ guideX NOTIFY guidesChanged)
    Q_PROPERTY(bool hasGuideY READ hasGuideY NOTIFY guidesChanged)
    Q_PROPERTY(int guideY READ guideY NOTIFY guidesChanged)
    Q_PROPERTY(int brightness READ brightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool brightnessSupported READ brightnessSupported NOTIFY brightnessChanged)
    Q_PROPERTY(bool brightnessBusy READ brightnessBusy NOTIFY brightnessChanged)
    Q_PROPERTY(QString brightnessError READ brightnessError NOTIFY brightnessChanged)
    Q_PROPERTY(QString selectedLuaPreview READ selectedLuaPreview NOTIFY stateChanged)
    Q_PROPERTY(bool hyprctlAvailable READ hyprctlAvailable CONSTANT)

public:
    explicit Backend(HyprClient *hypr = nullptr,
                     const QString &monitorsLuaPath = {},
                     const QString &profilesPath = {},
                     QObject *parent = nullptr);
    ~Backend() override;

    QVariantList monitors() const;
    QString selectedOutput() const { return m_selectedOutput; }
    QVariantMap selectedMonitor() const;
    QVariantList mirrorTargets() const;
    QVariantList profiles() const;
    QVariantList issues() const;
    QStringList omarchyToggles() const { return m_omarchyToggles; }
    int errorCount() const { return m_errorCount; }
    int warningCount() const { return m_warningCount; }
    int connectedCount() const;
    int offlineCount() const;
    bool showOffline() const { return m_showOffline; }
    bool snapEnabled() const { return m_snapEnabled; }
    bool hasChanges() const { return changeCount() > 0; }
    int changeCount() const;
    bool canApply() const;
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    bool pendingConfirm() const { return m_pendingConfirm; }
    int revertSecondsLeft() const { return m_revertSecondsLeft; }
    QString statusMessage() const { return m_statusMessage; }
    QString statusKind() const { return m_statusKind; }
    bool lastBackupAvailable() const { return !DisplayMath::latestBackupPath(m_monitorsLuaPath).isEmpty(); }
    bool identifyVisible() const { return m_identifyVisible; }
    QString monitorsLuaPath() const { return m_monitorsLuaPath; }
    int previewGdkScale() const;
    bool hasGuideX() const { return m_guides.hasGuideX; }
    int guideX() const { return m_guides.guideX; }
    bool hasGuideY() const { return m_guides.hasGuideY; }
    int guideY() const { return m_guides.guideY; }
    int brightness() const;
    bool brightnessSupported() const;
    bool brightnessBusy() const { return m_brightnessBusy; }
    QString brightnessError() const { return m_brightnessError; }
    QString selectedLuaPreview() const;
    bool hyprctlAvailable() const { return m_hypr && m_hypr->isAvailable(); }

    void setShowOffline(bool show);
    void setSnapEnabled(bool snap);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectMonitor(const QString &output);
    Q_INVOKABLE void setMonitorEnabled(const QString &output, bool enabled);
    Q_INVOKABLE void setMonitorResolution(const QString &output, int width, int height);
    Q_INVOKABLE void setMonitorRefresh(const QString &output, double hz);
    Q_INVOKABLE void setMonitorMode(const QString &output, const QString &modeString);
    Q_INVOKABLE void setMonitorScale(const QString &output, double scale, bool snapToClean = true);
    Q_INVOKABLE void setMonitorScaleAuto(const QString &output, bool isAuto);
    Q_INVOKABLE void setMonitorTransform(const QString &output, int transform);
    Q_INVOKABLE void setMonitorPosition(const QString &output, int x, int y, bool autoPosition = false);
    Q_INVOKABLE void setMonitorMirror(const QString &output, const QString &mirrorTarget);
    Q_INVOKABLE void setMonitorVrr(const QString &output, int vrr);
    Q_INVOKABLE void setMonitorBitdepth(const QString &output, int bitdepth);
    Q_INVOKABLE void removeOfflineRule(const QString &output);

    Q_INVOKABLE void beginDrag(const QString &output);
    Q_INVOKABLE void dragMonitor(const QString &output, int desiredX, int desiredY, int thresholdPx = 24);
    Q_INVOKABLE void endDrag();
    Q_INVOKABLE void nudgeSelected(int dx, int dy);
    Q_INVOKABLE void alignSelected(const QString &alignment);
    Q_INVOKABLE void normalizeOrigin();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void discardChanges();

    Q_INVOKABLE bool applyPreview();
    Q_INVOKABLE bool confirmApply();
    Q_INVOKABLE void revertPreview();
    Q_INVOKABLE bool restoreLastBackup();

    Q_INVOKABLE void identifyDisplays();
    Q_INVOKABLE void dismissIdentify();

    Q_INVOKABLE bool saveProfile(const QString &name, const QString &notes = {});
    Q_INVOKABLE bool loadProfile(const QString &name);
    Q_INVOKABLE bool renameProfile(const QString &oldName, const QString &newName);
    Q_INVOKABLE bool deleteProfile(const QString &name);

    Q_INVOKABLE void refreshBrightness(const QString &output = {});
    Q_INVOKABLE void setBrightness(const QString &output, int percent);

    // Used by CLI or tests to inspect current rules directly.
    const QList<MonitorState> &monitorStates() const { return m_monitors; }
    const QList<LayoutProfile> &layoutProfiles() const { return m_profiles; }

    void setRevertDurationSeconds(int seconds) { m_revertDuration = std::max(1, seconds); }
    void setBrightnessEnabled(bool enabled);

signals:
    void stateChanged();
    void selectionChanged();
    void uiOptionsChanged();
    void historyChanged();
    void previewChanged();
    void statusChanged();
    void profilesChanged();
    void identifyChanged();
    void guidesChanged();
    void brightnessChanged();

private:
    struct Snapshot {
        QList<MonitorState> monitors;
        QStringList removedOutputs;
    };

    int indexOfOutput(const QString &output) const;
    void pushUndoSnapshot();
    void clearGuides();
    void recomputeValidation();
    void setStatus(const QString &kind, const QString &message);
    void loadProfilesFromDisk();
    bool applyRulesToHyprland(const QList<MonitorState> &fromStates,
                              const QList<MonitorState> &toStates,
                              QString *errorOut) const;
    void startNextBrightnessJob();
    void ensureBrightnessBinary();
    void scheduleBrightnessWrite(const QString &output, int percent);
    QVariantMap monitorToVariantMap(const MonitorState &m) const;

    HyprClient *m_hypr = nullptr;
    bool m_ownsHypr = false;
    QString m_monitorsLuaPath;
    QString m_profilesPath;
    QString m_originalLuaText;
    QStringList m_parseWarnings;
    QStringList m_omarchyToggles;

    QList<MonitorState> m_baseline;
    QList<MonitorState> m_monitors;
    QStringList m_removedOutputs;
    QString m_selectedOutput;
    QList<ValidationIssue> m_issues;
    int m_errorCount = 0;
    int m_warningCount = 0;

    QList<Snapshot> m_undoStack;
    QList<Snapshot> m_redoStack;
    bool m_dragging = false;
    bool m_dragRecordedUndo = false;
    QString m_dragOutput;
    SnapResult m_guides;

    bool m_showOffline = true;
    bool m_snapEnabled = true;

    bool m_pendingConfirm = false;
    int m_revertDuration = 15;
    int m_revertSecondsLeft = 0;
    QTimer m_revertTimer;
    QList<MonitorState> m_prePreviewSnapshot;
    QList<MonitorState> m_previewTargetSnapshot;

    bool m_identifyVisible = false;
    QTimer m_identifyTimer;

    QList<LayoutProfile> m_profiles;

    QString m_statusKind = "info";
    QString m_statusMessage;

    // Async brightness state (coalesced so dragging a slider stays snappy)
    bool m_brightnessEnabled = true;
    QString m_brightnessBin;
    QHash<QString, int> m_brightnessCache;
    QHash<QString, bool> m_brightnessSupportCache;
    QString m_brightnessError;
    QProcess m_brightnessProc;
    QTimer m_brightnessWriteDebounce;
    QString m_activeBrightnessOutput;
    bool m_activeBrightnessIsWrite = false;
    bool m_brightnessBusy = false;
    QString m_pendingReadOutput;
    QString m_pendingWriteOutput;
    int m_pendingWritePercent = -1;
};
