#pragma once

namespace ota {
// Checks the latest GitHub release; if it is newer than this firmware, installs it
// and reboots. Otherwise returns; true means it drew on the screen (a failed install),
// so the caller should redraw.
bool checkAndUpdate();

// Rollback safety net for over-the-air updates. A freshly installed image starts out
// "pending verify": call markHealthy() once it has proven it works (reached Strava or the
// update server). If that hasn't happened within ROLLBACK_DEADLINE_MIN, or the image
// crashes and reboots first, the bootloader goes back to the previous firmware.
void beginHealthCheck();
void markHealthy();
void checkHealthDeadline();  // call from loop()
}  // namespace ota
