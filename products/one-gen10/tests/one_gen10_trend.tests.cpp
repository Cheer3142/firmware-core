/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include "trend.h"

TEST_CASE("A bucket stores the mean of its samples") {
  Trend t;
  t.add(10);
  t.add(20);
  t.close_bucket();
  float v = 0;
  REQUIRE(t.size() == 1);
  REQUIRE(t.at(0, v));
  REQUIRE(v == 15.0f);
}

TEST_CASE("A bucket without samples is a gap") {
  Trend t;
  t.close_bucket();
  t.add(5);
  t.close_bucket();
  float v = 0;
  REQUIRE(t.size() == 2);
  REQUIRE_FALSE(t.at(0, v));
  REQUIRE(t.at(1, v));
  REQUIRE(v == 5.0f);
}

TEST_CASE("Only the last kPoints buckets are kept, oldest first") {
  Trend t;
  for (int i = 0; i < Trend::kPoints + 10; ++i) {
    t.add(static_cast<float>(i));
    t.close_bucket();
  }
  float v = 0;
  REQUIRE(t.size() == Trend::kPoints);
  REQUIRE(t.at(0, v));
  REQUIRE(v == 10.0f);
  REQUIRE(t.at(Trend::kPoints - 1, v));
  REQUIRE(v == static_cast<float>(Trend::kPoints + 9));
  REQUIRE_FALSE(t.at(Trend::kPoints, v));
}

TEST_CASE("Range skips gaps and fails when there is no data") {
  Trend t;
  float lo = 0, hi = 0;
  REQUIRE_FALSE(t.range(lo, hi));
  t.close_bucket();
  REQUIRE_FALSE(t.range(lo, hi));
  t.add(30);
  t.close_bucket();
  t.close_bucket();
  t.add(-5);
  t.close_bucket();
  REQUIRE(t.range(lo, hi));
  REQUIRE(lo == -5.0f);
  REQUIRE(hi == 30.0f);
}

TEST_CASE("Axis limits round outwards to the step, at least one step apart") {
  float lo = 0, hi = 0;
  trend_axis(612, 1180, 100, lo, hi);
  REQUIRE(lo == 600.0f);
  REQUIRE(hi == 1200.0f);
  trend_axis(700, 700, 100, lo, hi);
  REQUIRE(lo == 700.0f);
  REQUIRE(hi == 800.0f);
  trend_axis(23.4f, 24.1f, 1, lo, hi);
  REQUIRE(lo == 23.0f);
  REQUIRE(hi == 25.0f);
}
