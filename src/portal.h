#pragma once

// Small web UI used for first-time setup (Wi-Fi + Spotify app) and for linking
// the Spotify account. Runs inside the network task.
void portal_begin(bool ap_mode);
void portal_loop();
