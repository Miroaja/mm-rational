#include "rational.hpp"
#include <cstdio>
#include <random>
using q64 = mm::rational<std::int64_t>;
template <q64 R> struct as_template_argument { static constexpr q64 value = R; };
static_assert(as_template_argument<q64(6, -8)>::value == q64(-3, 4));
static_assert(q64(0, 5).denominator == 1);
static_assert(q64(1, 2) + q64(1, 3) == q64(5, 6) && q64(1, 2) < q64(2, 3));
static_assert(static_cast<double>(q64(1, 10)) == 0.1 && static_cast<float>(q64(1, 3)) == 1.0f / 3.0f);
static_assert(q64(0.375) == q64(3, 8) && q64(-0.1f) == q64(-13421773, 134217728));
static_assert(q64(INT64_MAX, 3) > q64(INT64_MAX - 1, 3));
int main() {
  std::mt19937_64 random(7);
  for (int i = 0; i < 20000; ++i) {
    const std::int64_t a = static_cast<std::int64_t>(random() >> (1 + random() % 62)) * (i % 2 ? 1 : -1);
    const std::int64_t b = static_cast<std::int64_t>(random() >> (1 + random() % 62)) + 1;
    std::printf("%lld %lld %a\n", static_cast<long long>(a), static_cast<long long>(b), static_cast<double>(q64(a, b)));
  }
}
