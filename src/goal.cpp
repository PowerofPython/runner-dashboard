#include "goal.h"

bool goal::make(int period, int unit, long amount, Goal& out) {
  out = Goal();
  if (period == 0) return true;  // no goal
  if (period < 0 || period > 3 || unit < 0 || unit > 1) return false;
  if (amount < 1 || amount > (unit == 1 ? MAX_FEET : MAX_MILES)) return false;
  out.period = (GoalPeriod)period;
  out.unit = (GoalUnit)unit;
  out.amount = (int)amount;
  return true;
}

time_t goal::periodStart(GoalPeriod p, struct tm now) {
  if (p == GoalPeriod::Week) now.tm_mday -= (now.tm_wday + 6) % 7;  // back to Monday
  if (p == GoalPeriod::Month || p == GoalPeriod::Year) now.tm_mday = 1;
  if (p == GoalPeriod::Year) now.tm_mon = 0;
  now.tm_hour = now.tm_min = now.tm_sec = 0;
  now.tm_isdst = -1;  // the clocks may have changed since then
  return mktime(&now);
}
