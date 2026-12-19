#include <QtTest>

#include "GeometryMeasurements.h"

#include <cmath>
#include <limits>

using GeometryMeasurements::Point;
using GeometryMeasurements::Result;

namespace {
void verifyValue(const Result &result, double expected, const QString &unit)
{
    QVERIFY2(result.valid, qPrintable(result.error));
    QVERIFY(std::isfinite(result.value));
    QVERIFY(std::abs(result.value - expected) < 1e-10);
    QCOMPARE(result.unit, unit);
    QVERIFY(result.error.isEmpty());
}

void verifyInvalid(const Result &result)
{
    QVERIFY(!result.valid);
    QVERIFY(std::isnan(result.value));
    QVERIFY(!result.error.isEmpty());
}
}

class GeometryMeasurementsTest : public QObject {
    Q_OBJECT

private slots:
    void distanceUsesThreeDimensionsAndAngstroms();
    void angleUsesMiddleAtom();
    void dihedralIsSignedAndOrdered();
    void translationAndScalingPreserveAngles();
    void coincidentCoordinatesAreRejected();
    void collinearDihedralPlanesAreRejected();
    void nonFiniteCoordinatesAreRejected();
    void largeFiniteCoordinatesAvoidIntermediateOverflow();
};

void GeometryMeasurementsTest::distanceUsesThreeDimensionsAndAngstroms()
{
    const Point a{2, -1, 4};
    const Point b{4, 2, 10};
    verifyValue(GeometryMeasurements::distance(a, b), 7.0, QStringLiteral("\u00c5"));
    verifyValue(GeometryMeasurements::distance(b, a), 7.0, QStringLiteral("\u00c5"));
    // A float coordinate container would lose this separation.
    verifyValue(GeometryMeasurements::distance({100000000, 0, 0}, {100000001, 0, 0}),
                1.0, QStringLiteral("\u00c5"));
}

void GeometryMeasurementsTest::angleUsesMiddleAtom()
{
    verifyValue(GeometryMeasurements::angle({1, 0, 0}, {0, 0, 0}, {0, 2, 0}),
                90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::angle({1, 0, 0}, {0, 0, 0}, {1, 1, 0}),
                45.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::angle({1, 0, 0}, {0, 0, 0}, {-2, 0, 0}),
                180.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::angle({1, 0, 0}, {0, 0, 0}, {2, 0, 0}),
                0.0, QStringLiteral("deg"));
}

void GeometryMeasurementsTest::dihedralIsSignedAndOrdered()
{
    const Point a{1, 0, 0};
    const Point b{0, 0, 0};
    const Point c{0, 1, 0};
    const Point d{0, 1, -1};
    verifyValue(GeometryMeasurements::dihedral(a, b, c, d), 90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::dihedral(a, b, c, {0, 1, 1}),
                -90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::dihedral(d, c, b, a), 90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::dihedral(a, c, b, d), -90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::dihedral(a, b, c, {1, 1, 0}),
                0.0, QStringLiteral("deg"));
    const Result trans = GeometryMeasurements::dihedral(a, b, c, {-1, 1, 0});
    QVERIFY(trans.valid);
    QVERIFY(std::abs(std::abs(trans.value) - 180.0) < 1e-10);
    QVERIFY(trans.value >= -180.0 && trans.value <= 180.0);
}

void GeometryMeasurementsTest::translationAndScalingPreserveAngles()
{
    verifyValue(GeometryMeasurements::angle({13, -8, 5}, {10, -8, 5}, {10, -5, 5}),
                90.0, QStringLiteral("deg"));
    verifyValue(GeometryMeasurements::dihedral({13, -8, 5}, {10, -8, 5},
                                             {10, -5, 5}, {10, -5, 2}),
                90.0, QStringLiteral("deg"));
}

void GeometryMeasurementsTest::coincidentCoordinatesAreRejected()
{
    const Point a{0, 0, 0};
    const Point b{1, 0, 0};
    const Point c{1, 1, 0};
    verifyInvalid(GeometryMeasurements::distance(a, a));
    verifyInvalid(GeometryMeasurements::distance(a, {1e-13, 0, 0}));
    verifyInvalid(GeometryMeasurements::angle(a, a, b));
    verifyInvalid(GeometryMeasurements::angle(a, b, b));
    verifyInvalid(GeometryMeasurements::dihedral(a, a, b, c));
    verifyInvalid(GeometryMeasurements::dihedral(a, b, b, c));
    verifyInvalid(GeometryMeasurements::dihedral(a, b, c, c));
}

void GeometryMeasurementsTest::collinearDihedralPlanesAreRejected()
{
    verifyInvalid(GeometryMeasurements::dihedral({-1, 0, 0}, {0, 0, 0},
                                               {1, 0, 0}, {1, 1, 0}));
    verifyInvalid(GeometryMeasurements::dihedral({0, 1, 0}, {0, 0, 0},
                                               {1, 0, 0}, {2, 0, 0}));
    verifyInvalid(GeometryMeasurements::dihedral({-1, 1e-14, 0}, {0, 0, 0},
                                               {1, 0, 0}, {1, 1, 0}));
}

void GeometryMeasurementsTest::nonFiniteCoordinatesAreRejected()
{
    for (double invalid : {std::numeric_limits<double>::infinity(),
                           -std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        for (int index = 0; index < 4; ++index) {
            Point points[] = {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0, 1, -1}};
            points[index].z = invalid;
            verifyInvalid(GeometryMeasurements::dihedral(points[0], points[1], points[2], points[3]));
            if (index < 3)
                verifyInvalid(GeometryMeasurements::angle(points[0], points[1], points[2]));
            if (index < 2)
                verifyInvalid(GeometryMeasurements::distance(points[0], points[1]));
        }
    }
}

void GeometryMeasurementsTest::largeFiniteCoordinatesAvoidIntermediateOverflow()
{
    const Result distance = GeometryMeasurements::distance({0, 0, 0}, {1e200, 0, 0});
    QVERIFY(distance.valid);
    QCOMPARE(distance.value, 1e200);
    verifyValue(GeometryMeasurements::angle({1e200, 0, 0}, {0, 0, 0}, {0, 1e200, 0}),
                90.0, QStringLiteral("deg"));
    const double limit = std::numeric_limits<double>::max();
    verifyInvalid(GeometryMeasurements::distance({-limit, 0, 0}, {limit, 0, 0}));
}

QTEST_GUILESS_MAIN(GeometryMeasurementsTest)

#include "tst_geometrymeasurements.moc"
