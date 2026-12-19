#include "GeometryMeasurements.h"

#include <cmath>

namespace {
using GeometryMeasurements::Point;
using GeometryMeasurements::Result;

constexpr double minimumLength = 1e-12;
constexpr double minimumPlaneSine = 1e-12;
constexpr double radiansToDegrees = 180.0 / 3.14159265358979323846;

bool finite(const Point &point)
{
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

Point difference(const Point &a, const Point &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

double length(const Point &point)
{
    return std::hypot(point.x, point.y, point.z);
}

Point divided(const Point &point, double divisor)
{
    return {point.x / divisor, point.y / divisor, point.z / divisor};
}

bool direction(const Point &from, const Point &to, Point &result)
{
    const Point vector = difference(to, from);
    const double magnitude = length(vector);
    if (!std::isfinite(magnitude) || magnitude <= minimumLength)
        return false;
    result = divided(vector, magnitude);
    return true;
}

double dot(const Point &a, const Point &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Point cross(const Point &a, const Point &b)
{
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

Result invalid(const QString &unit, const QString &error)
{
    return {false, std::numeric_limits<double>::quiet_NaN(), unit, error};
}
}

namespace GeometryMeasurements {

Result distance(const Point &a, const Point &b)
{
    const QString unit = QStringLiteral("\u00c5");
    if (!finite(a) || !finite(b))
        return invalid(unit, QStringLiteral("Coordinates must be finite."));
    const double value = length(difference(b, a));
    if (!std::isfinite(value))
        return invalid(unit, QStringLiteral("Distance exceeds the numeric range."));
    if (value <= minimumLength)
        return invalid(unit, QStringLiteral("Selected atoms have coincident positions."));
    return {true, value, unit, {}};
}

Result angle(const Point &a, const Point &b, const Point &c)
{
    const QString unit = QStringLiteral("deg");
    if (!finite(a) || !finite(b) || !finite(c))
        return invalid(unit, QStringLiteral("Coordinates must be finite."));
    Point first, second;
    if (!direction(b, a, first) || !direction(b, c, second))
        return invalid(unit, QStringLiteral("Angle has a coincident or unrepresentable bond vector."));
    const double value = std::atan2(length(cross(first, second)), dot(first, second))
                         * radiansToDegrees;
    return {true, value, unit, {}};
}

Result dihedral(const Point &a, const Point &b, const Point &c, const Point &d)
{
    const QString unit = QStringLiteral("deg");
    if (!finite(a) || !finite(b) || !finite(c) || !finite(d))
        return invalid(unit, QStringLiteral("Coordinates must be finite."));
    Point first, middle, last;
    if (!direction(a, b, first) || !direction(b, c, middle) || !direction(c, d, last))
        return invalid(unit, QStringLiteral("Dihedral has a coincident or unrepresentable bond vector."));

    Point firstNormal = cross(first, middle);
    Point secondNormal = cross(middle, last);
    const double firstLength = length(firstNormal);
    const double secondLength = length(secondNormal);
    if (firstLength <= minimumPlaneSine || secondLength <= minimumPlaneSine)
        return invalid(unit, QStringLiteral("Dihedral is undefined for collinear atoms."));
    firstNormal = divided(firstNormal, firstLength);
    secondNormal = divided(secondNormal, secondLength);
    const double value = std::atan2(dot(cross(firstNormal, secondNormal), middle),
                                    dot(firstNormal, secondNormal)) * radiansToDegrees;
    return {true, value, unit, {}};
}

}
