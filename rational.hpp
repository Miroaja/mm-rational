#pragma once
#include <algorithm>
#include <bit>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstdint>
#include <format>
#include <limits>
#include <ostream>
#include <type_traits>

namespace mm {

// The integer types a rational can be built on: the built-in integers, and
// any type with the same arithmetic, such as an unbounded integer.
template <class T>
concept integer_like = std::regular<T> && std::totally_ordered<T> &&
                       std::constructible_from<T, int> && requires(T a, T b) {
                         { a + b } -> std::convertible_to<T>;
                         { a - b } -> std::convertible_to<T>;
                         { a * b } -> std::convertible_to<T>;
                         { a / b } -> std::convertible_to<T>;
                         { a % b } -> std::convertible_to<T>;
                         { -a } -> std::convertible_to<T>;
                       };

template <integer_like T> class rational;

namespace _private {
template <integer_like T> constexpr T absolute(const T &value) {
  return value < T(0) ? -value : value;
}

// gcd(a, b) >= 0, with gcd(0, b) = |b|.
template <integer_like T> constexpr T gcd(T a, T b) {
  if constexpr (std::integral<T>) {
    using U = std::make_unsigned_t<T>;
    U u = static_cast<U>(absolute(a));
    U v = static_cast<U>(absolute(b));
    if (u == 0 || v == 0) {
      return static_cast<T>(u | v);
    }
    const int shift = std::countr_zero(static_cast<U>(u | v));
    u >>= std::countr_zero(u);
    while (v != 0) {
      v >>= std::countr_zero(v);
      if (u > v) {
        std::swap(u, v);
      }
      v -= u;
    }
    return static_cast<T>(u << shift);
  } else {
    a = absolute(a);
    b = absolute(b);
    while (b != T(0)) {
      T rest = a % b;
      a = std::move(b);
      b = std::move(rest);
    }
    return a;
  }
}

// A type wide enough to hold the product of two values of T, for exact
// comparison. T itself, when T is unbounded.
template <class T> struct product_type {
  using type = T;
};
template <std::integral T>
  requires(sizeof(T) <= 4)
struct product_type<T> {
  using type = std::int64_t;
};
template <std::integral T>
  requires(sizeof(T) == 8)
struct product_type<T> {
  __extension__ using type = __int128;
};

// The value of type F nearest to a / b (a, b > 0), ties to even: exact long
// division, one bit at a time, with no step that can overflow.
template <std::floating_point F, std::unsigned_integral U>
constexpr F nearest_quotient(U a, U b) {
  constexpr int precision = std::numeric_limits<F>::digits;
  constexpr int lowest_exponent = std::numeric_limits<F>::min_exponent - 1;
  // e = floor(log2(a / b)): b * 2^e <= a < b * 2^(e + 1)
  int e = static_cast<int>(std::bit_width(a)) - static_cast<int>(std::bit_width(b));
  if (e >= 0 ? (b << e) > a : b > (a << -e)) {
    --e;
  }
  if (e > std::numeric_limits<F>::max_exponent) {
    return std::numeric_limits<F>::infinity();
  }
  // The last bit kept: precision bits from e, or the subnormal limit.
  const int last = std::max(e - (precision - 1), lowest_exponent - (precision - 1));
  U rest = a;
  std::uint64_t significand = 0;
  bool round_bit = false;
  for (int position = std::max(e, -1); position >= last - 1; --position) {
    bool bit = false;
    if (position >= 0) {
      const U step = b << position; // at most a: cannot overflow
      bit = rest >= step;
      rest = bit ? rest - step : rest;
    } else {
      rest <<= 1; // rest < b, and b is below half the range of U
      bit = rest >= b;
      rest = bit ? rest - b : rest;
    }
    if (position >= last) {
      significand = (significand << 1) | (bit ? 1u : 0u);
    } else {
      round_bit = bit;
    }
  }
  if (round_bit && (rest != 0 || (significand & 1u) != 0)) {
    ++significand;
  }
  F scale = 1; // 2^last, exact: last is never below the smallest subnormal
  for (int position = 0; position < last; ++position) {
    scale *= 2;
  }
  for (int position = 0; position > last; --position) {
    scale /= 2;
  }
  return static_cast<F>(significand) * scale; // exact, or overflow to infinity
}
} // namespace _private

template <integer_like T> class rational {
public:
  struct no_reduce_t {};
  static constexpr no_reduce_t no_reduce{};

  // Always reduced: numerator / denominator with denominator > 0 and no
  // common factor. Zero is 0 / 1. Public, so a rational can be a template
  // argument.
  T numerator = T(0);
  T denominator = T(1);

  constexpr rational() = default;
  constexpr rational(T value) : numerator(std::move(value)) {}
  constexpr rational(T num, T den) : numerator(std::move(num)), denominator(std::move(den)) {
    assert(denominator != T(0));
    reduce();
  }
  // The caller guarantees that num / den is already reduced, with den > 0.
  constexpr rational(T num, T den, no_reduce_t)
      : numerator(std::move(num)), denominator(std::move(den)) {}

  // The exact value of a finite float. The value must fit T.
  template <std::floating_point F>
    requires std::integral<T>
  constexpr rational(F value) {
    using bits_t = std::conditional_t<sizeof(F) == 4, std::uint32_t, std::uint64_t>;
    constexpr int stored_bits = std::numeric_limits<F>::digits - 1;
    constexpr int exponent_bits = static_cast<int>(sizeof(F)) * 8 - 1 - stored_bits;
    constexpr int bias = std::numeric_limits<F>::max_exponent - 1;
    const bits_t bits = std::bit_cast<bits_t>(value);
    const bool negative = (bits >> (sizeof(F) * 8 - 1)) != 0;
    const int stored_exponent =
        static_cast<int>((bits >> stored_bits) & ((bits_t(1) << exponent_bits) - 1));
    assert(stored_exponent != (1 << exponent_bits) - 1); // not infinite or NaN
    bits_t significand = bits & ((bits_t(1) << stored_bits) - 1);
    int exponent = 1 - bias - stored_bits; // subnormal
    if (stored_exponent != 0) {
      significand |= bits_t(1) << stored_bits;
      exponent = stored_exponent - bias - stored_bits;
    }
    if (significand == 0) {
      return;
    }
    const int zeros = std::countr_zero(significand); // keep the fraction reduced
    significand >>= zeros;
    exponent += zeros;
    numerator = static_cast<T>(significand);
    for (; exponent > 0; --exponent) {
      numerator *= T(2);
    }
    for (; exponent < 0; ++exponent) {
      denominator *= T(2);
    }
    numerator = negative ? -numerator : numerator;
  }

  constexpr rational &reduce() {
    using _private::gcd; // or a faster gcd for T, found by argument-dependent lookup
    const T common = gcd(numerator, denominator);
    if (common != T(1)) { // the usual case: nothing to divide
      numerator /= common;
      denominator /= common;
    }
    if (denominator < T(0)) {
      numerator = -numerator;
      denominator = -denominator;
    }
    return *this;
  }
  constexpr bool is_reduced() const {
    return denominator > T(0) && _private::gcd(numerator, denominator) == T(1);
  }

  constexpr rational operator+(const rational &other) const {
    if (denominator == other.denominator) {
      return {numerator + other.numerator, denominator};
    }
    return {numerator * other.denominator + other.numerator * denominator,
            denominator * other.denominator};
  }
  constexpr rational operator-(const rational &other) const { return *this + (-other); }
  constexpr rational operator*(const rational &other) const {
    return {numerator * other.numerator, denominator * other.denominator};
  }
  constexpr rational operator/(const rational &other) const {
    assert(other.numerator != T(0));
    return {numerator * other.denominator, denominator * other.numerator};
  }
  constexpr rational &operator+=(const rational &other) { return *this = *this + other; }
  constexpr rational &operator-=(const rational &other) { return *this = *this - other; }
  constexpr rational &operator*=(const rational &other) { return *this = *this * other; }
  constexpr rational &operator/=(const rational &other) { return *this = *this / other; }
  constexpr rational operator-() const { return {-numerator, denominator, no_reduce}; }
  constexpr rational operator+() const { return *this; }
  constexpr rational &operator++() { return *this += rational(T(1)); }
  constexpr rational operator++(int) {
    rational old = *this;
    ++*this;
    return old;
  }
  constexpr rational &operator--() { return *this -= rational(T(1)); }
  constexpr rational operator--(int) {
    rational old = *this;
    --*this;
    return old;
  }

  // Exact: the products are formed in a type wide enough to hold them.
  constexpr std::strong_ordering operator<=>(const rational &other) const {
    using P = typename _private::product_type<T>::type;
    return P(numerator) * P(other.denominator) <=> P(other.numerator) * P(denominator);
  }
  constexpr bool operator==(const rational &other) const {
    return numerator == other.numerator && denominator == other.denominator;
  }

  // Truncation toward zero, like integer division.
  constexpr explicit operator T() const { return numerator / denominator; }

  // The nearest value of F, ties to even: correctly rounded, unlike dividing
  // two converted values, which can round twice.
  template <std::floating_point F>
    requires std::integral<T>
  constexpr explicit operator F() const {
    using U = std::make_unsigned_t<T>;
    if (numerator == T(0)) {
      return F(0);
    }
    const U magnitude = numerator < T(0) ? U(0) - static_cast<U>(numerator) : static_cast<U>(numerator);
    const F value = _private::nearest_quotient<F>(magnitude, static_cast<U>(denominator));
    return numerator < T(0) ? -value : value;
  }
};

template <integer_like T> constexpr T gcd(const rational<T> &f) {
  return _private::gcd(f.numerator, f.denominator);
}

template <integer_like T> std::ostream &operator<<(std::ostream &os, const rational<T> &f) {
  return os << f.numerator << '/' << f.denominator;
}

} // namespace mm

template <mm::integer_like T> struct std::formatter<mm::rational<T>> {
  constexpr auto parse(std::format_parse_context &ctx) { return ctx.begin(); }
  template <class FormatContext> auto format(const mm::rational<T> &f, FormatContext &ctx) const {
    return std::format_to(ctx.out(), "{}/{}", f.numerator, f.denominator);
  }
};
