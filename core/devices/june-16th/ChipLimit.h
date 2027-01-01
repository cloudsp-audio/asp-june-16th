#pragma once

#include "devices/june-16th/ChipValues.h"

#include <cmath>

namespace analog::june_16th {

// Spec S3: the delay chip's static curves, volts in and out. Slope 1 at 0, never more than the
// input; NaN stays NaN.

// tanh from its continued fraction, within 4e-10.
[[nodiscard]] inline double quickTanh(double x) noexcept {
    if (!(std::abs(x) < 1.5))
        return std::tanh(x);
    const double y = x * x;
    return x * (135135.0 + y * (17325.0 + y * (378.0 + y))) /
           (135135.0 + y * (62370.0 + y * (3150.0 + y * 28.0)));
}

// v1 and v2.
[[nodiscard]] inline double limitChip(double volts) noexcept {
    return chipLimitVolts * std::tanh(volts / chipLimitVolts);
}

// The default revision.
[[nodiscard]] inline double softenChip(double volts) noexcept {
    return chipSoftVolts * quickTanh(volts * (1.0 / chipSoftVolts));
}

} // namespace analog::june_16th
