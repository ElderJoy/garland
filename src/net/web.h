// HTTP server (port 80): the page, /api/*, captive-portal redirects, firmware upload at /update.
// WebSocket server (port 81): live state to every open page, commands from it. See docs/04_api.md.
#pragma once

namespace web {
void begin();
void loop();
}  // namespace web
