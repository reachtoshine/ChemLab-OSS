#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QUrl>

// Derived 3D state. Selection and geometry comparison never edit the 2D graph.
class ConformerModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList atoms READ atoms NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList bonds READ bonds NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap metadata READ metadata NOTIFY dataChanged)
    Q_PROPERTY(bool valid READ valid NOTIFY dataChanged)
    Q_PROPERTY(bool initialGeometry READ initialGeometry WRITE setInitialGeometry NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionText READ selectionText NOTIFY selectionChanged)
    Q_PROPERTY(QString measurementMode READ measurementMode WRITE setMeasurementMode NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap measurement READ measurement NOTIFY selectionChanged)
    Q_PROPERTY(QString measurementText READ measurementText NOTIFY selectionChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
public:
    explicit ConformerModel(QObject *parent = nullptr) : QObject(parent) {}
    QVariantList atoms() const;
    QVariantList bonds() const { return m_data.value("bonds").toList(); }
    QVariantMap metadata() const { return m_data; }
    bool valid() const { return !m_data.isEmpty(); }
    bool initialGeometry() const { return m_initial; }
    void setInitialGeometry(bool initial);
    QVariantList selection() const { return m_selection; }
    QString selectionText() const;
    QString measurementMode() const { return m_mode; }
    void setMeasurementMode(const QString &mode);
    QVariantMap measurement() const;
    QString measurementText() const;
    QString errorString() const { return m_error; }
    Q_INVOKABLE bool load(const QVariantMap &data, const QVariantList &sourceAtoms = {});
    Q_INVOKABLE void clear();
    Q_INVOKABLE void selectAtom(int index);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool exportFile(const QUrl &url, const QString &format, bool overwrite = false);
signals:
    void dataChanged();
    void geometryChanged();
    void selectionChanged();
    void errorChanged();
private:
    QVariantMap m_data;
    QVariantList m_selection;
    bool m_initial = false;
    QString m_mode = "inspect";
    QString m_error;
    bool fail(const QString &message);
};
