#pragma once

#include <QObject>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

class ProjectStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY changed)
    Q_PROPERTY(QVariantMap metadata READ metadata NOTIFY changed)
    Q_PROPERTY(QString errorString READ errorString NOTIFY changed)
    Q_PROPERTY(QVariantList recentEntries READ recentEntries NOTIFY changed)
    Q_PROPERTY(QVariantList recentProjects READ recentProjects NOTIFY changed)
public:
    explicit ProjectStore(QObject *parent = nullptr);
    ~ProjectStore() override;
    bool busy() const { return m_busy; }
    QUrl fileUrl() const { return m_url; }
    QVariantMap metadata() const { return m_metadata; }
    QString errorString() const { return m_error; }
    QVariantList recentProjects() const;
    QVariantList recentEntries() const;
    Q_INVOKABLE void forgetRecent(const QUrl &url);
    Q_INVOKABLE bool renameCurrent(const QString &name);
    Q_INVOKABLE QString depictionLink(const QVariantMap &source, const QVariantMap &drawing) const;
    Q_INVOKABLE void open(const QUrl &url);
    Q_INVOKABLE void save(const QUrl &url, const QVariantMap &session);
    Q_INVOKABLE void reset();
signals:
    void changed();
    void loaded(QVariantMap session);
    void saved();
    void failed(QString message);
private:
    void start(const QUrl &url, bool saving, const QVariantMap &session);
    QThread m_thread;
    QObject *m_worker;
    QUrl m_url;
    QVariantMap m_metadata;
    QString m_error;
    bool m_busy = false;
};
