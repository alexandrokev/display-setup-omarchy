#pragma once

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QRect>
#include <QString>
#include <QStringList>

struct DisplayMode {
    int width = 0;
    int height = 0;
    double refreshHz = 0.0;

    QString modeString() const;
    QString resolutionString() const;
    QString label() const;
    bool operator==(const DisplayMode &other) const;
};

struct MonitorRule {
    QString output;
    QString mode = "preferred";
    QString position = "auto";
    int x = 0;
    int y = 0;
    bool autoPosition = true;
    double scale = 1.0;
    bool scaleIsAuto = false;
    int transform = 0;      // 0..7
    QString mirror;         // empty when not mirroring
    int vrr = 0;            // 0 = off, 1 = on, 2 = fullscreen only
    bool vrrExplicit = false;
    int bitdepth = 0;       // 0 = default, 8, 10
    bool disabled = false;
    QList<QPair<QString, QString>> extraFields;

    bool operator==(const MonitorRule &other) const;
    bool operator!=(const MonitorRule &other) const { return !(*this == other); }
};

struct MonitorState {
    MonitorRule rule;
    bool connected = false;
    bool savedInConfig = false;
    bool configUneditable = false;
    QString description;
    QString make;
    QString model;
    QString serial;
    int physicalWidthMm = 0;
    int physicalHeightMm = 0;
    int activeWidth = 0;
    int activeHeight = 0;
    double activeRefreshHz = 0.0;
    bool focused = false;
    bool dpmsStatus = true;
    bool liveVrr = false;
    QString liveMirrorOf;
    QString currentFormat;
    QString colorManagementPreset;
    QList<DisplayMode> availableModes;

    int modeWidth() const;
    int modeHeight() const;
    double modeRefreshHz() const;
    int logicalWidth() const;
    int logicalHeight() const;
    bool isPortrait() const { return (rule.transform % 2) == 1; }
    bool isInternal() const;
    QRect logicalRect() const;
    QString displayTitle() const;
};

struct ParsedMonitorsLua {
    int gdkScale = 1;
    bool hasGdkScaleVar = false;
    double defaultMonitorScale = 1.0;
    bool defaultMonitorScaleIsAuto = false;
    bool hasCatchAll = false;
    int catchAllLine = -1;
    QList<MonitorRule> rules;
    QHash<QString, int> ruleLines;      // output -> 0-based line index
    QStringList uneditableOutputs;      // multi-line or duplicate output rules
    QStringList warnings;
};

struct ValidationIssue {
    QString severity;   // "error" or "warning"
    QString output;     // optional monitor name
    QString message;
};

struct SnapResult {
    int x = 0;
    int y = 0;
    bool hasGuideX = false;
    int guideX = 0;
    bool hasGuideY = false;
    int guideY = 0;
};

struct LayoutProfile {
    QString name;
    QString updatedAt;
    QString notes;
    QList<MonitorRule> rules;
};

namespace DisplayMath {

bool isSafeOutputName(const QString &name);
bool isSafeLuaValueString(const QString &value);
QString escapeLuaString(const QString &value);

QString formatNumber(double value, int maxDecimals = 2);
QString formatRefresh(double hz);
bool parseModeString(const QString &mode, int *width, int *height, double *hz);
bool parsePositionString(const QString &position, int *x, int *y, bool *isAuto);
DisplayMode parseAvailableMode(const QString &raw);
QList<DisplayMode> uniqueSortedModes(const QList<DisplayMode> &modes);
QList<QString> uniqueResolutions(const QList<DisplayMode> &modes);
QList<double> refreshRatesForResolution(const QList<DisplayMode> &modes, int width, int height);
int findMatchingModeIndex(const QList<DisplayMode> &modes, const QString &mode);

double cleanScale(double requested, int width, int height);
QList<double> scalePresetsForMode(int width, int height);
int computeGdkScale(const QList<MonitorRule> &rules);

QString transformLabel(int transform);
QString vrrLabel(int vrr);

QRect logicalRectForRule(const MonitorRule &rule, int fallbackWidth, int fallbackHeight);
SnapResult computeSnap(int movingIndex, int desiredX, int desiredY,
                       const QList<QRect> &rects, int thresholdPx);

QList<MonitorState> mergeMonitors(const QList<MonitorState> &liveMonitors,
                                  const ParsedMonitorsLua &parsed);
QList<ValidationIssue> validateRules(const QList<MonitorState> &monitors);

// Lua config parsing & updating
ParsedMonitorsLua parseMonitorsLua(const QString &text);
QString formatRuleLua(const MonitorRule &rule);
QString formatEvalLua(const MonitorRule &rule, bool clearMirror = false, bool forceDisableFlag = false);
QString updateMonitorsLua(const QString &originalText,
                          const QList<MonitorRule> &rulesToWrite,
                          const QStringList &removedOutputs,
                          int gdkScale,
                          QString *error = nullptr);
QString defaultMonitorsLuaTemplate(int gdkScale = 1);

// Paths & atomic file I/O
QString defaultMonitorsLuaPath();
QString defaultProfilesPath();
bool writeFileAtomic(const QString &path, const QByteArray &data, bool createBackups,
                     QString *backupPathOut = nullptr, QString *errorOut = nullptr);
bool restoreBackupFile(const QString &monitorsLuaPath, QString *errorOut = nullptr);
QString latestBackupPath(const QString &monitorsLuaPath);

// JSON serialization (CLI + profiles)
QJsonObject ruleToJson(const MonitorRule &rule);
MonitorRule ruleFromJson(const QJsonObject &obj);
QJsonObject monitorStateToJson(const MonitorState &m);
QList<LayoutProfile> loadProfiles(const QString &path, QString *errorOut = nullptr);
bool saveProfiles(const QString &path, const QList<LayoutProfile> &profiles, QString *errorOut = nullptr);

} // namespace DisplayMath
