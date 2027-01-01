#pragma once

#include "devices/june-16th/CircuitValues.h"

#include <array>
#include <complex>
#include <optional>

namespace analog::june_16th {

// A filter as H(s) = sum of residue / (s - pole), poles and residues in rad/s. Of each complex pair
// only the pole with the positive imaginary part is kept: it counts as twice its real part.
struct FilterModes {
    int realCount = 0, pairCount = 0;
    std::array<double, 6> realPole{}, realResidue{};
    std::array<std::complex<double>, 3> pairPole{}, pairResidue{};
};

// From the real networks. Empty if a network has no stable solution. Not for the audio thread.
[[nodiscard]] std::optional<FilterModes>
solvePreFilter(const FilterCapacitors &capacitors); // spec S1 + S2
[[nodiscard]] std::optional<FilterModes> solvePostFilter(const FilterCapacitors &capacitors,
                                                         double chipOutputOhms); // spec S4

} // namespace analog::june_16th
