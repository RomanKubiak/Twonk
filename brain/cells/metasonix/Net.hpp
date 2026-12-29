#pragma once

/// @file Net.hpp
/// @brief A small circuit simulator: a board's netlist solved every sample by modified nodal analysis
///        with Newton's method, as SPICE does it, small enough for the audio thread.
///
///  - Nodes are unknowns (@c Net::node) or driven (@ref ms::Net::source "source": ground, B+, the input, a pot's wiper
///    taken as its Thevenin source...).
///  - Resistors and capacitors are linear; capacitors are trapezoidal companions, as ngspice's
///    default method makes them. Values may change between samples (pots, switches): the linear
///    matrix is rebuilt before the next solve.
///  - The nodes no tube touches are eliminated once (Kron reduction) whenever a value changes, so
///    Newton runs on the tubes' nodes alone.
///  - Tubes (Tubes.hpp) are evaluated from their tables with their slopes and stamped into the
///    Jacobian. Each sample starts from a linear prediction of the last two; the Jacobian factored
///    last is used again (chord steps) until a sample does not settle in two, then it is evaluated
///    and factored afresh. A sample is solved when no node moves more than @ref ms::Net::settled.
///  - The neon lamp is a two-state element: off it leaks nothing, it strikes over its striking
///    voltage and holds its maintaining voltage over a small resistance until its current falls
///    under the extinction current.
///
/// The same netlist is written as an ngspice deck by @ref ms::Net::spice (tools/metasonix runs it), with the
/// tubes as B-sources from the same templates: what ngspice computes is the circuit the cell runs.
///
/// Real time: everything is allocated when the netlist is built and @ref ms::Net::prepare runs; @ref ms::Net::step
/// allocates nothing.
#include <array>
#include <string>
#include <variant>
#include <vector>

#include "Tubes.hpp"

namespace ms {

constexpr int gnd = -1;

/// @brief A neon lamp (an NE-2 class bulb).
struct Neon {
    double strike = 68.0, maintain = 56.0, resistance = 2000.0, extinction = 60e-6;
};

class Net {
public:
    static constexpr int maxIterations = 60;   ///< a sample that has not settled by then keeps its last iterate
    double settled = 1e-6;   ///< a sample is solved when no node moves more than this (volts) in an iteration

    // ---- building (control thread)
    int node(const char* name);
    /// @brief A driven node: its voltage is given (setSource). Returns its id (< gnd).
    int source(const char* name, double volts);
    int resistor(int a, int b, double ohms);
    int capacitor(int a, int b, double farads);
    template <class Tube> int tube(const char* name, const Tube& t, std::initializer_list<int> pins)
    {
        Device d;
        d.name = name;
        d.model = t;
        t.tabulate(d.table);
        int k = 0;
        for (int p : pins) d.pins[static_cast<std::size_t>(k++)] = p;
        d.count = k;
        devices.push_back(d);
        return static_cast<int>(devices.size()) - 1;
    }
    int neon(const char* name, int a, int b, const Neon& n);

    // ---- running
    void setResistor(int h, double ohms);
    void setCapacitor(int h, double farads);
    void setSource(int s, double volts) { sourceV[static_cast<std::size_t>(-2 - s)] = volts; }
    double sourceVolts(int s) const { return sourceV[static_cast<std::size_t>(-2 - s)]; }
    /// @brief Size everything for @p rate and find the operating point (caps open, the sources
    ///        stepped up to their values). False when it did not converge.
    bool prepare(double rate);
    /// @brief The DC operating point again (the sources as they are now), caps charged to it.
    bool operatingPoint();
    /// @brief One sample.
    void step();
    double v(int n) const { return n >= 0 ? x[static_cast<std::size_t>(n)] : n == gnd ? 0.0 : sourceV[static_cast<std::size_t>(-2 - n)]; }
    double neonCurrent(int h) const;
    bool neonLit(int h) const { return neons[static_cast<std::size_t>(h)].on; }
    int nodes() const { return static_cast<int>(names.size()); }
    int lastIterations() const { return iterations; }
    /// @brief Samples whose Newton did not converge since the last call (they keep the last iterate).
    int takeFailures() { const int f = failures; failures = 0; return f; }
    /// @brief Rescues (a continuation, an operating point again) still allowed: the cell sets it each
    ///        block, so no input can keep the solve searching past the block's time. Spent, a sample
    ///        that does not settle within a few steps keeps its iterate.
    int budget = 1 << 30;
    long long totalIterations = 0, totalSteps = 0, reductions = 0, continued = 0, resets = 0;   ///< for the bench

    /// @brief The netlist as ngspice lines (elements only: no analysis). Sources named in
    ///        @p replace get that text after their nodes instead of their DC value ("SIN(...)").
    std::string spice(const std::vector<std::pair<std::string, std::string>>& replace = {}) const;
    std::string nodeName(int n) const;

private:
    struct Element { int a, b; double value, g; };
    struct Cap { int a, b; double c; double vPrev = 0.0, iPrev = 0.0, g = 0.0; };
    struct Lamp { int a, b; Neon n; std::string name; bool on = false; };
    struct Device {
        std::string name;
        std::variant<Pentode, Triode, GatedBeam, SheetBeam> model;
        std::array<int, 7> pins{};
        int count = 0;
        Table table;
    };

    /// @brief Rebuild the linear matrix and its reduction onto the tubes' nodes.
    void reduce(bool dc);
    /// @brief The right side of every node for this sample: the sources through the linear
    ///        elements, the capacitors' history, the lamps' maintaining voltage.
    void rightSide(bool dc, double scale);
    bool newton(bool dc, double scale);
    /// @brief A sample Newton could not settle (a regenerative edge: a multivibrator snapping):
    ///        every node tied to where it was by a conductance stepped down to nothing, the
    ///        solution marched along (pseudo-transient continuation), as stray capacitance would.
    bool continuation();
    template <bool slopes> void devices_(const double* vn, double scale);
    void recover();   ///< the eliminated nodes from the kept
    static bool factor(std::vector<double>& m, std::vector<int>& p, int n);
    static void backSolve(const std::vector<double>& m, const std::vector<int>& p, int n, double* b);

    std::vector<std::string> names, sourceNames;
    std::vector<double> sourceV;
    std::vector<Element> resistors;
    std::vector<Cap> caps;
    std::vector<Lamp> neons;
    std::vector<Device> devices;

    int n = 0, nn = 0, nl = 0;              ///< all nodes; the tubes' (kept); the rest (eliminated)
    std::vector<int> local;                 ///< node -> its index among the kept (>= 0) or the eliminated (-1 - i)
    std::vector<int> keptNodes, goneNodes;
    double dt = 1.0 / 96000.0;
    bool dirty = true, haveLu = false;   ///< the matrix wants rebuilding; jac holds a factored Jacobian
    std::vector<double> g;                  ///< the linear matrix, n x n
    std::vector<double> s, p, r, linv;      ///< S = Gnn - Gnl Gll^-1 Gln, P = Gnl Gll^-1, R = Gll^-1 Gln, Gll^-1
    std::vector<double> b, bn;              ///< every node's right side; the kept's, reduced
    std::vector<double> jac, f, cur;        ///< the Jacobian (LU), the residual, the devices' currents (kept)
    std::vector<int> perm, permL;
    std::vector<double> x, x1, x2, vn;      ///< all nodes now, the last two samples (kept), the iterate (kept)
    std::vector<double> anchor;             ///< continuation: where each kept node is tied
    double hold = 0.0;                      ///< continuation: the tie's conductance
    int jumps = 0;
    int iterations = 0, failures = 0;
};

}  // namespace ms
