#pragma once

/* Start the PS5 auto-updater.  It checks for a newer signed GitHub release once
 * at startup, in a detached thread, and installs it for the next start. */
void ps5_update_start(void);
