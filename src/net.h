#pragma once
#include "model.h"

// Starts the network task (Wi-Fi, web portal, Spotify polling & commands) on core 0.
void net_start();
// Least free stack the network task has had so far, in bytes (for tuning).
uint32_t net_stack_min_free();

// The configuration web page. While off, the page is only served for setup
// (setup hotspot, or Spotify not linked yet). Safe to call from the UI task.
void net_set_web_enabled(bool enabled);
bool net_web_enabled();

// Called by the web portal (same task) after a successful Spotify login.
void net_on_linked();
// Called by the web portal to request a restart after the response was sent.
void net_restart_soon();
