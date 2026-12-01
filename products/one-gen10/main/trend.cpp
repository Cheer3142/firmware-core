/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "trend.h"

#include <cmath>

void Trend::add(float value) {
  sum_ += value;
  ++samples_;
}

void Trend::close_bucket() {
  valid_[head_] = samples_ > 0;
  values_[head_] = samples_ > 0 ? static_cast<float>(sum_ / samples_) : 0.0f;
  head_ = (head_ + 1) % kPoints;
  if (count_ < kPoints) {
    ++count_;
  }
  sum_ = 0;
  samples_ = 0;
}

bool Trend::at(int i, float &value) const {
  if (i < 0 || i >= count_) {
    return false;
  }
  const int slot = (head_ - count_ + i + kPoints) % kPoints;
  value = values_[slot];
  return valid_[slot];
}

bool Trend::range(float &lo, float &hi) const {
  bool any = false;
  for (int i = 0; i < count_; ++i) {
    float v;
    if (!at(i, v)) {
      continue;
    }
    if (!any || v < lo) {
      lo = v;
    }
    if (!any || v > hi) {
      hi = v;
    }
    any = true;
  }
  return any;
}

void trend_axis(float lo, float hi, float step, float &axis_lo, float &axis_hi) {
  axis_lo = std::floor(lo / step) * step;
  axis_hi = std::ceil(hi / step) * step;
  if (axis_hi - axis_lo < step) {
    axis_hi = axis_lo + step;
  }
}
