#pragma once
#include <stdint.h>
#include <time.h>

// The optional goal: an amount of miles or feet climbed per calendar week, month or year.
// Values are stored in flash and used on the settings page, so don't renumber them.
enum class GoalPeriod : uint8_t { None = 0, Week = 1, Month = 2, Year = 3 };
enum class GoalUnit : uint8_t { Miles = 0, Feet = 1 };

struct Goal {
  GoalPeriod period = GoalPeriod::None;
  GoalUnit unit = GoalUnit::Miles;
  int amount = 0;

  bool active() const { return period != GoalPeriod::None && amount > 0; }
  bool operator==(const Goal& o) const {
    return period == o.period && unit == o.unit && amount == o.amount;
  }
};

namespace goal {
static const int MAX_MILES = 20000;
static const int MAX_FEET = 3000000;

// Checks numbers from flash or the settings page; false (and no goal) if out of range.
bool make(int period, int unit, long amount, Goal& out);
// Local midnight at the start of now's week (Monday, like Strava), month or year.
time_t periodStart(GoalPeriod p, struct tm now);
}  // namespace goal
