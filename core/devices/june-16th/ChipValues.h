#pragma once

// Spec S3.
namespace analog::june_16th {

// Limit of the chip's curve. FITTED to a secondary reference, not hardware validation: the maker's
// distortion points are given up on purpose.
inline constexpr double chipLimitVolts = 8.05;
// The default revision. FITTED to a secondary reference, not hardware validation.
inline constexpr double chipSoftVolts = 5.9;

} // namespace analog::june_16th
