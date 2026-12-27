#include "look.hpp"
#include <algorithm>
#include <bit>
#include <compare>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <sstream>

namespace ww::convert {
namespace {

using namespace native;

// What a program asks for and six stages do not give.
struct Unfit : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---------------------------------------------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------------------------------------------

using Id = std::int16_t;
constexpr Id kNothing = -1;
constexpr std::uint8_t kFogImage = 0xFF; // In place of an image number: the fog amount

enum class Kind : std::uint8_t { Constant, Texture, Raster, Fog, Part, Invert, Multiply, Mix, Add, Subtract, Signed, Scale };

// A value of 0 to 1 for each colour component, or one value for all three (then only index 0 of the arrays counts).
struct Node {
    Kind kind{};
    bool vector{};
    std::uint8_t number{};              // Texture: image pair. Scale: 1 x2, 2 x4. Part: component
    std::array<std::uint8_t, 3> low{};  // Constant: parameters. Raster: value where the light is 0
    std::array<std::uint8_t, 3> high{}; // Raster: value where the light is 1
    std::array<std::uint8_t, 3> part{}; // Texture, raster: component read
    std::vector<Id> of{};
    auto operator<=>(const Node&) const = default;
};

// One PICA operation: op of up to three nodes, times 1 << scale.
enum Op : std::uint8_t { Replace, Modulate, AddOp, AddSigned, Interpolate, SubtractOp, MultiplyAdd = 8, AddMultiply = 9 };
struct Tile {
    std::uint8_t op{}, count{};
    std::array<Id, 3> of{kNothing, kNothing, kNothing};
    std::uint8_t scale{};
};

class Expressions {
public:
    std::vector<std::pair<std::uint8_t, std::uint8_t>> images;
    std::vector<Derived> derived;

    const Node& operator[](Id id) const { return nodes_[std::size_t(id)]; }
    std::size_t size() const { return nodes_.size(); }

    // ---- Parameters worked out from others ----
    std::uint8_t derive(Derived d) {
        for (std::size_t i = 0; i < derived.size(); ++i) {
            const Derived& e = derived[i];
            if (e.a == d.a && e.b == d.b && e.c == d.c && e.d == d.d && e.subtract == d.subtract && e.scale == d.scale && e.wrap == d.wrap)
                return std::uint8_t(P_Derived + i);
        }
        if (derived.size() == std::size(Look{}.derived)) throw Unfit("more than twelve derived values");
        derived.push_back(d);
        return std::uint8_t(P_Derived + derived.size() - 1);
    }
    std::uint8_t times(std::uint8_t p, std::uint8_t q) {
        if (p == P_Zero || q == P_Zero) return P_Zero;
        if (p == P_One) return q;
        if (q == P_One) return p;
        if (p > q) std::swap(p, q);
        return derive({P_Zero, p, q, P_Zero, 0, 0, 0, 0});
    }
    std::uint8_t blend(std::uint8_t a, std::uint8_t b, std::uint8_t c) {
        if (c == P_Zero || a == b) return a;
        if (c == P_One) return b;
        if (a == P_Zero) return times(b, c);
        return derive({a, b, c, P_Zero, 0, 0, 0, 0});
    }
    std::uint8_t plus(std::uint8_t p, std::uint8_t q) {
        if (p == P_Zero) return q;
        if (q == P_Zero) return p;
        if (p == P_One || q == P_One) return P_One;
        return derive({q, q, P_Zero, p, 0, 0, 0, 0});
    }
    std::uint8_t minus(std::uint8_t p, std::uint8_t q) {
        if (q == P_Zero) return p;
        if (p == P_Zero || q == P_One || p == q) return P_Zero;
        if (p == P_One && q > P_Eighth && q <= P_Eighth + 7) return std::uint8_t(P_Eighth + 8 - (q - P_Eighth));
        return derive({q, q, P_Zero, p, 1, 0, 0, 0});
    }
    std::uint8_t scaled(std::uint8_t p, std::uint8_t scale) {
        if (p == P_Zero || p == P_One) return p;
        return derive({p, p, P_Zero, P_Zero, 0, scale, 0, 0});
    }

    // ---- Nodes ----
    Id constant(std::uint8_t p) { return add({.kind = Kind::Constant, .low = {p, 0, 0}}); }
    Id constant(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (r == g && g == b) return constant(r);
        return add({.kind = Kind::Constant, .vector = true, .low = {r, g, b}});
    }
    Id texture(std::uint8_t pair, std::uint8_t component) { return add({.kind = Kind::Texture, .number = pair, .part = {component, 0, 0}}); }
    Id textureColor(std::uint8_t pair) { return add({.kind = Kind::Texture, .vector = true, .number = pair, .part = {0, 1, 2}}); }
    Id raster(std::uint8_t component) { return add({.kind = Kind::Raster, .low = {P_Zero, 0, 0}, .high = {P_One, 0, 0}, .part = {component, 0, 0}}); }
    Id rasterColor() { return add({.kind = Kind::Raster, .vector = true, .low = {P_Zero, P_Zero, P_Zero}, .high = {P_One, P_One, P_One}, .part = {0, 1, 2}}); }
    Id fog() { return add({.kind = Kind::Fog}); }

    bool is(Id id, std::uint8_t parameter) const { return (*this)[id].kind == Kind::Constant && !(*this)[id].vector && (*this)[id].low[0] == parameter; }
    bool isConstant(Id id) const { return (*this)[id].kind == Kind::Constant; }
    bool isLeaf(Id id) const { return (*this)[id].kind <= Kind::Fog; }

    // f of the components of up to three constants.
    template <class F> Id each(F f, Id a, Id b = kNothing, Id c = kNothing) {
        const auto at = [&](Id id, int i) -> std::uint8_t { return id == kNothing ? std::uint8_t(P_Zero) : (*this)[id].low[(*this)[id].vector ? i : 0]; };
        const auto vector = [&](Id id) { return id != kNothing && (*this)[id].vector; };
        if (!vector(a) && !vector(b) && !vector(c)) return constant(f(at(a, 0), at(b, 0), at(c, 0)));
        std::array<std::uint8_t, 3> r{};
        for (int i = 0; i < 3; ++i) r[std::size_t(i)] = f(at(a, i), at(b, i), at(c, i));
        return constant(r[0], r[1], r[2]);
    }

    // The raster value with its end values changed by f.
    template <class F> Id ends(Id raster, F f) {
        Node n = (*this)[raster];
        const auto end = [&](std::array<std::uint8_t, 3> v) { return n.vector ? constant(v[0], v[1], v[2]) : constant(v[0]); };
        const Id low = f(end(n.low)), high = f(end(n.high));
        return line(low, high, n);
    }
    // A raster value going from low to high (constants) as the component chosen by shape goes from 0 to 1.
    Id line(Id low, Id high, const Node& shape) {
        const Node l = (*this)[low], h = (*this)[high];
        Node n{.kind = Kind::Raster, .vector = shape.vector || l.vector || h.vector};
        for (std::size_t i = 0; i < (n.vector ? 3u : 1u); ++i) {
            n.low[i] = l.low[l.vector ? i : 0];
            n.high[i] = h.low[h.vector ? i : 0];
            n.part[i] = shape.part[shape.vector ? i : 0];
        }
        if (low == high) return low;
        return add(std::move(n));
    }

    Id invert(Id x) {
        const Node n = (*this)[x];
        if (n.kind == Kind::Constant) return each([this](auto p, auto, auto) { return minus(P_One, p); }, x);
        if (n.kind == Kind::Invert) return n.of[0];
        if (n.kind == Kind::Raster) return ends(x, [this](Id e) { return invert(e); });
        return add({.kind = Kind::Invert, .vector = n.vector, .of = {x}});
    }

    Id multiply(std::vector<Id> factors) {
        std::vector<Id> flat;
        Id known = constant(P_One);
        for (std::size_t i = 0; i < factors.size(); ++i) {
            const Node n = (*this)[factors[i]];
            if (n.kind == Kind::Multiply) factors.insert(factors.end(), n.of.begin(), n.of.end());
            else if (n.kind == Kind::Constant) known = each([this](auto p, auto q, auto) { return times(p, q); }, known, factors[i]);
            else flat.push_back(factors[i]);
        }
        if (is(known, P_Zero)) return known;
        if (!is(known, P_One)) {
            // A constant factor costs nothing inside a raster value, or inside a mix of two constants.
            bool placed = false;
            for (Id& f : flat) {
                const Node n = (*this)[f];
                if (n.kind == Kind::Raster) f = ends(f, [&](Id e) { return multiply({e, known}); });
                else if (n.kind == Kind::Mix && isConstant(n.of[0]) && isConstant(n.of[1])) f = mix(multiply({n.of[0], known}), multiply({n.of[1], known}), n.of[2]);
                else continue;
                placed = true;
                break;
            }
            if (!placed) flat.push_back(known);
        }
        if (flat.empty()) return known;
        if (flat.size() == 1) return flat[0];
        std::sort(flat.begin(), flat.end());
        return add({.kind = Kind::Multiply, .vector = anyVector(flat), .of = std::move(flat)});
    }

    Id mix(Id a, Id b, Id c) {
        if (is(c, P_Zero) || a == b) return a;
        if (is(c, P_One)) return b;
        if (is(a, P_Zero)) return multiply({b, c});
        if (is(b, P_Zero)) return multiply({a, invert(c)});
        const Node n = (*this)[c];
        if (isConstant(a) && isConstant(b)) {
            if (n.kind == Kind::Constant) return each([this](auto p, auto q, auto r) { return blend(p, q, r); }, a, b, c);
            if (n.kind == Kind::Raster) {
                Id low = kNothing, high = kNothing;
                ends(c, [&](Id e) { (low == kNothing ? low : high) = e; return e; });
                return line(mix(a, b, low), mix(a, b, high), n);
            }
        }
        if (n.kind == Kind::Invert) return mix(b, a, n.of[0]);
        return add({.kind = Kind::Mix, .vector = anyVector({a, b, c}), .of = {a, b, c}});
    }

    Id sum(std::vector<Id> terms) {
        std::vector<Id> flat;
        Id known = constant(P_Zero);
        for (std::size_t i = 0; i < terms.size(); ++i) {
            const Node n = (*this)[terms[i]];
            if (n.kind == Kind::Add) terms.insert(terms.end(), n.of.begin(), n.of.end());
            else if (n.kind == Kind::Constant) known = each([this](auto p, auto q, auto) { return plus(p, q); }, known, terms[i]);
            else flat.push_back(terms[i]);
        }
        if (is(known, P_One)) return known;
        if (!is(known, P_Zero)) flat.push_back(known);
        if (flat.empty()) return known;
        if (flat.size() == 1) return flat[0];
        std::sort(flat.begin(), flat.end());
        return add({.kind = Kind::Add, .vector = anyVector(flat), .of = std::move(flat)});
    }

    Id subtract(Id d, Id x) {
        if (is(x, P_Zero)) return d;
        if (is(d, P_Zero) || is(x, P_One)) return constant(P_Zero);
        if (isConstant(d) && isConstant(x)) return each([this](auto p, auto q, auto) { return minus(p, q); }, d, x);
        if (is(d, P_One)) return invert(x);
        return add({.kind = Kind::Subtract, .vector = anyVector({d, x}), .of = {d, x}});
    }

    Id signedSum(Id x, Id y) { // x + y - 1/2
        const Id half = constant(P_Eighth + 4);
        if (is(x, P_Zero)) return subtract(y, half);
        if (is(y, P_Zero)) return subtract(x, half);
        return add({.kind = Kind::Signed, .vector = anyVector({x, y}), .of = {std::min(x, y), std::max(x, y)}});
    }

    Id scale(Id x, std::uint8_t by) {
        if (!by || is(x, P_Zero) || is(x, P_One)) return x;
        const Node n = (*this)[x];
        if (n.kind == Kind::Constant) return each([&](auto p, auto, auto) { return scaled(p, by); }, x);
        if (n.kind == Kind::Scale && n.number + by <= 2) return scale(n.of[0], std::uint8_t(n.number + by));
        return add({.kind = Kind::Scale, .vector = n.vector, .number = by, .of = {x}});
    }

    // x > y, as a slope 32 times as steep as the difference.
    Id above(Id x, Id y) {
        if (is(x, P_Zero) || is(y, P_One) || x == y) return constant(P_Zero); // Never true
        const Id difference = scale(subtract(x, y), 2);
        if (isConstant(difference)) throw Unfit("comparison of constants");
        return scale(add({.kind = Kind::Add, .vector = (*this)[difference].vector, .of = {difference, difference}}), 2);
    }

    Id component(Id x, std::uint8_t c) {
        const Node n = (*this)[x];
        if (!n.vector) return x;
        if (n.kind == Kind::Constant) return constant(n.low[c]);
        if (n.kind == Kind::Texture) return texture(n.number, n.part[c]);
        if (n.kind == Kind::Raster) return add({.kind = Kind::Raster, .low = {n.low[c], 0, 0}, .high = {n.high[c], 0, 0}, .part = {n.part[c], 0, 0}});
        return add({.kind = Kind::Part, .number = c, .of = {x}});
    }

    // The images the given nodes are made from.
    std::set<std::uint8_t> imagesIn(const std::vector<Id>& roots) const {
        std::set<std::uint8_t> found;
        std::set<Id> seen;
        std::vector<Id> open = roots;
        while (!open.empty()) {
            const Id id = open.back();
            open.pop_back();
            if (id == kNothing || !seen.insert(id).second) continue;
            const Node& n = (*this)[id];
            if (n.kind == Kind::Texture) found.insert(n.number);
            open.insert(open.end(), n.of.begin(), n.of.end());
        }
        return found;
    }

    std::uint8_t imagePair(std::uint8_t map, std::uint8_t coordinate) {
        const std::pair pair{map, coordinate};
        const auto at = std::find(images.begin(), images.end(), pair);
        if (at != images.end()) return std::uint8_t(at - images.begin());
        images.push_back(pair);
        return std::uint8_t(images.size() - 1);
    }

    // Every way to work a node out in one stage from other nodes.
    const std::vector<Tile>& tiles(Id id) {
        if (const auto at = tiles_.find(id); at != tiles_.end()) return at->second;
        std::vector<Tile> out;
        const Node n = (*this)[id];
        const auto some = [&](const std::vector<Id>& all, unsigned mask, auto make) {
            std::vector<Id> chosen;
            for (std::size_t i = 0; i < all.size(); ++i)
                if (mask >> i & 1) chosen.push_back(all[i]);
            return chosen.size() == 1 ? chosen[0] : make(chosen);
        };
        const auto product = [&](const std::vector<Id>& v) { return multiply(v); };
        const auto total = [&](const std::vector<Id>& v) { return sum(v); };
        switch (n.kind) {
        case Kind::Multiply: {
            const unsigned all = (1u << n.of.size()) - 1;
            for (unsigned mask = 1; mask < all; mask += 2)
                out.push_back({Modulate, 2, {some(n.of, mask, product), some(n.of, all & ~mask, product), kNothing}, 0});
            for (std::size_t i = 0; i < n.of.size(); ++i) {
                const Node f = (*this)[n.of[i]];
                if (f.kind != Kind::Add) continue;
                const Id rest = some(n.of, all & ~(1u << i), product);
                const unsigned terms = (1u << f.of.size()) - 1;
                for (unsigned mask = 1; mask < terms; mask += 2)
                    out.push_back({AddMultiply, 3, {some(f.of, mask, total), some(f.of, terms & ~mask, total), rest}, 0});
            }
            break;
        }
        case Kind::Add: {
            const unsigned all = (1u << n.of.size()) - 1;
            if (n.of.size() == 2) {
                const Node x = (*this)[n.of[0]], y = (*this)[n.of[1]];
                if (x.kind == Kind::Multiply && y.kind == Kind::Multiply)
                    for (const Id shared : x.of)
                        if (std::find(y.of.begin(), y.of.end(), shared) != y.of.end()) {
                            auto a = x.of, b = y.of;
                            a.erase(std::find(a.begin(), a.end(), shared));
                            b.erase(std::find(b.begin(), b.end(), shared));
                            out.push_back({AddMultiply, 3, {multiply(a), multiply(b), shared}, 0});
                        }
            }
            for (std::size_t i = 0; i < n.of.size(); ++i) {
                const Node f = (*this)[n.of[i]];
                if (f.kind != Kind::Multiply) continue;
                const Id rest = some(n.of, all & ~(1u << i), total);
                const unsigned factors = (1u << f.of.size()) - 1;
                for (unsigned mask = 1; mask < factors; mask += 2)
                    out.push_back({MultiplyAdd, 3, {some(f.of, mask, product), some(f.of, factors & ~mask, product), rest}, 0});
            }
            for (unsigned mask = 1; mask < all; mask += 2)
                out.push_back({AddOp, 2, {some(n.of, mask, total), some(n.of, all & ~mask, total), kNothing}, 0});
            break;
        }
        case Kind::Mix: out.push_back({Interpolate, 3, {n.of[1], n.of[0], n.of[2]}, 0}); break;
        case Kind::Subtract: out.push_back({SubtractOp, 2, {n.of[0], n.of[1], kNothing}, 0}); break;
        case Kind::Signed: out.push_back({AddSigned, 2, {n.of[0], n.of[1], kNothing}, 0}); break;
        case Kind::Scale: {
            const std::vector<Tile> inner = tiles(n.of[0]);
            for (Tile t : inner)
                if (t.scale + n.number <= 2) {
                    t.scale = std::uint8_t(t.scale + n.number);
                    out.push_back(t);
                }
            break;
        }
        default: break;
        }
        out.push_back({Replace, 1, {id, kNothing, kNothing}, 0});
        return tiles_.emplace(id, std::move(out)).first->second;
    }

private:
    bool anyVector(const std::vector<Id>& v) const {
        return std::any_of(v.begin(), v.end(), [this](Id i) { return (*this)[i].vector; });
    }
    Id add(Node n) {
        const auto [at, fresh] = ids_.emplace(n, Id(nodes_.size()));
        if (fresh) nodes_.push_back(std::move(n));
        return at->second;
    }
    std::vector<Node> nodes_;
    std::map<Node, Id> ids_;
    std::map<Id, std::vector<Tile>> tiles_;
};

// ---------------------------------------------------------------------------------------------------------------
// From the source's steps to expressions
// ---------------------------------------------------------------------------------------------------------------

struct Result { Id color, alpha; };

// Images given in `flat` are read as a constant: the way out for a program with too many of them.
using FlatImages = std::map<std::pair<std::uint8_t, std::uint8_t>, std::uint8_t>;

Result read(Expressions& e, const Program& p, const FlatImages& flat) {
    std::array<Id, 4> color{}, alpha{}; // Previous result, registers 0-2
    std::map<Id, Id> summand;           // A register's first value as input d, which keeps its sign and size
    for (std::size_t i = 0; i < 3; ++i) {
        const auto c = std::uint8_t(P_Color + 4 * i), d = std::uint8_t(P_Sum + 4 * i);
        color[i + 1] = e.constant(c, std::uint8_t(c + 1), std::uint8_t(c + 2));
        alpha[i + 1] = e.constant(std::uint8_t(c + 3));
        summand[color[i + 1]] = e.constant(d, std::uint8_t(d + 1), std::uint8_t(d + 2));
        summand[alpha[i + 1]] = e.constant(std::uint8_t(d + 3));
    }
    color[0] = alpha[0] = kNothing;
    const auto asSummand = [&](Id id) {
        const auto at = summand.find(id);
        return at == summand.end() ? id : at->second;
    };
    for (const Program::Step& s : p.steps) {
        const auto konst = [&](unsigned k, bool wantColor) -> Id {
            if (k == 0) return e.constant(P_One);
            if (k < 8) return e.constant(std::uint8_t(P_Eighth + 8 - k));
            if (wantColor && k >= 12 && k < 16) {
                const auto c = std::uint8_t(P_Konst + 4 * (k - 12));
                return e.constant(c, std::uint8_t(c + 1), std::uint8_t(c + 2));
            }
            if (k >= 16 && k < 32) return e.constant(std::uint8_t(P_Konst + 4 * ((k - 16) & 3) + ((k - 16) >> 2)));
            throw Unfit("konst selector " + std::to_string(k));
        };
        const auto textureColor = [&]() -> Id {
            if (s.map == 0xFF) return e.constant(P_One);
            if (const auto at = flat.find({s.map, s.coordinate}); at != flat.end()) return e.constant(at->second);
            const std::uint8_t pair = e.imagePair(s.map, s.coordinate);
            if (s.texture[0] == s.texture[1] && s.texture[1] == s.texture[2]) return e.texture(pair, s.texture[0]);
            if (s.texture[0] != 0 || s.texture[1] != 1 || s.texture[2] != 2) throw Unfit("image components in another order");
            return e.textureColor(pair);
        };
        const auto textureAlpha = [&]() -> Id {
            if (s.map == 0xFF) return e.constant(P_One);
            if (const auto at = flat.find({s.map, s.coordinate}); at != flat.end()) return e.constant(at->second);
            return e.texture(e.imagePair(s.map, s.coordinate), s.texture[3]);
        };
        const auto rasterPart = [&](unsigned c) -> Id {
            if (!s.raster) return e.constant(P_Zero);
            const std::uint8_t part = s.rasterPart[c];
            if (part == 3 ? p.fixedAlpha : p.fixedColor) return e.constant(std::uint8_t(P_Material + part));
            return e.raster(part);
        };
        const auto rasterColor = [&]() -> Id {
            if (!s.raster) return e.constant(P_Zero);
            const auto& r = s.rasterPart;
            if (r[0] == r[1] && r[1] == r[2]) return rasterPart(0);
            if (r[0] != 0 || r[1] != 1 || r[2] != 2) throw Unfit("raster components in another order");
            if (p.fixedColor) return e.constant(P_Material, P_Material + 1, P_Material + 2);
            return e.rasterColor();
        };
        const auto known = [](Id id) {
            if (id == kNothing) throw Unfit("reads the result before there is one");
            return id;
        };
        const auto colorInput = [&](unsigned n) -> Id {
            switch (n & 15) {
            case 0: return known(color[0]);
            case 1: return known(alpha[0]);
            case 2: case 4: case 6: return color[n / 2];
            case 3: case 5: case 7: return alpha[(n - 1) / 2];
            case 8: return textureColor();
            case 9: return textureAlpha();
            case 10: return rasterColor();
            case 11: return rasterPart(3);
            case 12: return e.constant(P_One);
            case 13: return e.constant(P_Eighth + 4);
            case 14: return konst(s.konstColor, true);
            default: return e.constant(P_Zero);
            }
        };
        const auto alphaInput = [&](unsigned n) -> Id {
            switch (n & 7) {
            case 0: return known(alpha[0]);
            case 1: case 2: case 3: return alpha[n];
            case 4: return textureAlpha();
            case 5: return rasterPart(3);
            case 6: return konst(s.konstAlpha, false);
            default: return e.constant(P_Zero);
            }
        };
        const Stage& t = s.stage;
        const auto combine = [&](const auto& input, const std::array<std::uint8_t, 4>& in, unsigned op, unsigned bias, unsigned scale, bool clamped, bool forAlpha) -> Id {
            const auto get = [&](unsigned i) { return input(in[i]); };
            if (op > 1) {
                if (op != 8 && op != 14) throw Unfit("comparison " + std::to_string(op));
                Id x, y;
                if (op == 8) { // The red of the colour inputs, also for alpha
                    x = e.component(colorInput(t.color[0]), 0);
                    y = e.component(colorInput(t.color[1]), 0);
                } else {
                    if (!forAlpha) throw Unfit("comparison of three components");
                    x = get(0);
                    y = get(1);
                }
                const Id c = get(2);
                if (e.is(c, P_Zero)) return asSummand(get(3));
                return e.sum({asSummand(get(3)), e.multiply({e.above(x, y), c})});
            }
            // An input the result does not depend on is not asked for: it may have no value yet.
            const bool noMix = in[2] == (forAlpha ? 7 : 15), sameMix = in[0] == in[1];
            const Id c = noMix || sameMix ? e.constant(P_Zero) : get(2);
            const Id a = e.is(c, P_One) ? e.constant(P_Zero) : get(0);
            const Id m = e.mix(a, e.is(c, P_Zero) ? a : get(1), c);
            const Id d = asSummand(get(3)), half = e.constant(P_Eighth + 4);
            if (scale == 3) { // Halve the terms, since the sum may pass 1
                const Id hd = e.multiply({d, half}), hm = e.multiply({m, half}), quarter = e.constant(P_Eighth + 2);
                const Id whole = bias == 1 ? e.sum({hd, quarter}) : hd;
                const Id r = op ? e.subtract(whole, hm) : e.sum({whole, hm});
                return bias == 2 ? e.subtract(r, quarter) : r;
            }
            // Minus a value, not held at 0, is read by the next step in its low 8 bits: 1 less the value.
            if (op && !clamped && !bias && !scale && e.is(d, P_Zero)) return e.invert(m);
            Id r;
            if (op) r = e.subtract(bias == 1 ? e.sum({d, half}) : bias == 2 ? e.subtract(d, half) : d, m);
            else if (bias == 2) r = e.signedSum(d, m);
            else r = bias == 1 ? e.sum({d, m, half}) : e.sum({d, m});
            return e.scale(r, std::uint8_t(scale));
        };
        const Id c = combine(colorInput, t.color, t.colorOp, t.colorBias, t.colorScale, t.colorClamp, false);
        const Id a = combine(alphaInput, t.alpha, t.alphaOp, t.alphaBias, t.alphaScale, t.alphaClamp, true);
        color[t.colorOut & 3] = c;
        alpha[t.alphaOut & 3] = a;
    }
    // The picture gets the last step's results, whatever register they went to.
    const Stage& last = p.steps.back().stage;
    return {color[last.colorOut & 3], alpha[last.alphaOut & 3]};
}

// ---------------------------------------------------------------------------------------------------------------
// The search
// ---------------------------------------------------------------------------------------------------------------

struct Lanes {
    Id color = kNothing, alpha = kNothing;
    auto operator<=>(const Lanes&) const = default;
};
enum class From : std::uint8_t { Constant, Primary, Unit, PreviousColor, PreviousAlpha, BufferColor, BufferAlpha };
struct Choice {
    Tile tile{};
    std::array<From, 3> from{};
};
struct StagePlan {
    Choice color, alpha;
    std::vector<Id> constants;
    bool keepColor{}, keepAlpha{};
};

// Values that go through the interpolated vertex colour: one with three components, others with one.
struct Primary {
    Id color = kNothing;
    std::array<Id, 4> single{kNothing, kNothing, kNothing, kNothing};
    auto operator<=>(const Primary&) const = default;
};

class Search {
public:
    Search(Expressions& e, bool fogInPrimary, unsigned limit) : e_(e), fogInPrimary_(fogInPrimary), limit_(limit) {}

    // Plans for `count` stages that end with the result in the last one.
    bool find(Lanes result, int count) {
        failed_.clear();
        steps_ = 0;
        plan_.assign(std::size_t(count), {});
        count_ = count;
        return stage(count - 1, result, {}, {}, {});
    }
    const std::vector<StagePlan>& plan() const { return plan_; }
    const Primary& primary() const { return primary_; }
    const Lanes& start() const { return start_; }
    unsigned steps() const { return steps_; }

    // Places four values in one colour: one of three components at most, single ones where they fit.
    bool place(Id color, const std::vector<Id>& singles, std::array<Id, 4>& slot) const {
        slot.fill(kNothing);
        std::vector<Id> rest;
        for (const Id s : singles) {
            bool inside = false;
            if (color != kNothing)
                for (std::uint8_t c = 0; c < 3; ++c) inside |= componentIs(color, c, s);
            if (!inside && std::find(rest.begin(), rest.end(), s) == rest.end()) rest.push_back(s);
        }
        if (rest.size() > (color == kNothing ? 4u : 1u)) return false;
        // The alpha first: it is the usual place of a single value.
        std::size_t next = 3;
        for (const Id s : rest) {
            slot[next] = s;
            next = next == 3 ? 0 : next + 1;
        }
        return true;
    }
    bool componentIs(Id color, std::uint8_t c, Id single) const {
        const Node &v = e_[color], &s = e_[single];
        if (v.kind != s.kind) return false;
        if (v.kind == Kind::Constant) return v.low[c] == s.low[0];
        return v.kind == Kind::Raster && v.low[c] == s.low[0] && v.high[c] == s.high[0] && v.part[c] == s.part[0];
    }

private:
    struct Work { // One stage while its operands are chosen
        StagePlan plan;
        Lanes previous, buffer;
        Primary primary;
    };

    bool stage(int i, Lanes out, Lanes next1, Lanes next2, const Primary& primary) {
        if (i < 0) {
            if (out != Lanes{} || next1 != Lanes{}) return false;
            if (next2.color != kNothing && !e_.isConstant(next2.color)) return false;
            if (next2.alpha != kNothing && !e_.isConstant(next2.alpha)) return false;
            start_ = next2;
            primary_ = primary;
            return true;
        }
        if (++steps_ > limit_) return false;
        const auto key = std::tuple(i, out, next1, next2, primary);
        if (failed_.contains(key)) return false;
        // Each lane either puts its result in the buffer, for the stage after the next, or leaves the buffer alone.
        for (int keep = 0; keep < 4; ++keep) {
            const bool keepColor = !(keep & 1), keepAlpha = !(keep & 2);
            Lanes target = out, carry = next1;
            if (!lane(keepColor, i, out.color, next1.color, next2.color, target.color, carry.color)) continue;
            if (!lane(keepAlpha, i, out.alpha, next1.alpha, next2.alpha, target.alpha, carry.alpha)) continue;
            if (target == Lanes{}) continue;
            Work w;
            w.primary = primary;
            w.plan.keepColor = keepColor && next2.color != kNothing;
            w.plan.keepAlpha = keepAlpha && next2.alpha != kNothing;
            if (operations(i, target, w, [&](const Work& done) {
                    if (!stage(i - 1, done.previous, done.buffer, carry, done.primary)) return false;
                    plan_[std::size_t(i)] = done.plan;
                    return true;
                }))
                return true;
        }
        failed_.insert(key);
        return false;
    }

    static bool lane(bool keep, int i, Id out, Id next1, Id next2, Id& target, Id& carry) {
        if (next2 == kNothing) return keep; // Nothing to keep: one of the two ways is enough
        if (keep) {
            if (i > 3 || (out != kNothing && out != next2)) return false;
            target = next2;
            return true;
        }
        if (next1 != kNothing && next1 != next2) return false;
        carry = next2;
        return true;
    }

    template <class Next> bool operations(int i, Lanes target, const Work& start, Next next) {
        return choose(i, target.color, false, start, [&](const Work& w) { return choose(i, target.alpha, true, w, next); });
    }

    template <class Next> bool choose(int i, Id target, bool alpha, const Work& start, Next next) {
        if (target == kNothing) { // The lane is free: hand the value before on
            Work w = start;
            Choice& c = alpha ? w.plan.alpha : w.plan.color;
            c.tile = {Replace, 1, {kNothing, kNothing, kNothing}, 0};
            return next(w);
        }
        const std::vector<Tile> tiles = e_.tiles(target);
        for (const Tile& t : tiles)
            if (operand(i, t, 0, alpha, start, next)) return true;
        return false;
    }

    template <class Next> bool operand(int i, const Tile& t, unsigned k, bool alpha, const Work& start, Next next) {
        if (steps_ > limit_) return false;
        if (k == t.count) {
            Work w = start;
            Choice& c = alpha ? w.plan.alpha : w.plan.color;
            c.tile = t;
            if (t.count == 3 && i > 0) { // The PICA takes the wrong third value otherwise (console, I-PICA-65 of DuskLight)
                const auto outside = std::count_if(c.from.begin(), c.from.end(), [](From f) { return f == From::Primary || f == From::Unit; });
                if (outside > 2) return false;
            }
            return next(w);
        }
        ++steps_;
        Id id = t.of[k];
        if (e_[id].kind == Kind::Invert) id = e_[id].of[0];
        const Node& n = e_[id];
        const bool vector = n.vector;
        if (vector && alpha) throw Unfit("alpha made from a colour of three components");
        const auto with = [&](From from, auto change) {
            Work w = start;
            (alpha ? w.plan.alpha : w.plan.color).from[k] = from;
            return change(w) && operand(i, t, k + 1, alpha, w, next);
        };
        const auto want = [](Id& place, Id value) {
            if (place != kNothing && place != value) return false;
            place = value;
            return true;
        };
        // A plain copy of a computed value, and a leaf that found no other way in, come from an earlier stage.
        if (n.kind == Kind::Constant && with(From::Constant, [&](Work& w) { return constant(w.plan.constants, id); })) return true;
        if (n.kind == Kind::Texture && with(From::Unit, [](Work&) { return true; })) return true;
        if (n.kind == Kind::Fog && !fogInPrimary_ && with(From::Unit, [](Work&) { return true; })) return true;
        if ((n.kind == Kind::Raster || n.kind == Kind::Constant || (n.kind == Kind::Fog && fogInPrimary_)) &&
            with(From::Primary, [&](Work& w) { return primary(w.primary, id); }))
            return true;
        const Id source = n.kind == Kind::Part ? n.of[0] : id;
        const bool wide = vector || n.kind == Kind::Part;
        if (i > 0) {
            if (!wide && with(From::PreviousAlpha, [&](Work& w) { return want(w.previous.alpha, id); })) return true;
            if (with(From::PreviousColor, [&](Work& w) { return want(w.previous.color, source); })) return true;
            if (i > 1 || n.kind == Kind::Constant) {
                if (!wide && with(From::BufferAlpha, [&](Work& w) { return want(w.buffer.alpha, id); })) return true;
                if (with(From::BufferColor, [&](Work& w) { return want(w.buffer.color, source); })) return true;
            }
        }
        return false;
    }

    bool constant(std::vector<Id>& all, Id id) const {
        if (std::find(all.begin(), all.end(), id) == all.end()) all.push_back(id);
        Id color = kNothing;
        std::vector<Id> singles;
        for (const Id c : all) {
            if (!e_[c].vector) singles.push_back(c);
            else if (color == kNothing) color = c;
            else return false;
        }
        std::array<Id, 4> slot;
        return place(color, singles, slot);
    }

    bool primary(Primary& p, Id id) const {
        if (e_[id].vector) {
            if (p.color != kNothing && p.color != id) return false;
            p.color = id;
        } else if (std::find(p.single.begin(), p.single.end(), id) == p.single.end()) {
            const auto free = std::find(p.single.begin(), p.single.end(), kNothing);
            if (free == p.single.end()) return false;
            *free = id;
            std::sort(p.single.begin(), free + 1);
        }
        std::vector<Id> singles;
        for (const Id s : p.single)
            if (s != kNothing) singles.push_back(s);
        std::array<Id, 4> slot;
        return place(p.color, singles, slot);
    }

    Expressions& e_;
    bool fogInPrimary_;
    unsigned limit_, steps_{};
    int count_{};
    std::set<std::tuple<int, Lanes, Lanes, Lanes, Primary>> failed_;
    std::vector<StagePlan> plan_;
    Primary primary_;
    Lanes start_;
};

// ---------------------------------------------------------------------------------------------------------------
// From a plan to register words
// ---------------------------------------------------------------------------------------------------------------

enum Source : std::uint32_t { S_Primary = 0, S_Texture0 = 3, S_Buffer = 13, S_Constant = 14, S_Previous = 15 };

// The number of a component in an operand: for the colour lane and for the alpha lane.
std::uint32_t operandCode(bool alphaLane, int component, bool inverted) { // component 0-3, or -1 the colour
    static constexpr std::uint32_t color[5]{0, 4, 8, 12, 2}, alpha[5]{0, 2, 4, 6, 0};
    return (alphaLane ? alpha : color)[component + 1] | (inverted ? 1u : 0u);
}

Look write(const Expressions& e, const Search& s, const Program& p, bool fogInPrimary) {
    Look look{};
    std::vector<StagePlan> plan = s.plan();
    look.stageCount = std::uint8_t(plan.size());
    std::fill(std::begin(look.unit), std::end(look.unit), std::uint8_t(U_None));
    std::vector<std::uint8_t> units; // Image pair, or kFogImage
    const auto unitOf = [&](std::uint8_t pair) {
        const auto at = std::find(units.begin(), units.end(), pair);
        if (at != units.end()) return std::uint32_t(at - units.begin());
        if (units.size() == 3) throw Unfit("more than three images");
        units.push_back(pair);
        return std::uint32_t(units.size() - 1);
    };
    for (std::size_t i = 0; i < e.images.size(); ++i) { // In the source's order, so that equal programs have equal units
        const auto used = [&](const StagePlan& t) {
            const auto in = [&](const Choice& c) {
                for (unsigned k = 0; k < c.tile.count; ++k) {
                    if (c.tile.of[k] == kNothing || c.from[k] != From::Unit) continue;
                    Id id = c.tile.of[k];
                    if (e[id].kind == Kind::Invert) id = e[id].of[0];
                    if (e[id].kind == Kind::Texture && e[id].number == i) return true;
                }
                return false;
            };
            return in(t.color) || in(t.alpha);
        };
        if (std::any_of(plan.begin(), plan.end(), used)) unitOf(std::uint8_t(i));
    }

    std::vector<Id> singles;
    for (const Id id : s.primary().single)
        if (id != kNothing) singles.push_back(id);
    std::array<Id, 4> primary;
    if (!s.place(s.primary().color, singles, primary)) throw Unfit("vertex colour");
    for (std::uint8_t c = 0; c < 4; ++c) {
        const bool wide = c < 3 && s.primary().color != kNothing;
        const Id id = wide ? s.primary().color : primary[c];
        look.select[c] = c;
        if (id == kNothing) continue;
        const Node& n = e[id];
        const std::size_t at = wide ? c : 0;
        if (n.kind == Kind::Fog) {
            look.high[c] = P_One;
            look.flags |= LookFogInPrimary;
        } else if (n.kind == Kind::Constant) {
            look.low[c] = look.high[c] = n.low[at];
        } else {
            look.low[c] = n.low[at];
            look.high[c] = n.high[at];
            look.select[c] = n.part[at];
            look.flags |= n.part[at] == 3 ? LookLitAlpha : LookLit;
        }
    }
    const auto component = [&](Id color, const std::array<Id, 4>& slot, Id single) {
        if (color != kNothing)
            for (std::uint8_t c = 0; c < 3; ++c)
                if (s.componentIs(color, c, single)) return int(c);
        for (int c = 3; c >= 0; --c)
            if (slot[std::size_t(c)] == single) return c;
        throw Unfit("a value without a place");
    };

    for (std::size_t i = 0; i < plan.size(); ++i) {
        const StagePlan& t = plan[i];
        LookStage& out = look.stage[i];
        Id wide = kNothing;
        std::vector<Id> single;
        for (const Id c : t.constants) (e[c].vector ? wide = c : (single.push_back(c), c));
        std::array<Id, 4> slot;
        if (!s.place(wide, single, slot)) throw Unfit("stage constant");
        for (std::uint8_t c = 0; c < 4; ++c) {
            if (c < 3 && wide != kNothing) out.constant[c] = e[wide].low[c];
            else if (slot[c] != kNothing) out.constant[c] = e[slot[c]].low[0];
        }
        const auto lane = [&](const Choice& c, bool alpha) {
            const unsigned sourceShift = alpha ? 16 : 0, operandShift = alpha ? 12 : 0;
            out.combiner |= std::uint32_t(c.tile.op) << sourceShift;
            out.scale |= std::uint32_t(c.tile.scale) << sourceShift;
            for (unsigned k = 0; k < c.tile.count; ++k) {
                Id id = c.tile.of[k];
                std::uint32_t source = 0, operand = 0;
                if (id == kNothing) source = i ? S_Previous : S_Constant;
                else {
                    bool inverted = false;
                    if (e[id].kind == Kind::Invert) {
                        inverted = true;
                        id = e[id].of[0];
                    }
                    const Node& n = e[id];
                    int part = -1;
                    switch (c.from[k]) {
                    case From::Constant:
                        source = S_Constant;
                        if (!n.vector) part = component(wide, slot, id);
                        break;
                    case From::Primary:
                        source = S_Primary;
                        if (!n.vector) part = component(s.primary().color, primary, id);
                        break;
                    case From::Unit:
                        source = S_Texture0 + unitOf(n.kind == Kind::Fog ? kFogImage : n.number);
                        if (n.kind == Kind::Fog) part = 3;
                        else if (!n.vector) part = n.part[0];
                        break;
                    case From::PreviousColor: case From::BufferColor:
                        source = c.from[k] == From::PreviousColor ? S_Previous : S_Buffer;
                        if (n.kind == Kind::Part) part = n.number;
                        else if (!n.vector) part = 0;
                        break;
                    case From::PreviousAlpha: source = S_Previous; part = 3; break;
                    case From::BufferAlpha: source = S_Buffer; part = 3; break;
                    }
                    operand = operandCode(alpha, part, inverted);
                }
                out.source |= source << (sourceShift + 4 * k);
                out.operand |= operand << (operandShift + 4 * k);
            }
        };
        lane(t.color, false);
        lane(t.alpha, true);
        if (t.keepColor) look.bufferUpdate |= std::uint8_t(1u << i);
        if (t.keepAlpha) look.bufferUpdate |= std::uint8_t(16u << i);
    }
    for (std::size_t c = 0; c < 3; ++c)
        if (s.start().color != kNothing) look.bufferColor[c] = e[s.start().color].low[e[s.start().color].vector ? c : 0];
    if (s.start().alpha != kNothing) look.bufferColor[3] = e[s.start().alpha].low[0];

    for (std::size_t u = units.size(); u < 3; ++u) look.coordinate[u] = {Generator::None, 0xFF, 0, 0xFF};
    for (std::size_t u = 0; u < units.size(); ++u) {
        if (units[u] == kFogImage) {
            look.unit[u] = U_FogRamp;
            look.coordinate[u] = {Generator::Fog, 0xFF, 0, 0xFF};
        } else {
            look.unit[u] = std::uint8_t(U_Material + e.images[units[u]].first);
            look.coordinate[u].source = e.images[units[u]].second;
            look.coordinate[u].matrix = 0xFF;
        }
    }
    look.derivedCount = std::uint8_t(e.derived.size());
    std::copy(e.derived.begin(), e.derived.end(), look.derived);
    if (std::any_of(p.steps.begin(), p.steps.end(), [](const auto& t) { return t.warped; })) look.flags |= LookWarp;
    (void)fogInPrimary;
    return look;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------

std::string Program::key() const {
    std::string k;
    const auto put = [&](unsigned v) { k.push_back(char(v)); };
    put(fixedColor);
    put(fixedAlpha);
    put(alphaMatters);
    put(fogged);
    for (const Merge& m : merges) put(m.color), put(m.alpha);
    for (const Step& s : steps) {
        const Stage& t = s.stage;
        for (const auto v : t.color) put(v);
        for (const auto v : t.alpha) put(v);
        for (const auto v : {t.colorOp, t.colorBias, t.colorScale, t.colorClamp, t.colorOut, t.alphaOp, t.alphaBias, t.alphaScale, t.alphaClamp, t.alphaOut}) put(v);
        for (const auto v : {s.map, s.coordinate, std::uint8_t(s.raster), s.konstColor, s.konstAlpha, std::uint8_t(s.warped)}) put(v);
        for (const auto v : s.texture) put(v);
        for (const auto v : s.rasterPart) put(v);
    }
    return k;
}

namespace {

void mergeImages(Program& p) {
    using Pair = std::pair<std::uint8_t, std::uint8_t>;
    struct Reads { bool color{}, alpha{}; };
    std::map<Pair, Reads> read;
    for (const Program::Step& s : p.steps) {
        if (s.map == 0xFF) continue;
        Reads& r = read[{s.map, s.coordinate}];
        for (const auto c : s.stage.color) r.color |= c == 8, r.alpha |= c == 9;
        for (const auto a : s.stage.alpha) r.alpha |= a == 4;
        // Read through a swap of its components, an image is no plain colour and alpha.
        if (s.texture != std::array<std::uint8_t, 4>{0, 1, 2, 3}) r = {true, true};
    }
    if (read.size() < 4) return;
    std::set<std::uint8_t> taken;
    for (const auto& [a, ra] : read)
        for (const auto& [b, rb] : read) {
            if (a.second != b.second || a.first == b.first || !ra.color || ra.alpha || rb.color || !rb.alpha) continue;
            if (taken.contains(a.first) || taken.contains(b.first)) continue;
            const auto others = [&](std::uint8_t map) { return std::count_if(read.begin(), read.end(), [&](const auto& e) { return e.first.first == map; }); };
            if (others(a.first) != 1 || others(b.first) != 1) continue; // Read at a second coordinate too
            taken.insert(a.first);
            taken.insert(b.first);
            p.merges.push_back({a.first, b.first});
            for (Program::Step& s : p.steps)
                if (s.map == b.first) s.map = a.first;
        }
}

} // namespace

Program programOf(const Material& m) {
    Program p;
    for (std::size_t i = 0; i < m.stages.size(); ++i) {
        Program::Step s;
        s.stage = m.stages[i];
        const Order& o = m.orders[i];
        const auto reads = [&](std::initializer_list<int> color, int alpha) {
            for (const auto c : s.stage.color)
                if (std::find(color.begin(), color.end(), int(c)) != color.end()) return true;
            return std::find(s.stage.alpha.begin(), s.stage.alpha.end(), std::uint8_t(alpha)) != s.stage.alpha.end();
        };
        if (reads({8, 9}, 4) && o.map < 8) {
            s.map = o.map;
            s.coordinate = o.coordinate;
            s.texture = m.swapTable[m.swaps[i].texture & 3];
            if (m.indirect.enabled && m.indirect.stages) s.warped = m.indirect.use[i].matrix != 0;
        }
        if (reads({10, 11}, 5) && o.channel == 4) {
            s.raster = true;
            s.rasterPart = m.swapTable[m.swaps[i].raster & 3];
        }
        if (reads({14}, 6)) {
            s.konstColor = m.konstColor[i];
            s.konstAlpha = m.konstAlpha[i];
        }
        p.steps.push_back(s);
    }
    const auto fixed = [](const Channel& c) { return !c.lit && c.materialSource == 0; };
    p.fixedColor = fixed(m.channel[0]);
    p.fixedAlpha = fixed(m.channel[1]);
    const auto passes = [](std::uint8_t compare) { return compare == 7; };
    const AlphaTest& t = m.alphaTest;
    const bool tested = !(passes(t.compare0) && passes(t.compare1)) && !(t.op == 1 && (passes(t.compare0) || passes(t.compare1)));
    const auto usesAlpha = [](std::uint8_t factor) { return factor == 4 || factor == 5; };
    const bool blended = m.blend.mode == 1 && (usesAlpha(m.blend.source) || usesAlpha(m.blend.destination));
    p.alphaMatters = tested || blended;
    p.fogged = m.fog.type != 0;
    mergeImages(p);
    return p;
}

Program withoutLastStage(const Program& p) {
    Program q = p;
    if (q.steps.size() > 1) q.steps.pop_back();
    return q;
}

bool compares(const Program& p) {
    return std::any_of(p.steps.begin(), p.steps.end(), [](const auto& s) { return s.stage.colorOp > 1 || s.stage.alphaOp > 1; });
}

CompiledLook compileLook(const Program& p) {
    CompiledLook out;
    const auto attempt = [&](bool fog, bool alpha, const FlatImages& flat = {}) -> bool {
        try {
            Expressions e;
            const Result r = read(e, p, flat);
            if (e[r.alpha].vector) throw Unfit("alpha of three components");
            for (const bool fogInPrimary : {false, true}) {
                if (!fog && fogInPrimary) break;
                const std::size_t images = e.imagesIn({r.color, alpha ? r.alpha : kNothing}).size();
                if (images > 3) throw Unfit("more than three images");
                if (fog && !fogInPrimary && images > 2) continue;
                Id color = r.color;
                if (fog) color = e.mix(color, e.constant(P_Fog, P_Fog + 1, P_Fog + 2), e.fog());
                Search s(e, fogInPrimary, 400000);
                for (int count = 1; count <= 6; ++count) {
                    const bool found = s.find({color, alpha ? r.alpha : kNothing}, count);
                    out.effort += s.steps();
                    if (!found) continue;
                    out.look = write(e, s, p, fogInPrimary);
                    if (!fog && p.fogged) out.look.flags |= LookFogless;
                    if (!alpha) out.look.flags |= LookAlphaDropped;
                    return true;
                }
            }
            out.problem = "no plan of six stages";
        } catch (const Unfit& u) {
            out.problem = u.what();
        }
        return false;
    };
    if (attempt(p.fogged, true) || (!p.alphaMatters && attempt(p.fogged, false)) || (p.fogged && attempt(false, true))) {
        out.problem.clear();
        if ((out.look.flags & LookFogless) && p.fogged) out.problem = "fog left out";
        return out;
    }
    // No plan. Leave the image out that changes the picture least, or two.
    const std::string problem = out.problem;
    const auto images = imagesOf(p);
    CompiledLook best;
    double least = 1e9;
    const auto consider = [&](const FlatImages& flat) {
        out.look = {};
        if (!attempt(p.fogged, true, flat) && !attempt(false, true, flat)) return;
        const double error = lookError(p, out.look, 300);
        if (error < least) {
            least = error;
            best = out;
        }
    };
    static constexpr std::uint8_t levels[]{P_Eighth + 2, P_Eighth + 4, P_One};
    for (const auto& a : images)
        for (const auto x : levels) consider({{a, x}});
    if (!best.look.stageCount)
        for (const auto& a : images)
            for (const auto& b : images)
                if (a < b)
                    for (const auto x : levels)
                        for (const auto y : levels) consider({{a, x}, {b, y}});
    best.effort = out.effort;
    best.look.flags |= LookApproximate;
    best.problem = problem + (best.look.stageCount ? ", drawn without an image" : "");
    return best;
}

} // namespace ww::convert
