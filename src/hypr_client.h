#pragma once

#include "monitors_model.h"

#include <QObject>
#include <QString>
#include <QStringList>

class HyprClient : public QObject {
    Q_OBJECT

public:
    explicit HyprClient(const QString &hyprctlPath = {}, const QString &omarchyToggleDir = {},
                        QObject *parent = nullptr);

    bool isAvailable() const { return !m_hyprctl.isEmpty(); }
    QString hyprctlPath() const { return m_hyprctl; }

    QList<MonitorState> queryMonitorsAll(QString *errorOut = nullptr) const;
    bool evalLua(const QString &luaExpr, QString *errorOut = nullptr) const;
    bool reload(QString *errorOut = nullptr) const;
    QStringList configErrors(QString *errorOut = nullptr) const;
    QStringList activeOmarchyToggles() const;

    static QList<MonitorState> parseMonitorsJson(const QByteArray &json, QString *errorOut = nullptr);

private:
    bool run(const QStringList &args, QByteArray *stdoutOut, QByteArray *stderrOut,
             int *exitCodeOut, int timeoutMs = 4000) const;

    QString m_hyprctl;
    QString m_toggleDir;
};
