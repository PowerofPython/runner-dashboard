#pragma once

namespace ota {
// Checks the latest GitHub release; if it is newer than this firmware, installs it
// and reboots. Otherwise returns; true means it drew on the screen (a failed install),
// so the caller should redraw.
bool checkAndUpdate();
}  // namespace ota
