#pragma once

#include <QString>

#include <limits>

namespace GeometryMeasurements {

struct Point {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Result {
    bool valid = false;
    double value = std::numeric_limits<double>::quiet_NaN();
    QString unit;
    QString error;
};

// Coordinates are in angstroms. Separations <= 1e-12 angstrom are degenerate.
// Invalid results contain NaN and an error; callers must check valid first.
Result distance(const Point &a, const Point &b);

// Angle ABC at B, in [0, 180] degrees. Straight angles are valid.
Result angle(const Point &a, const Point &b, const Point &c);

// Signed rotation from plane ABC to BCD about B->C, in [-180, 180] degrees.
// Rejects planes with normalized cross-product magnitude <= 1e-12.
// Reversing all four atoms preserves the sign; reflecting geometry reverses it.
Result dihedral(const Point &a, const Point &b, const Point &c, const Point &d);

}
