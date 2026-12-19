#include "EnsembleModel.h"
#include <QFileInfo>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace {
bool finiteNumber(const QVariant &v)
{
    return (v.metaType().id()==QMetaType::Double || v.metaType().id()==QMetaType::Int
        || v.metaType().id()==QMetaType::LongLong) && std::isfinite(v.toDouble());
}

bool validTransform(const QVariant &value)
{
    const auto rows=value.toList();
    if (rows.size()!=4) return false;
    for (int i=0;i<4;++i) {
        const auto row=rows[i].toList();
        if (row.size()!=4) return false;
        for (int j=0;j<4;++j)
            if (!finiteNumber(row[j]) || (i==3 && std::abs(row[j].toDouble()-(j==3?1:0))>1e-8))
                return false;
    }
    return true;
}

bool sameGraph(const QVariantMap &first,const QVariantMap &next)
{
    const auto a=first.value("atoms").toList(), b=next.value("atoms").toList();
    if (a.size()!=b.size() || first.value("bonds")!=next.value("bonds")) return false;
    for (int i=0;i<a.size();++i) {
        const auto left=a[i].toMap(), right=b[i].toMap();
        for (const char *key : {"id","source_index","atomic_number","element","formal_charge"})
            if (left.value(key)!=right.value(key)) return false;
    }
    return true;
}

QString csvField(QString value)
{
    if (!value.contains(',') && !value.contains('"') && !value.contains('\r') && !value.contains('\n'))
        return value;
    return '"' + value.replace('"',"\"\"") + '"';
}

QString numeric(const QVariant &v)
{
    return v.isNull() ? QString() : QString::number(v.toDouble(),'g',15);
}
}

void EnsembleModel::clear()
{
    m_active=m_reference=-1;
    m_rows.clear(); m_geometries.clear(); m_sourceAtoms.clear(); m_rmsd.clear(); m_transforms.clear();
    m_summary.clear(); m_definition.clear(); m_sdf.clear(); m_error.clear();
    emit ensembleChanged(); emit comparisonChanged(); emit errorChanged();
}

bool EnsembleModel::fail(const QString &message)
{
    m_error=message;
    emit errorChanged();
    return false;
}

bool EnsembleModel::load(const QVariantMap &data,const QVariantList &sourceAtoms)
{
    const auto reject=[&](const QString &reason) { clear(); m_geometry->clear(); return fail(reason); };
    const auto members=data.value("members").toList();
    const int n=members.size(), requested=data.value("requested").toInt();
    if (n<1 || n>requested || requested>40)
        return reject("Invalid ensemble size.");
    const auto comparison=data.value("comparison").toMap();
    const auto rmsds=comparison.value("rmsd").toList(), transforms=comparison.value("transforms").toList();
    if (rmsds.size()!=n || transforms.size()!=n)
        return reject("Invalid ensemble comparison dimensions.");
    QVariantList rows, geometries;
    ConformerModel check;
    QSet<int> ids;
    for (int i=0;i<n;++i) {
        auto member=members[i].toMap();
        const auto g=member.take("geometry").toMap();
        const auto id=member.value("id");
        if (!finiteNumber(id) || id.toDouble()!=id.toInt() || id.toInt()<0 || ids.contains(id.toInt()))
            return reject("Invalid or duplicate conformer ID.");
        ids.insert(id.toInt());
        if (!check.load(g,sourceAtoms)) return reject(check.errorString());
        if (i && !sameGraph(geometries.first().toMap(),g)) return reject("Conformers have different atom mappings.");
        const auto r=rmsds[i].toList(), t=transforms[i].toList();
        if (r.size()!=n || t.size()!=n) return reject("Invalid pairwise comparison row.");
        for (int j=0;j<n;++j) {
            if (r[j].isNull() && t[j].isNull()) continue;
            if (!finiteNumber(r[j]) || r[j].toDouble()<0 || !validTransform(t[j]))
                return reject("Invalid aligned RMSD or transform.");
        }
        member.insert("force_field",g.value("force_field"));
        member.insert("optimization",g.value("optimization"));
        const auto energy=member.value("energy"), rel=member.value("relative_energy"), rank=member.value("rank");
        if (energy.isNull()) {
            if (!rel.isNull() || !rank.isNull()) return reject("Unscored conformer has an energy rank.");
        } else if (!finiteNumber(energy) || energy!=g.value("final_energy")
                || g.value("energy_units")!="kcal/mol" || (g.value("force_field")!="MMFF94" && g.value("force_field")!="UFF"))
            return reject("Invalid conformer energy provenance.");
        rows.append(member);
        geometries.append(g);
    }
    QSet<QString> fields;
    QList<int> scored;
    for (int i=0;i<n;++i) {
        const auto row=rows[i].toMap();
        if (!row.value("energy").isNull()) {
            fields.insert(row.value("force_field").toString());
            scored.append(i);
        }
    }
    std::stable_sort(scored.begin(),scored.end(),[&](int a,int b) {
        return rows[a].toMap()["energy"].toDouble()<rows[b].toMap()["energy"].toDouble();
    });
    for (int position=0;position<scored.size();++position) {
        const auto row=rows[scored[position]].toMap();
        if (fields.size()>1) {
            if (!row["rank"].isNull() || !row["relative_energy"].isNull())
                return reject("A ranking cannot mix force fields.");
        } else {
            const double expected=row["energy"].toDouble()-rows[scored.first()].toMap()["energy"].toDouble();
            if (!finiteNumber(row["rank"]) || row["rank"].toDouble()!=position+1
                || !finiteNumber(row["relative_energy"]) || std::abs(row["relative_energy"].toDouble()-expected)>1e-8*std::max(1.,std::abs(expected)))
                return reject("Energy rank or relative energy disagrees with the sample.");
        }
    }
    auto warnings=data.value("warnings").toStringList();
    warnings.append(comparison.value("warnings").toStringList());
    m_summary=QStringLiteral("시도 %1/%2 · 유지 %3 · 중복 %4 · 실패 %5")
        .arg(data.value("attempted").toInt()).arg(requested).arg(n)
        .arg(data.value("pruned").toInt()).arg(data.value("failed").toInt());
    if (!warnings.isEmpty()) m_summary+="\n"+warnings.join("\n");
    m_definition=comparison.value("definition").toString();
    m_sdf=data.value("sdf").toString();
    m_rows=rows; m_geometries=geometries; m_sourceAtoms=sourceAtoms;
    m_rmsd=rmsds; m_transforms=transforms;
    m_active=m_reference=0;
    m_error.clear();
    m_geometry->load(m_geometries[0].toMap(),m_sourceAtoms);
    emit ensembleChanged(); emit comparisonChanged(); emit errorChanged();
    return true;
}

void EnsembleModel::setActive(int index)
{
    if (index<0 || index>=m_rows.size() || index==m_active) return;
    const auto selected=m_geometry->selection();
    QScopedValueRollback<bool> switching(m_switching,true);
    m_active=index;
    m_geometry->load(m_geometries[index].toMap(),m_sourceAtoms);
    for (const auto &id:selected) m_geometry->selectAtom(id.toInt());
    emit comparisonChanged();
}

void EnsembleModel::setReference(int index)
{
    if (index<0 || index>=m_rows.size() || index==m_reference) return;
    m_reference=index;
    emit comparisonChanged();
}

QVariant EnsembleModel::rmsd() const
{
    return m_reference<0 ? QVariant() : m_rmsd[m_reference].toList()[m_active];
}

QVariant EnsembleModel::difference() const
{
    if (m_active<0) return {};
    const auto a=m_rows[m_active].toMap(), r=m_rows[m_reference].toMap();
    if (a["force_field"]!=r["force_field"] || a["energy"].isNull() || r["energy"].isNull()) return {};
    return a["energy"].toDouble()-r["energy"].toDouble();
}

QVariantList EnsembleModel::referenceAtoms() const
{
    if (m_reference<0) return {};
    QVariantList heavy;
    for (const auto &atom:m_geometries[m_reference].toMap().value("atoms").toList())
        if (atom.toMap().value("atomic_number").toInt()>1) heavy.append(atom);
    return heavy;
}

QVariantList EnsembleModel::alignedAtoms() const
{
    if (m_reference<0 || rmsd().isNull()) return {};
    const auto matrix=m_transforms[m_reference].toList()[m_active].toList();
    auto atoms=m_geometries[m_active].toMap().value("atoms").toList();
    const char *axes[]={"x","y","z"};
    for (auto &value:atoms) {
        auto atom=value.toMap();
        const double x=atom["x"].toDouble(), y=atom["y"].toDouble(), z=atom["z"].toDouble();
        for (int i=0;i<3;++i) {
            const auto row=matrix[i].toList();
            atom[axes[i]]=row[0].toDouble()*x+row[1].toDouble()*y+row[2].toDouble()*z+row[3].toDouble();
        }
        value=atom;
    }
    return atoms;
}

QString EnsembleModel::csv() const
{
    QString out="conformer_id,reference_id,force_field,energy_kcal_mol,relative_energy_kcal_mol,rmsd_to_reference_angstrom,optimization,rank\r\n";
    const auto distances=m_rmsd[m_reference].toList();
    for (int i=0;i<m_rows.size();++i) {
        const auto row=m_rows[i].toMap();
        const QStringList fields={numeric(row["id"]),numeric(m_rows[m_reference].toMap()["id"]),
            csvField(row["force_field"].toString()),numeric(row["energy"]),numeric(row["relative_energy"]),
            numeric(distances[i]),csvField(row["optimization"].toString()),numeric(row["rank"])};
        out+=fields.join(',')+"\r\n";
    }
    return out;
}

bool EnsembleModel::save(const QUrl &url,const QString &format,bool confirmed)
{
    if (m_active<0 || !url.isLocalFile() || url.toLocalFile().isEmpty() || (format!="csv" && format!="sdf"))
        return fail("Choose an ensemble and a local CSV or SDF destination.");
    if (!confirmed && QFileInfo::exists(url.toLocalFile())) return fail("Confirm overwrite first.");
    const QByteArray bytes=(format=="csv"?csv():m_sdf).toUtf8();
    if (bytes.isEmpty()) return fail("No ensemble export data.");
    QSaveFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        return fail(file.errorString());
    m_error.clear(); emit errorChanged();
    return true;
}
