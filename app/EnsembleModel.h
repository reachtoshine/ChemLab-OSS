#pragma once
#include "ConformerModel.h"

// Persistent derived results for one molecular graph and worker request.
class EnsembleModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY ensembleChanged)
    Q_PROPERTY(int active READ active WRITE setActive NOTIFY comparisonChanged)
    Q_PROPERTY(int reference READ reference WRITE setReference NOTIFY comparisonChanged)
    Q_PROPERTY(QVariant rmsd READ rmsd NOTIFY comparisonChanged)
    Q_PROPERTY(QVariant difference READ difference NOTIFY comparisonChanged)
    Q_PROPERTY(QVariantList alignedAtoms READ alignedAtoms NOTIFY comparisonChanged)
    Q_PROPERTY(QVariantList referenceAtoms READ referenceAtoms NOTIFY comparisonChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY ensembleChanged)
    Q_PROPERTY(QString definition READ definition NOTIFY ensembleChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
public:
    explicit EnsembleModel(ConformerModel *geometry, QObject *parent=nullptr)
        : QObject(parent), m_geometry(geometry) {}
    Q_INVOKABLE bool load(const QVariantMap &data, const QVariantList &sourceAtoms);
    Q_INVOKABLE void clear();
    Q_INVOKABLE bool switchingMember() const { return m_switching; }
    Q_INVOKABLE bool save(const QUrl &url, const QString &format, bool confirmed=false);
    QVariantList rows() const { return m_rows; }
    int active() const { return m_active; }
    int reference() const { return m_reference; }
    void setActive(int index);
    void setReference(int index);
    QVariant rmsd() const;
    QVariant difference() const;
    QVariantList alignedAtoms() const;
    QVariantList referenceAtoms() const;
    QString summary() const { return m_summary; }
    QString definition() const { return m_definition; }
    QString errorString() const { return m_error; }
signals:
    void ensembleChanged();
    void comparisonChanged();
    void errorChanged();
private:
    bool fail(const QString &message);
    QString csv() const;
    ConformerModel *const m_geometry;
    QVariantList m_rows, m_geometries, m_sourceAtoms, m_rmsd, m_transforms;
    QString m_summary, m_definition, m_sdf, m_error;
    int m_active=-1, m_reference=-1;
    bool m_switching=false;
};
