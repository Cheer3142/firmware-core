/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef ONE_GEN10_TREND_H
#define ONE_GEN10_TREND_H

#include <cstdint>

// One plot span of one reading: kPoints buckets, each the mean of the samples
// added while it was open. The caller closes a bucket every span / kPoints
// seconds, so every span holds the same number of points. Held in RAM only.
class Trend {
public:
  static constexpr int kPoints = 180;

  // Adds a sample to the open bucket.
  void add(float value);

  // Closes the open bucket: stores its mean, or a gap if it had no samples.
  void close_bucket();

  // Number of stored points, at most kPoints.
  int size() const { return count_; }

  // Point i, 0 = oldest. False for a gap.
  bool at(int i, float &value) const;

  // Lowest and highest stored point. False when every point is a gap.
  bool range(float &lo, float &hi) const;

private:
  float values_[kPoints] = {};
  bool valid_[kPoints] = {};
  int head_ = 0; // slot the next point goes to
  int count_ = 0;
  double sum_ = 0;
  uint32_t samples_ = 0;
};

// Axis limits for a plot: lo rounded down and hi rounded up to a multiple of
// step, at least one step apart.
void trend_axis(float lo, float hi, float step, float &axis_lo, float &axis_hi);

#endif // ONE_GEN10_TREND_H
