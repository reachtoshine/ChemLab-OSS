#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>

class LearningLauncher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString startupKind READ startupKind CONSTANT)
    Q_PROPERTY(QString startupId READ startupId CONSTANT)
public:
    using QObject::QObject;
    QString startupKind() const {
        const auto args = QCoreApplication::arguments();
        if (args.size() == 2 && args[1] == "--tour") return "tour";
        if (args.size() == 3 && args[1] == "--lesson" && validId(args[2])) return "lesson";
        return {};
    }
    QString startupId() const {
        return startupKind() == "lesson" ? QCoreApplication::arguments().at(2) : QString();
    }
    Q_INVOKABLE bool launch(const QString &kind, const QString &id = {}) {
        QStringList args;
        if (kind == "tour") args << "--tour";
        else if (kind == "lesson" && validId(id)) args << "--lesson" << id;
        else return false;
        auto program = QCoreApplication::applicationFilePath();
        if (QFileInfo(program).completeBaseName() == "ChemistryGuiTests")
            program = QDir(QCoreApplication::applicationDirPath()).filePath("ChemLab.exe");
        return QProcess::startDetached(program, args, QCoreApplication::applicationDirPath());
    }
    Q_INVOKABLE void finishTour() { QSettings().setValue("Interface/tourCompleted", true); }
private:
    static bool validId(const QString &s) {
        static const QRegularExpression id("^[a-z][a-z0-9-]{0,39}$");
        return id.match(s).hasMatch();
    }
};
