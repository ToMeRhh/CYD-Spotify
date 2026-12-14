#pragma once

// Small web UI used for first-time setup (Wi-Fi + Spotify app) and for linking
// the Spotify account. Runs inside the network task.
void portal_begin(bool ap_mode);
void portal_loop();

// Shared helpers for the other portal pages.
#include <Arduino.h>
class WebServer;
String portal_page(const String& body);
String portal_page_head();        // for pages streamed in pieces
const char* portal_page_foot();
String portal_esc(const String& s);
void portal_display_routes(WebServer& server);  // /display, photo upload & management
