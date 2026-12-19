#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QList>
#include <QRectF>
#include <QUrl>

class MoleculeEditorModelTest;

// 2D molecular structure owned by the QML editor canvas.
//
// The model stores atoms (element symbol, 2D position, formal charge) and
// bonds (atom indices, bond order, wedge/hash stereo). It performs no
// chemistry: RDKit validates and interprets the structure through the
// Molfile V2000 interchange handled by the Python worker.
//
// Coordinates are in canvas units with an approximately constant bond
// length of kDisplayBondLength so the QML canvas can render 1:1.
class MoleculeEditorModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList elements READ elements CONSTANT)
    Q_PROPERTY(int atomCount READ atomCount NOTIFY structureChanged)
    Q_PROPERTY(int bondCount READ bondCount NOTIFY structureChanged)
    Q_PROPERTY(bool empty READ isEmpty NOTIFY structureChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(QVariantList atoms READ atoms NOTIFY structureChanged)
    Q_PROPERTY(QVariantList bonds READ bonds NOTIFY structureChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY documentChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY documentChanged)
    Q_PROPERTY(bool depictionOnlyChange READ depictionOnlyChange NOTIFY structureChanged)

public:
    static constexpr double kDisplayBondLength = 70.0;

    explicit MoleculeEditorModel(QObject *parent = nullptr);

    int atomCount() const;
    int bondCount() const;
    bool isEmpty() const;
    QString errorString() const;
    QVariantList atoms() const;
    QVariantList bonds() const;
    bool canUndo() const;
    bool canRedo() const;
    bool dirty() const;
    QString filePath() const;
    Q_INVOKABLE bool undo();
    Q_INVOKABLE bool redo();
    Q_INVOKABLE void beginEdit();
    Q_INVOKABLE void endEdit();
    Q_INVOKABLE bool openFile(const QUrl &url);
    Q_INVOKABLE bool saveFile(const QUrl &url);
    Q_INVOKABLE bool saveCurrent();
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE QVariantMap projectGraph() const;
    Q_INVOKABLE QVariantMap cleanupSnapshot(bool selectedOnly, const QVariantList &selectedAtomIds);
    Q_INVOKABLE bool applyCleanup(const QVariantMap &request, const QVariantMap &result);
    bool depictionOnlyChange() const { return m_depictionOnlyChange; }
    Q_INVOKABLE QVariantMap participantFromMolblock(const QString &molblock) const;
    Q_INVOKABLE QVariantMap participantWithMaps(const QVariantMap &participant, const QVariantList &maps) const;
    Q_INVOKABLE bool restoreProjectGraph(const QVariantMap &graph);

    // Hit-testing and lookup results are returned as QVariant so a miss is
    // an invalid variant (undefined in QML, falsy) rather than an empty
    // QVariantMap, which JavaScript treats as truthy.
    Q_INVOKABLE QVariant atomAt(double x, double y, double tolerance = 16.0) const;
    Q_INVOKABLE QVariant bondAt(double x, double y, double tolerance = 10.0) const;
    Q_INVOKABLE QVariant atomById(int id) const;
    Q_INVOKABLE QVariant bondById(int id) const;

    QVariantList elements() const;
    Q_INVOKABLE QString elementColor(const QString &element) const;
    Q_INVOKABLE bool setAtomMap(int atomId, int atomMap);
    Q_INVOKABLE int addAtom(const QString &element, double x, double y, int charge = 0);
    Q_INVOKABLE bool setAtomElement(int atomId, const QString &element);
    Q_INVOKABLE bool setAtomCharge(int atomId, int charge);
    Q_INVOKABLE bool moveAtom(int atomId, double x, double y);
    Q_INVOKABLE bool removeAtom(int atomId);

    Q_INVOKABLE int connectAtoms(int fromAtomId, int toAtomId, int order);
    Q_INVOKABLE bool setBondOrder(int bondId, int order);
    Q_INVOKABLE bool setBondStereo(int bondId, int stereo);
    Q_INVOKABLE bool removeBond(int bondId);

    Q_INVOKABLE void clear();

    // Adds a six-membered ring. When attachAtomId >= 0 the existing atom
    // becomes one ring vertex; otherwise (x, y) is the ring center.
    // Aromatic rings use alternating
    // single/double bonds (Kekule form) so RDKit perceives aromaticity.
    Q_INVOKABLE bool addBenzeneRing(double x, double y, int attachAtomId = -1);
    Q_INVOKABLE bool fuseBenzeneRing(int bondId, int side);

    // MDL Molfile V2000 interchange used with the RDKit worker.
    Q_INVOKABLE bool loadFromMolblock(const QString &molblock);
    Q_INVOKABLE QString toMolblock() const;

signals:
    void structureChanged();
    void errorChanged();
    void historyChanged();
    void documentChanged();

private:
    friend class MoleculeEditorModelTest;

    struct Atom {
        int id = -1;
        QString element;
        double x = 0.0;
        double y = 0.0;
        int charge = 0;
        int isotope = 0;
        int atomMap = 0;
    };

    struct Bond {
        int id = -1;
        int fromIndex = -1;
        int toIndex = -1;
        int order = 1;
        int stereo = 0; // 0 none, 1 wedge up (from first atom), 6 hash down
    };

    struct Snapshot {
        QList<Atom> atoms;
        QList<Bond> bonds;
        int nextAtomId;
        int nextBondId;
        // Marks the undo/redo edge leading to this state.
        bool depictionOnly = false;
    };

    Snapshot snapshot() const;
    void recordChange(const Snapshot &before);
    void notifyStructureChanged(bool depictionOnly = false);
    void restore(const Snapshot &state);
    bool sameGraph(const Snapshot &state) const;
    bool loadMolblock(const QString &molblock, bool normalize);

    int indexOfAtom(int atomId) const;
    int indexOfBond(int bondId) const;
    int bondBetween(int fromIndex, int toIndex) const;
    void normalizeDisplayCoordinates();
    void setErrorString(const QString &error);

    static QString normalizedElement(const QString &element);
    static QString formatInt(int value, int width);
    static QString formatDouble(double value);

    QList<Atom> m_atoms;
    QList<Bond> m_bonds;
    int m_nextAtomId = 1;
    int m_nextBondId = 1;
    QString m_errorString;
    QString m_filePath;
    QString m_savedMolblock;
    QList<Snapshot> m_undo;
    QList<Snapshot> m_redo;
    Snapshot m_editStart;
    int m_editDepth = 0;
    qint64 m_revision = 0;
    bool m_depictionOnlyChange = false;
    static constexpr int kHistoryLimit = 100;
};
