#include "devices/june-16th/FilterModes.h"

#include "components/math/SquareMatrix.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace analog::june_16th {

namespace {

constexpr std::size_t stateCount = 6; // capacitors
constexpr std::size_t nodeCount = 8;
constexpr std::size_t unknownCount = nodeCount + stateCount;

using Complex = std::complex<double>;
using Vector = std::array<double, stateCount>;
using Matrix = math::SquareMatrix<stateCount>;
using Roots = std::array<Complex, stateCount>;

// Volts, milliamps, millisiemens, microfarads: rates come out in 1/ms, which keeps the polynomial
// coefficients in a safe range.
constexpr double milli = 1.0e3;
constexpr double micro = 1.0e6;
constexpr double perSecond = 1.0e3; // from 1/ms

// x' = a x + b u, y = c x. The direct term is 0 in both networks.
struct StateSpace {
    Matrix a{};
    Vector b{}, c{};
};

// Denominator: s^6 + sum of denominator[i] s^i. Numerator: sum of numerator[i] s^i.
struct TransferFunction {
    Vector denominator{}, numerator{};
};

// The network equations with every capacitor as a voltage source: the unknowns are the node
// voltages, then the capacitor currents.
class Network {
  public:
    static constexpr std::size_t ground = nodeCount;

    void addResistor(std::size_t a, std::size_t b, double ohms) noexcept {
        addConductance(a, b, milli / ohms);
    }

    void addCapacitor(std::size_t a, std::size_t b, double farads) noexcept {
        const std::size_t current = nodeCount + capacitorCount_;
        connect(a, current, 1.0);
        connect(b, current, -1.0);
        microfarads_[capacitorCount_++] = farads * micro;
    }

    // Spec S1: a current gm x (base - emitter) into the emitter, and gm / gain between the two.
    void addFollower(std::size_t base, std::size_t emitter, double amps) noexcept {
        const double gm = milli * amps / thermalVolts;
        addConductance(base, emitter, gm / followerCurrentGain);
        equations_[emitter][emitter] += gm;
        equations_[emitter][base] -= gm;
    }

    void addSource(std::size_t node, double ohms) noexcept {
        addResistor(node, ground, ohms);
        sourceNode_ = node;
        sourceConductance_ = milli / ohms;
    }

    [[nodiscard]] std::optional<StateSpace> solve(std::size_t outputNode) const noexcept {
        math::SquareMatrix<unknownCount> inverse{};
        if (!math::invert(equations_, inverse))
            return std::nullopt;
        StateSpace system;
        for (std::size_t row = 0; row < stateCount; ++row) {
            const auto &current = inverse[nodeCount + row];
            for (std::size_t column = 0; column < stateCount; ++column)
                system.a[row][column] = current[nodeCount + column] / microfarads_[row];
            system.b[row] = current[sourceNode_] * sourceConductance_ / microfarads_[row];
            system.c[row] = inverse[outputNode][nodeCount + row];
        }
        return system;
    }

  private:
    void addConductance(std::size_t a, std::size_t b, double siemens) noexcept {
        if (a != ground)
            equations_[a][a] += siemens;
        if (b != ground)
            equations_[b][b] += siemens;
        if (a != ground && b != ground) {
            equations_[a][b] -= siemens;
            equations_[b][a] -= siemens;
        }
    }

    void connect(std::size_t node, std::size_t current, double sign) noexcept {
        if (node == ground)
            return;
        equations_[node][current] = sign;
        equations_[current][node] = sign;
    }

    math::SquareMatrix<unknownCount> equations_{};
    Vector microfarads_{};
    std::size_t capacitorCount_ = 0;
    std::size_t sourceNode_ = 0;
    double sourceConductance_ = 0.0;
};

// The nodes of one section behind its first series resistor.
struct SectionNodes {
    std::size_t joint, base, emitter;
};

void addSectionBehindJoint(Network &network, const SectionNodes &nodes,
                           const FollowerSection &section, double emitterFarads,
                           double baseFarads) noexcept {
    network.addResistor(nodes.joint, nodes.base, section.seriesOhms);
    network.addCapacitor(nodes.joint, nodes.emitter, emitterFarads);
    network.addCapacitor(nodes.base, Network::ground, baseFarads);
    network.addResistor(nodes.emitter, Network::ground, section.emitterOhms);
    network.addFollower(nodes.base, nodes.emitter, section.followerAmps);
}

[[nodiscard]] Matrix product(const Matrix &left, const Matrix &right) noexcept {
    Matrix result{};
    for (std::size_t row = 0; row < stateCount; ++row)
        for (std::size_t k = 0; k < stateCount; ++k)
            for (std::size_t column = 0; column < stateCount; ++column)
                result[row][column] += left[row][k] * right[k][column];
    return result;
}

[[nodiscard]] double outputOf(const StateSpace &system, const Matrix &matrix) noexcept {
    double sum = 0.0;
    for (std::size_t row = 0; row < stateCount; ++row)
        for (std::size_t column = 0; column < stateCount; ++column)
            sum += system.c[row] * matrix[row][column] * system.b[column];
    return sum;
}

// Faddeev-LeVerrier.
[[nodiscard]] TransferFunction transferFunctionOf(const StateSpace &system) noexcept {
    TransferFunction result;
    Matrix m{};
    for (std::size_t i = 0; i < stateCount; ++i)
        m[i][i] = 1.0;
    for (std::size_t k = 1; k <= stateCount; ++k) {
        const std::size_t power = stateCount - k;
        result.numerator[power] = outputOf(system, m);
        m = product(system.a, m);
        double trace = 0.0;
        for (std::size_t i = 0; i < stateCount; ++i)
            trace += m[i][i];
        const double coefficient = -trace / static_cast<double>(k);
        result.denominator[power] = coefficient;
        for (std::size_t i = 0; i < stateCount; ++i)
            m[i][i] += coefficient;
    }
    return result;
}

[[nodiscard]] Complex evaluate(const Vector &coefficients, double leading, Complex s) noexcept {
    Complex value = leading;
    for (std::size_t i = stateCount; i-- > 0;)
        value = value * s + coefficients[i];
    return value;
}

[[nodiscard]] Complex denominatorSlope(const Vector &denominator, Complex s) noexcept {
    Complex value = static_cast<double>(stateCount);
    for (std::size_t i = stateCount; --i > 0;)
        value = value * s + static_cast<double>(i) * denominator[i];
    return value;
}

// Durand-Kerner, then one Newton step per root.
[[nodiscard]] std::optional<Roots> rootsOf(const Vector &denominator) noexcept {
    constexpr int iterationLimit = 200;
    constexpr double tolerance = 1.0e-10; // of the start radius
    constexpr double startAngle = 0.4;    // off the real axis, or the symmetry never breaks
    constexpr double sixth = 1.0 / static_cast<double>(stateCount);

    const double radius = std::pow(std::abs(denominator[0]), sixth);
    Roots roots;
    for (std::size_t i = 0; i < stateCount; ++i)
        roots[i] = std::polar(radius,
                              startAngle + 2.0 * std::numbers::pi * sixth * static_cast<double>(i));

    bool hasConverged = false;
    for (int iteration = 0; iteration < iterationLimit && !hasConverged; ++iteration) {
        hasConverged = true;
        for (std::size_t i = 0; i < stateCount; ++i) {
            Complex distances = 1.0;
            for (std::size_t j = 0; j < stateCount; ++j)
                if (j != i)
                    distances *= roots[i] - roots[j];
            const Complex step = evaluate(denominator, 1.0, roots[i]) / distances;
            roots[i] -= step;
            // Written so that NaN counts as not converged.
            hasConverged = hasConverged && std::abs(step) <= tolerance * radius;
        }
    }
    if (!hasConverged)
        return std::nullopt;
    for (Complex &root : roots)
        root -= evaluate(denominator, 1.0, root) / denominatorSlope(denominator, root);
    return roots;
}

[[nodiscard]] std::optional<FilterModes> modesOf(const TransferFunction &transfer) noexcept {
    const auto roots = rootsOf(transfer.denominator);
    if (!roots)
        return std::nullopt;

    constexpr double realTolerance = 1.0e-7; // imaginary part against the magnitude
    const auto residueAt = [&transfer](Complex pole) {
        return evaluate(transfer.numerator, 0.0, pole) /
               denominatorSlope(transfer.denominator, pole);
    };
    FilterModes modes;
    std::size_t reals = 0, pairs = 0;
    for (const Complex root : *roots) {
        if (!(root.real() < 0.0))
            return std::nullopt;
        if (std::abs(root.imag()) <= realTolerance * std::abs(root)) {
            modes.realPole[reals] = perSecond * root.real();
            modes.realResidue[reals++] = perSecond * residueAt(root.real()).real();
        } else if (root.imag() > 0.0 && pairs < modes.pairPole.size()) {
            modes.pairPole[pairs] = perSecond * root;
            modes.pairResidue[pairs++] = perSecond * residueAt(root);
        }
    }
    if (reals + 2 * pairs != stateCount)
        return std::nullopt;
    modes.realCount = static_cast<int>(reals);
    modes.pairCount = static_cast<int>(pairs);
    return modes;
}

[[nodiscard]] std::optional<FilterModes> modesOf(const Network &network,
                                                 std::size_t outputNode) noexcept {
    const auto system = network.solve(outputNode);
    return system ? modesOf(transferFunctionOf(*system)) : std::nullopt;
}

} // namespace

std::optional<FilterModes> solvePreFilter(const FilterCapacitors &capacitors) {
    constexpr SectionNodes first{0, 1, 2}, second{3, 4, 5};
    constexpr std::size_t biasNode = 6, chipInput = 7;

    // Spec S1.
    Network network;
    network.addSource(first.joint, preFirstSection.seriesOhms);
    addSectionBehindJoint(network, first, preFirstSection, capacitors.pre1Emitter,
                          capacitors.pre1Base);
    network.addResistor(first.emitter, second.joint, preSecondSection.seriesOhms);
    addSectionBehindJoint(network, second, preSecondSection, capacitors.pre2Emitter,
                          capacitors.pre2Base);
    // Spec S2, both lines as one.
    network.addCapacitor(second.emitter, biasNode, capacitors.lineCoupling * linesPerFilter);
    network.addResistor(biasNode, Network::ground, lineBiasBranchOhms / linesPerFilter);
    network.addResistor(biasNode, chipInput, lineSeriesOhms / linesPerFilter);
    network.addCapacitor(chipInput, Network::ground, capacitors.lineShunt * linesPerFilter);
    return modesOf(network, chipInput);
}

std::optional<FilterModes> solvePostFilter(const FilterCapacitors &capacitors,
                                           double chipOutputOhms) {
    constexpr std::size_t sum = 0, output = 7;
    constexpr SectionNodes first{1, 2, 3}, second{4, 5, 6};

    // Spec S4.
    Network network;
    network.addSource(sum, chipOutputOhms + chipSeriesOhms);
    network.addResistor(sum, Network::ground, sumShuntOhms);
    network.addCapacitor(sum, Network::ground, capacitors.sumShunt);
    network.addResistor(sum, first.joint, postFirstSection.seriesOhms);
    addSectionBehindJoint(network, first, postFirstSection, capacitors.post1Emitter,
                          capacitors.post1Base);
    network.addResistor(first.emitter, second.joint, postSecondSection.seriesOhms);
    addSectionBehindJoint(network, second, postSecondSection, capacitors.post2Emitter,
                          capacitors.post2Base);
    network.addCapacitor(second.emitter, output, capacitors.outputCoupling);
    network.addResistor(output, Network::ground, outputShuntOhms);
    network.addResistor(output, Network::ground, mixerWetOhms);
    return modesOf(network, output);
}

} // namespace analog::june_16th
