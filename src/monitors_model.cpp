#include "monitors_model.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace {

bool isNear(double a, double b, double eps = 0.05) {
    return std::abs(a - b) <= eps;
}

QString stripLuaComment(const QString &line) {
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if ((inSingle || inDouble) && c == '\\') {
            escaped = true;
            continue;
        }
        if (!inSingle && c == '"') {
            inDouble = !inDouble;
        } else if (!inDouble && c == '\'') {
            inSingle = !inSingle;
        } else if (!inSingle && !inDouble && c == '-' && i + 1 < line.size() && line[i + 1] == '-') {
            return line.left(i);
        }
    }
    return line;
}

QString unquoteLuaString(const QString &raw) {
    const QString s = raw.trimmed();
    if (s.size() < 2)
        return s;
    const QChar q = s.front();
    if ((q != '"' && q != '\'') || s.back() != q)
        return s;
    QString out;
    out.reserve(s.size() - 2);
    for (int i = 1; i < s.size() - 1; ++i) {
        const QChar c = s[i];
        if (c == '\\' && i + 1 < s.size() - 1) {
            const QChar next = s[++i];
            if (next == 'n') out.append('\n');
            else if (next == 't') out.append('\t');
            else if (next == 'r') out.append('\r');
            else out.append(next);
        } else {
            out.append(c);
        }
    }
    return out;
}

bool isQuotedLuaString(const QString &raw) {
    const QString s = raw.trimmed();
    return s.size() >= 2 && ((s.front() == '"' && s.back() == '"') ||
                             (s.front() == '\'' && s.back() == '\''));
}

// Splits a Lua table body into top-level key=value entries, respecting quotes and nested braces.
QList<QPair<QString, QString>> splitLuaTableFields(const QString &body) {
    QList<QPair<QString, QString>> result;
    QStringList parts;
    int depthBrace = 0;
    int depthParen = 0;
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;
    int start = 0;

    for (int i = 0; i < body.size(); ++i) {
        const QChar c = body[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if ((inSingle || inDouble) && c == '\\') {
            escaped = true;
            continue;
        }
        if (!inSingle && c == '"') {
            inDouble = !inDouble;
        } else if (!inDouble && c == '\'') {
            inSingle = !inSingle;
        } else if (!inSingle && !inDouble) {
            if (c == '{') ++depthBrace;
            else if (c == '}' && depthBrace > 0) --depthBrace;
            else if (c == '(') ++depthParen;
            else if (c == ')' && depthParen > 0) --depthParen;
            else if (c == ',' && depthBrace == 0 && depthParen == 0) {
                const QString part = body.mid(start, i - start).trimmed();
                if (!part.isEmpty())
                    parts.append(part);
                start = i + 1;
            }
        }
    }
    const QString last = body.mid(start).trimmed();
    if (!last.isEmpty())
        parts.append(last);

    for (const QString &part : parts) {
        const int eq = part.indexOf('=');
        if (eq <= 0)
            continue;
        const QString key = part.left(eq).trimmed();
        const QString val = part.mid(eq + 1).trimmed();
        if (!key.isEmpty())
            result.append({key, val});
    }
    return result;
}

bool extractMonitorTableBody(const QString &code, QString *bodyOut, bool *isMultiLineOut) {
    static const QRegularExpression startRe(R"(^\s*hl\.monitor\s*\(\s*\{)");
    const auto m = startRe.match(code);
    if (!m.hasMatch())
        return false;

    static const QRegularExpression fullRe(R"(^\s*hl\.monitor\s*\(\s*\{(.*)\}\s*\)\s*$)");
    const auto fm = fullRe.match(code);
    if (!fm.hasMatch()) {
        if (isMultiLineOut)
            *isMultiLineOut = true;
        return false;
    }
    if (bodyOut)
        *bodyOut = fm.captured(1);
    if (isMultiLineOut)
        *isMultiLineOut = false;
    return true;
}

QString formatScaleToken(const MonitorRule &rule) {
    if (rule.scaleIsAuto)
        return "\"auto\"";
    return DisplayMath::formatNumber(std::clamp(rule.scale, 0.25, 8.0), 4);
}

QString formatPositionToken(const MonitorRule &rule) {
    if (rule.autoPosition)
        return "auto";
    return QString("%1x%2").arg(rule.x).arg(rule.y);
}

QString formatRuleBody(const MonitorRule &rule, bool clearMirror, bool forceDisableFlag) {
    QStringList fields;
    fields << QString("output = \"%1\"").arg(DisplayMath::escapeLuaString(rule.output));

    if (rule.disabled) {
        fields << "disabled = true";
    } else if (forceDisableFlag) {
        fields << "disabled = false";
    }

    const QString mode = rule.mode.trimmed().isEmpty() ? QString("preferred") : rule.mode.trimmed();
    fields << QString("mode = \"%1\"").arg(DisplayMath::escapeLuaString(mode));
    fields << QString("position = \"%1\"").arg(DisplayMath::escapeLuaString(formatPositionToken(rule)));
    fields << QString("scale = %1").arg(formatScaleToken(rule));

    if (rule.transform != 0 || forceDisableFlag)
        fields << QString("transform = %1").arg(std::clamp(rule.transform, 0, 7));

    if (!rule.mirror.trimmed().isEmpty()) {
        fields << QString("mirror = \"%1\"").arg(DisplayMath::escapeLuaString(rule.mirror.trimmed()));
    } else if (clearMirror) {
        fields << "mirror = \"\"";
    }

    if (rule.vrrExplicit || rule.vrr != 0 || forceDisableFlag)
        fields << QString("vrr = %1").arg(std::clamp(rule.vrr, 0, 2));

    if (rule.bitdepth == 8 || rule.bitdepth == 10)
        fields << QString("bitdepth = %1").arg(rule.bitdepth);

    for (const auto &kv : rule.extraFields) {
        fields << QString("%1 = %2").arg(kv.first, kv.second);
    }

    return QString("hl.monitor({ %1 })").arg(fields.join(", "));
}

} // namespace

// --- DisplayMode ---

QString DisplayMode::modeString() const {
    return QString("%1x%2@%3").arg(width).arg(height).arg(DisplayMath::formatRefresh(refreshHz));
}

QString DisplayMode::resolutionString() const {
    return QString("%1x%2").arg(width).arg(height);
}

QString DisplayMode::label() const {
    return QString("%1×%2 @ %3 Hz").arg(width).arg(height).arg(DisplayMath::formatRefresh(refreshHz));
}

bool DisplayMode::operator==(const DisplayMode &other) const {
    return width == other.width && height == other.height && isNear(refreshHz, other.refreshHz, 0.05);
}

// --- MonitorRule ---

bool MonitorRule::operator==(const MonitorRule &other) const {
    return output == other.output
        && mode == other.mode
        && autoPosition == other.autoPosition
        && (autoPosition || (x == other.x && y == other.y))
        && scaleIsAuto == other.scaleIsAuto
        && (scaleIsAuto || std::abs(scale - other.scale) < 0.0005)
        && transform == other.transform
        && mirror == other.mirror
        && vrr == other.vrr
        && vrrExplicit == other.vrrExplicit
        && bitdepth == other.bitdepth
        && disabled == other.disabled
        && extraFields == other.extraFields;
}

// --- MonitorState ---

int MonitorState::modeWidth() const {
    int w = 0, h = 0;
    double hz = 0.0;
    if (DisplayMath::parseModeString(rule.mode, &w, &h, &hz) && w > 0)
        return w;
    if (activeWidth > 0)
        return activeWidth;
    if (!availableModes.isEmpty())
        return availableModes.first().width;
    return 1920;
}

int MonitorState::modeHeight() const {
    int w = 0, h = 0;
    double hz = 0.0;
    if (DisplayMath::parseModeString(rule.mode, &w, &h, &hz) && h > 0)
        return h;
    if (activeHeight > 0)
        return activeHeight;
    if (!availableModes.isEmpty())
        return availableModes.first().height;
    return 1080;
}

double MonitorState::modeRefreshHz() const {
    int w = 0, h = 0;
    double hz = 0.0;
    if (DisplayMath::parseModeString(rule.mode, &w, &h, &hz) && hz > 0.0)
        return hz;
    if (activeRefreshHz > 0.0)
        return activeRefreshHz;
    if (!availableModes.isEmpty())
        return availableModes.first().refreshHz;
    return 60.0;
}

int MonitorState::logicalWidth() const {
    return logicalRect().width();
}

int MonitorState::logicalHeight() const {
    return logicalRect().height();
}

bool MonitorState::isInternal() const {
    static const QRegularExpression re("^(eDP|LVDS|DSI)-");
    return re.match(rule.output).hasMatch();
}

QRect MonitorState::logicalRect() const {
    return DisplayMath::logicalRectForRule(rule, modeWidth(), modeHeight());
}

QString MonitorState::displayTitle() const {
    if (!make.isEmpty() || !model.isEmpty())
        return QString("%1 %2").arg(make, model).trimmed();
    if (!description.isEmpty())
        return description;
    return rule.output;
}

// --- DisplayMath ---

namespace DisplayMath {

bool isSafeOutputName(const QString &name) {
    if (name.isEmpty())
        return false;
    if (name.startsWith("desc:")) {
        const QString desc = name.mid(5);
        return !desc.isEmpty() && !desc.contains('\n') && !desc.contains('\r')
            && !desc.contains('"') && !desc.contains('\\');
    }
    static const QRegularExpression re("^[A-Za-z0-9._-]+$");
    return re.match(name).hasMatch();
}

bool isSafeLuaValueString(const QString &value) {
    return !value.contains('\n') && !value.contains('\r');
}

QString escapeLuaString(const QString &value) {
    QString out;
    out.reserve(value.size());
    for (const QChar c : value) {
        if (c == '\\') out.append("\\\\");
        else if (c == '"') out.append("\\\"");
        else if (c == '\n' || c == '\r') out.append(' ');
        else out.append(c);
    }
    return out;
}

QString formatNumber(double value, int maxDecimals) {
    if (std::abs(value - std::round(value)) < 1e-6)
        return QString::number(static_cast<long long>(std::llround(value)));
    QString s = QString::number(value, 'f', maxDecimals);
    while (s.contains('.') && s.endsWith('0'))
        s.chop(1);
    if (s.endsWith('.'))
        s.chop(1);
    return s;
}

QString formatRefresh(double hz) {
    if (hz <= 0.0)
        return "60";
    if (std::abs(hz - std::round(hz)) < 0.02)
        return QString::number(static_cast<int>(std::llround(hz)));
    return formatNumber(hz, 2);
}

bool parseModeString(const QString &mode, int *width, int *height, double *hz) {
    static const QRegularExpression re(R"(^\s*(\d+)x(\d+)(?:@([0-9]+(?:\.[0-9]+)?))?(?:Hz)?\s*$)",
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(mode);
    if (!m.hasMatch())
        return false;
    if (width) *width = m.captured(1).toInt();
    if (height) *height = m.captured(2).toInt();
    if (hz) *hz = m.captured(3).isEmpty() ? 0.0 : m.captured(3).toDouble();
    return true;
}

bool parsePositionString(const QString &position, int *x, int *y, bool *isAuto) {
    const QString trimmed = position.trimmed();
    if (trimmed.isEmpty() || trimmed.compare("auto", Qt::CaseInsensitive) == 0 || trimmed.startsWith("auto-")) {
        if (isAuto) *isAuto = true;
        if (x) *x = 0;
        if (y) *y = 0;
        return true;
    }
    static const QRegularExpression re(R"(^\s*(-?\d+)x(-?\d+)\s*$)");
    const auto m = re.match(trimmed);
    if (!m.hasMatch())
        return false;
    if (isAuto) *isAuto = false;
    if (x) *x = m.captured(1).toInt();
    if (y) *y = m.captured(2).toInt();
    return true;
}

DisplayMode parseAvailableMode(const QString &raw) {
    DisplayMode dm;
    parseModeString(raw, &dm.width, &dm.height, &dm.refreshHz);
    return dm;
}

QList<DisplayMode> uniqueSortedModes(const QList<DisplayMode> &modes) {
    QList<DisplayMode> out;
    for (const auto &m : modes) {
        if (m.width <= 0 || m.height <= 0)
            continue;
        bool dup = false;
        for (const auto &existing : out) {
            if (existing.width == m.width && existing.height == m.height
                && std::abs(existing.refreshHz - m.refreshHz) < 0.02) {
                dup = true;
                break;
            }
        }
        if (!dup)
            out.append(m);
    }
    std::sort(out.begin(), out.end(), [](const DisplayMode &a, const DisplayMode &b) {
        const long long areaA = 1LL * a.width * a.height;
        const long long areaB = 1LL * b.width * b.height;
        if (areaA != areaB) return areaA > areaB;
        if (a.width != b.width) return a.width > b.width;
        return a.refreshHz > b.refreshHz;
    });
    return out;
}

QList<QString> uniqueResolutions(const QList<DisplayMode> &modes) {
    QList<QString> out;
    for (const auto &m : uniqueSortedModes(modes)) {
        const QString res = m.resolutionString();
        if (!out.contains(res))
            out.append(res);
    }
    return out;
}

QList<double> refreshRatesForResolution(const QList<DisplayMode> &modes, int width, int height) {
    QList<double> out;
    for (const auto &m : uniqueSortedModes(modes)) {
        if (m.width == width && m.height == height)
            out.append(m.refreshHz);
    }
    return out;
}

int findMatchingModeIndex(const QList<DisplayMode> &modes, const QString &mode) {
    int w = 0, h = 0;
    double hz = 0.0;
    if (!parseModeString(mode, &w, &h, &hz))
        return -1;
    int bestIdx = -1;
    double bestDiff = 1e9;
    for (int i = 0; i < modes.size(); ++i) {
        if (modes[i].width != w || modes[i].height != h)
            continue;
        if (hz <= 0.0)
            return i;
        const double diff = std::abs(modes[i].refreshHz - hz);
        if (diff < bestDiff) {
            bestDiff = diff;
            bestIdx = i;
        }
    }
    return bestDiff <= 0.6 ? bestIdx : -1;
}

// Matches omarchy-hyprland-monitor-scaling: clean scales divide gcd(w*120, h*120).
double cleanScale(double requested, int width, int height) {
    const double clamped = std::clamp(requested, 0.5, 4.0);
    if (width <= 0 || height <= 0)
        return std::round(clamped * 120.0) / 120.0;
    const long long g = std::gcd(static_cast<long long>(width) * 120LL,
                                 static_cast<long long>(height) * 120LL);
    if (g <= 0)
        return clamped;
    long long k = static_cast<long long>(std::llround(clamped * 120.0));
    if (k < 60) k = 60;
    if (k > g) k = g;
    while (k < g && (g % k) != 0)
        ++k;
    return static_cast<double>(k) / 120.0;
}

QList<double> scalePresetsForMode(int width, int height) {
    const QList<double> rawPresets{1.0, 1.2, 1.25, 1.3333, 1.5, 1.6, 1.75, 2.0, 2.5, 3.0};
    QList<double> out;
    for (double p : rawPresets) {
        const double c = cleanScale(p, width, height);
        bool exists = false;
        for (double e : out) {
            if (std::abs(e - c) < 0.002) {
                exists = true;
                break;
            }
        }
        if (!exists && c >= 0.99 && c <= 4.01)
            out.append(c);
    }
    std::sort(out.begin(), out.end());
    if (out.isEmpty())
        out.append(1.0);
    return out;
}

int computeGdkScale(const QList<MonitorRule> &rules) {
    double minScale = std::numeric_limits<double>::infinity();
    for (const auto &r : rules) {
        if (r.disabled || r.scaleIsAuto || r.scale <= 0.0)
            continue;
        minScale = std::min(minScale, r.scale);
    }
    if (!std::isfinite(minScale))
        return 1;
    const int rounded = static_cast<int>(std::floor(minScale + 0.5));
    return std::max(1, rounded);
}

QString transformLabel(int transform) {
    switch (transform) {
    case 0: return QObject::tr("Normal (0°)");
    case 1: return QObject::tr("90° clockwise");
    case 2: return QObject::tr("180° inverted");
    case 3: return QObject::tr("270° clockwise");
    case 4: return QObject::tr("Flipped (0°)");
    case 5: return QObject::tr("Flipped 90°");
    case 6: return QObject::tr("Flipped 180°");
    case 7: return QObject::tr("Flipped 270°");
    default: return QObject::tr("Normal (0°)");
    }
}

QString vrrLabel(int vrr) {
    switch (vrr) {
    case 1: return QObject::tr("On (always)");
    case 2: return QObject::tr("Fullscreen only");
    default: return QObject::tr("Off");
    }
}

QRect logicalRectForRule(const MonitorRule &rule, int fallbackWidth, int fallbackHeight) {
    int w = fallbackWidth > 0 ? fallbackWidth : 1920;
    int h = fallbackHeight > 0 ? fallbackHeight : 1080;
    int parsedW = 0, parsedH = 0;
    double parsedHz = 0.0;
    if (parseModeString(rule.mode, &parsedW, &parsedH, &parsedHz) && parsedW > 0 && parsedH > 0) {
        w = parsedW;
        h = parsedH;
    }
    const double effScale = (!rule.scaleIsAuto && rule.scale > 0.0) ? rule.scale : 1.0;
    int lw = std::max(1, static_cast<int>(std::llround(w / effScale)));
    int lh = std::max(1, static_cast<int>(std::llround(h / effScale)));
    if ((rule.transform % 2) == 1)
        std::swap(lw, lh);
    return QRect(rule.x, rule.y, lw, lh);
}

SnapResult computeSnap(int movingIndex, int desiredX, int desiredY,
                       const QList<QRect> &rects, int thresholdPx) {
    SnapResult res;
    res.x = desiredX;
    res.y = desiredY;
    if (movingIndex < 0 || movingIndex >= rects.size() || thresholdPx <= 0)
        return res;

    const QRect moving = rects[movingIndex];
    const int mw = moving.width();
    const int mh = moving.height();

    int bestDx = thresholdPx + 1;
    int bestDy = thresholdPx + 1;

    auto tryX = [&](int targetX, int guideX) {
        const int d = std::abs(targetX - desiredX);
        if (d < bestDx) {
            bestDx = d;
            res.x = targetX;
            res.hasGuideX = true;
            res.guideX = guideX;
        }
    };

    auto tryY = [&](int targetY, int guideY) {
        const int d = std::abs(targetY - desiredY);
        if (d < bestDy) {
            bestDy = d;
            res.y = targetY;
            res.hasGuideY = true;
            res.guideY = guideY;
        }
    };

    for (int i = 0; i < rects.size(); ++i) {
        if (i == movingIndex)
            continue;
        const QRect other = rects[i];

        // Vertical edge/center alignment (adjusts X)
        tryX(other.left(), other.left());
        tryX(other.left() + other.width(), other.left() + other.width());
        tryX(other.left() - mw, other.left());
        tryX(other.left() + other.width() - mw, other.left() + other.width());
        tryX(other.left() + (other.width() - mw) / 2, other.left() + other.width() / 2);

        // Horizontal edge/center alignment (adjusts Y)
        tryY(other.top(), other.top());
        tryY(other.top() + other.height(), other.top() + other.height());
        tryY(other.top() - mh, other.top());
        tryY(other.top() + other.height() - mh, other.top() + other.height());
        tryY(other.top() + (other.height() - mh) / 2, other.top() + other.height() / 2);
    }

    // Subtle origin snapping makes anchoring a display at 0x0 easy.
    tryX(0, 0);
    tryY(0, 0);
    return res;
}

ParsedMonitorsLua parseMonitorsLua(const QString &text) {
    ParsedMonitorsLua parsed;
    const QStringList lines = text.split('\n');
    static const QRegularExpression gdkVarRe(R"(^\s*local\s+omarchy_gdk_scale\s*=\s*(\d+))");
    static const QRegularExpression scaleVarNumRe(R"(^\s*local\s+omarchy_monitor_scale\s*=\s*([0-9]+(?:\.[0-9]+)?))");
    static const QRegularExpression scaleVarAutoRe(R"(^\s*local\s+omarchy_monitor_scale\s*=\s*[\"']auto[\"'])");
    static const QRegularExpression gdkEnvRe(R"(^\s*hl\.env\(\s*[\"']GDK_SCALE[\"']\s*,\s*[\"'](\d+)[\"'])");

    QSet<QString> seenOutputs;

    for (int i = 0; i < lines.size(); ++i) {
        const QString code = stripLuaComment(lines[i]).trimmed();
        if (code.isEmpty())
            continue;

        if (auto m = gdkVarRe.match(code); m.hasMatch()) {
            parsed.hasGdkScaleVar = true;
            parsed.gdkScale = std::max(1, m.captured(1).toInt());
            continue;
        }
        if (auto m = gdkEnvRe.match(code); m.hasMatch()) {
            if (!parsed.hasGdkScaleVar)
                parsed.gdkScale = std::max(1, m.captured(1).toInt());
            continue;
        }
        if (auto m = scaleVarNumRe.match(code); m.hasMatch()) {
            parsed.defaultMonitorScale = m.captured(1).toDouble();
            parsed.defaultMonitorScaleIsAuto = false;
            continue;
        }
        if (scaleVarAutoRe.match(code).hasMatch()) {
            parsed.defaultMonitorScaleIsAuto = true;
            parsed.defaultMonitorScale = 1.0;
            continue;
        }

        QString body;
        bool isMultiLine = false;
        if (!extractMonitorTableBody(code, &body, &isMultiLine)) {
            if (isMultiLine) {
                parsed.warnings.append(
                    QObject::tr("Line %1 uses a multi-line hl.monitor() table and will be left untouched.")
                        .arg(i + 1));
                static const QRegularExpression outRe(R"(output\s*=\s*[\"']([^\"']+)[\"'])");
                if (auto om = outRe.match(code); om.hasMatch())
                    parsed.uneditableOutputs.append(om.captured(1));
            }
            continue;
        }

        const auto fields = splitLuaTableFields(body);
        MonitorRule rule;
        bool hasOutput = false;
        for (const auto &kv : fields) {
            const QString &key = kv.first;
            const QString &val = kv.second;
            if (key == "output") {
                hasOutput = true;
                rule.output = isQuotedLuaString(val) ? unquoteLuaString(val) : val;
            } else if (key == "mode") {
                rule.mode = isQuotedLuaString(val) ? unquoteLuaString(val) : val;
            } else if (key == "position") {
                rule.position = isQuotedLuaString(val) ? unquoteLuaString(val) : val;
                parsePositionString(rule.position, &rule.x, &rule.y, &rule.autoPosition);
            } else if (key == "scale") {
                if (val == "omarchy_monitor_scale") {
                    rule.scaleIsAuto = parsed.defaultMonitorScaleIsAuto;
                    rule.scale = parsed.defaultMonitorScale;
                } else if (isQuotedLuaString(val) && unquoteLuaString(val) == "auto") {
                    rule.scaleIsAuto = true;
                    rule.scale = 1.0;
                } else {
                    bool ok = false;
                    const double num = val.toDouble(&ok);
                    if (ok && num > 0.0) {
                        rule.scale = num;
                        rule.scaleIsAuto = false;
                    }
                }
            } else if (key == "transform") {
                rule.transform = std::clamp(val.toInt(), 0, 7);
            } else if (key == "mirror") {
                rule.mirror = isQuotedLuaString(val) ? unquoteLuaString(val) : val;
            } else if (key == "vrr") {
                rule.vrr = std::clamp(val.toInt(), 0, 2);
                rule.vrrExplicit = true;
            } else if (key == "bitdepth") {
                rule.bitdepth = val.toInt();
            } else if (key == "disabled") {
                rule.disabled = (val == "true" || val == "1");
            } else {
                rule.extraFields.append({key, val});
            }
        }

        if (!hasOutput)
            continue;

        if (rule.output.isEmpty()) {
            parsed.hasCatchAll = true;
            parsed.catchAllLine = i;
            continue;
        }

        if (seenOutputs.contains(rule.output)) {
            parsed.uneditableOutputs.append(rule.output);
            parsed.warnings.append(
                QObject::tr("Multiple hl.monitor() rules target %1; edit them manually to avoid conflicts.")
                    .arg(rule.output));
            continue;
        }
        seenOutputs.insert(rule.output);
        parsed.ruleLines.insert(rule.output, i);
        parsed.rules.append(rule);
    }

    return parsed;
}

QList<MonitorState> mergeMonitors(const QList<MonitorState> &liveMonitors,
                                  const ParsedMonitorsLua &parsed) {
    QList<MonitorState> merged;
    QHash<QString, MonitorRule> ruleByOutput;
    for (const auto &r : parsed.rules)
        ruleByOutput.insert(r.output, r);

    QSet<QString> handled;
    for (MonitorState m : liveMonitors) {
        m.connected = true;
        m.configUneditable = parsed.uneditableOutputs.contains(m.rule.output);
        if (ruleByOutput.contains(m.rule.output)) {
            const MonitorRule saved = ruleByOutput.value(m.rule.output);
            m.savedInConfig = true;
            // Start from saved config for extra/vrr/mode intent, then fill live geometry if auto.
            m.rule.extraFields = saved.extraFields;
            m.rule.vrrExplicit = saved.vrrExplicit;
            if (saved.vrrExplicit)
                m.rule.vrr = saved.vrr;
            if (saved.bitdepth != 0)
                m.rule.bitdepth = saved.bitdepth;
            // Keep live mode/pos/scale/transform/mirror/disabled as ground truth for connected screens
            // when Hyprland reports them; if disabled, preserve saved mode/pos/scale so re-enabling restores them.
            if (m.rule.disabled) {
                if (!saved.mode.isEmpty()) m.rule.mode = saved.mode;
                m.rule.position = saved.position;
                m.rule.x = saved.x;
                m.rule.y = saved.y;
                m.rule.autoPosition = saved.autoPosition;
                if (!saved.scaleIsAuto && saved.scale > 0.0) m.rule.scale = saved.scale;
                m.rule.transform = saved.transform;
            }
        }
        if (m.rule.transform < 0 || m.rule.transform > 7)
            m.rule.transform = 0;
        handled.insert(m.rule.output);
        merged.append(m);
    }

    // Include saved rules for currently disconnected monitors so the user can view/edit/remove them.
    for (const auto &saved : parsed.rules) {
        if (handled.contains(saved.output))
            continue;
        MonitorState offline;
        offline.rule = saved;
        offline.connected = false;
        offline.savedInConfig = true;
        offline.configUneditable = parsed.uneditableOutputs.contains(saved.output);
        int w = 0, h = 0;
        double hz = 0.0;
        if (parseModeString(saved.mode, &w, &h, &hz) && w > 0 && h > 0) {
            offline.activeWidth = w;
            offline.activeHeight = h;
            offline.activeRefreshHz = hz > 0.0 ? hz : 60.0;
        }
        merged.append(offline);
    }

    return merged;
}

QList<ValidationIssue> validateRules(const QList<MonitorState> &monitors) {
    QList<ValidationIssue> issues;
    QHash<QString, const MonitorState *> byName;
    int connectedCount = 0;
    int enabledConnectedCount = 0;

    for (const auto &m : monitors) {
        byName.insert(m.rule.output, &m);
        if (!isSafeOutputName(m.rule.output)) {
            issues.append({"error", m.rule.output,
                           QObject::tr("Unsafe output name '%1'.").arg(m.rule.output)});
        }
        if (m.configUneditable) {
            issues.append({"warning", m.rule.output,
                           QObject::tr("%1 has a multi-line or duplicate rule in monitors.lua and will not be overwritten.")
                               .arg(m.rule.output)});
        }
        if (m.connected) {
            ++connectedCount;
            if (!m.rule.disabled)
                ++enabledConnectedCount;
        }
    }

    if (connectedCount > 0 && enabledConnectedCount == 0) {
        issues.append({"error", QString(),
                       QObject::tr("At least one connected display must stay enabled.")});
    }

    // Mirror validation and cycle check
    for (const auto &m : monitors) {
        if (m.rule.disabled || m.rule.mirror.isEmpty())
            continue;
        if (m.rule.mirror == m.rule.output) {
            issues.append({"error", m.rule.output,
                           QObject::tr("%1 cannot mirror itself.").arg(m.rule.output)});
            continue;
        }
        const MonitorState *target = byName.value(m.rule.mirror, nullptr);
        if (m.connected && (!target || !target->connected || target->rule.disabled)) {
            issues.append({"error", m.rule.output,
                           QObject::tr("%1 mirrors '%2', which is not active.")
                               .arg(m.rule.output, m.rule.mirror)});
            continue;
        }
        QSet<QString> visited{m.rule.output};
        QString cur = m.rule.mirror;
        while (!cur.isEmpty()) {
            if (visited.contains(cur)) {
                issues.append({"error", m.rule.output,
                               QObject::tr("Mirror cycle detected involving %1.").arg(m.rule.output)});
                break;
            }
            visited.insert(cur);
            const MonitorState *next = byName.value(cur, nullptr);
            cur = next ? next->rule.mirror : QString();
        }
    }

    // Overlap check among connected, enabled, non-mirrored displays with explicit coordinates
    QList<const MonitorState *> active;
    for (const auto &m : monitors) {
        if (m.connected && !m.rule.disabled && m.rule.mirror.isEmpty() && !m.rule.autoPosition)
            active.append(&m);
    }
    for (int i = 0; i < active.size(); ++i) {
        const QRect ri = active[i]->logicalRect();
        for (int j = i + 1; j < active.size(); ++j) {
            const QRect rj = active[j]->logicalRect();
            if (ri.intersects(rj)) {
                issues.append({"warning", active[i]->rule.output,
                               QObject::tr("%1 overlaps %2 in the layout.")
                                   .arg(active[i]->rule.output, active[j]->rule.output)});
            }
        }
    }

    return issues;
}

QString formatRuleLua(const MonitorRule &rule) {
    return formatRuleBody(rule, false, false);
}

QString formatEvalLua(const MonitorRule &rule, bool clearMirror, bool forceDisableFlag) {
    return formatRuleBody(rule, clearMirror, forceDisableFlag);
}

QString defaultMonitorsLuaTemplate(int gdkScale) {
    return QString(
        "-- See https://wiki.hypr.land/Configuring/Basics/Monitors/\n"
        "-- List current monitors and supported resolutions with: hyprctl monitors all\n"
        "\n"
        "local omarchy_gdk_scale = %1\n"
        "local omarchy_monitor_scale = 1\n"
        "\n"
        "hl.env(\"GDK_SCALE\", tostring(omarchy_gdk_scale))\n"
        "hl.monitor({ output = \"\", mode = \"preferred\", position = \"auto\", scale = omarchy_monitor_scale })\n"
    ).arg(std::max(1, gdkScale));
}

QString updateMonitorsLua(const QString &originalText,
                          const QList<MonitorRule> &rulesToWrite,
                          const QStringList &removedOutputs,
                          int gdkScale,
                          QString *error) {
    const QString baseText = originalText.trimmed().isEmpty()
        ? defaultMonitorsLuaTemplate(gdkScale)
        : originalText;
    const ParsedMonitorsLua parsed = parseMonitorsLua(baseText);
    QStringList lines = baseText.split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();

    const int safeGdk = std::max(1, gdkScale);
    static const QRegularExpression gdkVarRe(R"(^(\s*local\s+omarchy_gdk_scale\s*=\s*)\d+(.*)$)");
    static const QRegularExpression gdkEnvLitRe(R"(^(\s*hl\.env\(\s*[\"']GDK_SCALE[\"']\s*,\s*)[\"']\d+[\"'](\s*\).*)$)");

    for (QString &line : lines) {
        if (auto m = gdkVarRe.match(line); m.hasMatch())
            line = m.captured(1) + QString::number(safeGdk) + m.captured(2);
        else if (auto m = gdkEnvLitRe.match(line); m.hasMatch())
            line = m.captured(1) + QString("\"%1\"").arg(safeGdk) + m.captured(2);
    }

    QSet<int> linesToRemove;
    for (const QString &out : removedOutputs) {
        if (parsed.uneditableOutputs.contains(out))
            continue;
        if (parsed.ruleLines.contains(out))
            linesToRemove.insert(parsed.ruleLines.value(out));
    }

    QList<MonitorRule> newRules;
    int lastRuleLine = parsed.catchAllLine;
    for (const MonitorRule &rule : rulesToWrite) {
        if (!isSafeOutputName(rule.output)) {
            if (error)
                *error = QObject::tr("Refusing to write unsafe output name '%1'.").arg(rule.output);
            return {};
        }
        if (parsed.uneditableOutputs.contains(rule.output))
            continue;

        const QString formatted = formatRuleLua(rule);
        if (parsed.ruleLines.contains(rule.output)) {
            const int idx = parsed.ruleLines.value(rule.output);
            linesToRemove.remove(idx);
            // Preserve any inline trailing comment on the existing line.
            const QString codePart = stripLuaComment(lines[idx]);
            const QString trailing = lines[idx].mid(codePart.size());
            lines[idx] = formatted + trailing;
            lastRuleLine = std::max(lastRuleLine, idx);
        } else {
            newRules.append(rule);
        }
    }

    // Track the final existing rule line so newly added outputs sit neatly with the others.
    for (auto it = parsed.ruleLines.cbegin(); it != parsed.ruleLines.cend(); ++it) {
        if (!linesToRemove.contains(it.value()))
            lastRuleLine = std::max(lastRuleLine, it.value());
    }

    QStringList outLines;
    bool inserted = newRules.isEmpty();
    for (int i = 0; i < lines.size(); ++i) {
        if (!linesToRemove.contains(i))
            outLines.append(lines[i]);
        if (!inserted && i == lastRuleLine) {
            for (const auto &rule : newRules)
                outLines.append(formatRuleLua(rule));
            inserted = true;
        }
    }
    if (!inserted) {
        if (!outLines.isEmpty() && !outLines.last().trimmed().isEmpty())
            outLines.append(QString());
        for (const auto &rule : newRules)
            outLines.append(formatRuleLua(rule));
    }

    return outLines.join('\n') + '\n';
}

QString defaultMonitorsLuaPath() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = cfg.isEmpty() ? QDir::homePath() + "/.config" : cfg;
    return base + "/hypr/monitors.lua";
}

QString defaultProfilesPath() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = cfg.isEmpty() ? QDir::homePath() + "/.config" : cfg;
    return base + "/display-setup/profiles.json";
}

QString latestBackupPath(const QString &monitorsLuaPath) {
    const QFileInfo info(monitorsLuaPath);
    const QString target = info.exists() ? info.canonicalFilePath() : info.absoluteFilePath();
    const QString rolling = target + ".bak.display-setup";
    if (QFileInfo::exists(rolling))
        return rolling;
    const QString initial = target + ".bak.pre-display-setup";
    if (QFileInfo::exists(initial))
        return initial;
    return {};
}

bool writeFileAtomic(const QString &path, const QByteArray &data, bool createBackups,
                     QString *backupPathOut, QString *errorOut) {
    const QFileInfo info(path);
    const QString target = info.exists() ? info.canonicalFilePath() : info.absoluteFilePath();
    const QString parentDir = QFileInfo(target).absolutePath();
    if (!QDir().mkpath(parentDir)) {
        if (errorOut) *errorOut = QObject::tr("Cannot create directory %1.").arg(parentDir);
        return false;
    }

    QFile::Permissions origPerms = QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                 | QFileDevice::ReadGroup | QFileDevice::ReadOther;
    if (QFileInfo::exists(target)) {
        origPerms = QFileInfo(target).permissions();
        if (createBackups) {
            const QString preBackup = target + ".bak.pre-display-setup";
            if (!QFileInfo::exists(preBackup))
                QFile::copy(target, preBackup);

            const QString rollingBackup = target + ".bak.display-setup";
            QFile::remove(rollingBackup);
            if (QFile::copy(target, rollingBackup) && backupPathOut)
                *backupPathOut = rollingBackup;
        }
    }

    QSaveFile save(target);
    if (!save.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = QObject::tr("Cannot open %1 for writing: %2.").arg(target, save.errorString());
        return false;
    }
    if (save.write(data) != data.size()) {
        save.cancelWriting();
        if (errorOut) *errorOut = QObject::tr("Failed writing %1: %2.").arg(target, save.errorString());
        return false;
    }
    if (!save.commit()) {
        if (errorOut) *errorOut = QObject::tr("Failed committing %1: %2.").arg(target, save.errorString());
        return false;
    }
    QFile::setPermissions(target, origPerms);
    return true;
}

bool restoreBackupFile(const QString &monitorsLuaPath, QString *errorOut) {
    const QString backup = latestBackupPath(monitorsLuaPath);
    if (backup.isEmpty()) {
        if (errorOut) *errorOut = QObject::tr("No backup file found.");
        return false;
    }
    QFile in(backup);
    if (!in.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QObject::tr("Cannot read backup %1.").arg(backup);
        return false;
    }
    return writeFileAtomic(monitorsLuaPath, in.readAll(), false, nullptr, errorOut);
}

QJsonObject ruleToJson(const MonitorRule &rule) {
    QJsonObject o;
    o["output"] = rule.output;
    o["mode"] = rule.mode;
    o["position"] = rule.autoPosition ? "auto" : QString("%1x%2").arg(rule.x).arg(rule.y);
    o["x"] = rule.x;
    o["y"] = rule.y;
    o["autoPosition"] = rule.autoPosition;
    o["scale"] = rule.scale;
    o["scaleIsAuto"] = rule.scaleIsAuto;
    o["transform"] = rule.transform;
    o["mirror"] = rule.mirror;
    o["vrr"] = rule.vrr;
    o["vrrExplicit"] = rule.vrrExplicit;
    o["bitdepth"] = rule.bitdepth;
    o["disabled"] = rule.disabled;
    if (!rule.extraFields.isEmpty()) {
        QJsonObject extras;
        for (const auto &kv : rule.extraFields)
            extras[kv.first] = kv.second;
        o["extraFields"] = extras;
    }
    return o;
}

MonitorRule ruleFromJson(const QJsonObject &obj) {
    MonitorRule r;
    r.output = obj.value("output").toString();
    r.mode = obj.value("mode").toString("preferred");
    r.autoPosition = obj.value("autoPosition").toBool(false);
    r.x = obj.value("x").toInt(0);
    r.y = obj.value("y").toInt(0);
    if (obj.contains("position") && !obj.contains("autoPosition"))
        parsePositionString(obj.value("position").toString("auto"), &r.x, &r.y, &r.autoPosition);
    r.position = r.autoPosition ? "auto" : QString("%1x%2").arg(r.x).arg(r.y);
    r.scaleIsAuto = obj.value("scaleIsAuto").toBool(false);
    r.scale = obj.value("scale").toDouble(1.0);
    if (r.scale <= 0.0) r.scale = 1.0;
    r.transform = std::clamp(obj.value("transform").toInt(0), 0, 7);
    r.mirror = obj.value("mirror").toString();
    r.vrr = std::clamp(obj.value("vrr").toInt(0), 0, 2);
    r.vrrExplicit = obj.value("vrrExplicit").toBool(r.vrr != 0);
    r.bitdepth = obj.value("bitdepth").toInt(0);
    r.disabled = obj.value("disabled").toBool(false);
    const QJsonObject extras = obj.value("extraFields").toObject();
    for (auto it = extras.begin(); it != extras.end(); ++it)
        r.extraFields.append({it.key(), it.value().toString()});
    return r;
}

QJsonObject monitorStateToJson(const MonitorState &m) {
    QJsonObject o = ruleToJson(m.rule);
    o["connected"] = m.connected;
    o["savedInConfig"] = m.savedInConfig;
    o["configUneditable"] = m.configUneditable;
    o["description"] = m.description;
    o["make"] = m.make;
    o["model"] = m.model;
    o["serial"] = m.serial;
    o["physicalWidthMm"] = m.physicalWidthMm;
    o["physicalHeightMm"] = m.physicalHeightMm;
    o["activeWidth"] = m.activeWidth;
    o["activeHeight"] = m.activeHeight;
    o["activeRefreshHz"] = m.activeRefreshHz;
    o["logicalWidth"] = m.logicalWidth();
    o["logicalHeight"] = m.logicalHeight();
    o["focused"] = m.focused;
    o["isInternal"] = m.isInternal();
    QJsonArray modes;
    for (const auto &dm : m.availableModes) {
        QJsonObject mo;
        mo["width"] = dm.width;
        mo["height"] = dm.height;
        mo["refreshHz"] = dm.refreshHz;
        mo["mode"] = dm.modeString();
        modes.append(mo);
    }
    o["availableModes"] = modes;
    QJsonArray scales;
    for (double s : scalePresetsForMode(m.modeWidth(), m.modeHeight()))
        scales.append(s);
    o["cleanScalePresets"] = scales;
    return o;
}

QList<LayoutProfile> loadProfiles(const QString &path, QString *errorOut) {
    QList<LayoutProfile> profiles;
    QFile file(path);
    if (!file.exists())
        return profiles;
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QObject::tr("Cannot read profiles at %1.").arg(path);
        return profiles;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QObject::tr("Invalid profiles JSON: %1").arg(pe.errorString());
        return profiles;
    }
    const QJsonArray arr = doc.object().value("profiles").toArray();
    for (const auto &val : arr) {
        const QJsonObject po = val.toObject();
        LayoutProfile p;
        p.name = po.value("name").toString().trimmed();
        if (p.name.isEmpty())
            continue;
        p.updatedAt = po.value("updatedAt").toString();
        p.notes = po.value("notes").toString();
        for (const auto &rv : po.value("rules").toArray()) {
            const MonitorRule r = ruleFromJson(rv.toObject());
            if (!r.output.isEmpty())
                p.rules.append(r);
        }
        profiles.append(p);
    }
    return profiles;
}

bool saveProfiles(const QString &path, const QList<LayoutProfile> &profiles, QString *errorOut) {
    QJsonArray arr;
    for (const auto &p : profiles) {
        QJsonObject po;
        po["name"] = p.name;
        po["updatedAt"] = p.updatedAt.isEmpty()
            ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
            : p.updatedAt;
        po["notes"] = p.notes;
        QJsonArray rules;
        for (const auto &r : p.rules)
            rules.append(ruleToJson(r));
        po["rules"] = rules;
        arr.append(po);
    }
    QJsonObject root;
    root["version"] = 1;
    root["profiles"] = arr;
    return writeFileAtomic(path, QJsonDocument(root).toJson(QJsonDocument::Indented), false, nullptr, errorOut);
}

} // namespace DisplayMath
