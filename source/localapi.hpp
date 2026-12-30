#pragma once

// Local API exposed by the console on the local network (v1.1.0).
//
// A small HTTP server listens on the console port (local_api_port, 8765 by
// default) and lets another device on the same Wi-Fi read the console state
// and start the Play sequence:
//   GET  /            -> short help and endpoint list
//   GET  /api/status  -> JSON snapshot (version, active profile, game server
//                        state, shop balance and catalog, launch state)
//   POST /api/launch  -> start the one-button Play sequence on the console
// When the Local API is off (Settings > Local API), every request answers
// HTTP 403 with a JSON message that says how to turn it on. The server never
// blocks the UI: it runs on its own thread and the launch request is posted
// to the UI thread.

#include <functional>
#include <string>

namespace alkuone::localapi {

// Start the listener once (port is fixed for the run). Safe to call again.
void start(int port);
// Turn the API on or off: off answers HTTP 403 to every request.
void setEnabled(bool enabled);

// Latest state JSON returned by GET /api/status (written by the UI thread).
void setStateJson(const std::string& json);

// Handler for POST /api/launch: returns the JSON response body (called on the
// server thread; it must post UI work with aurore::sync).
void setLaunchHandler(std::function<std::string()> handler);

} // namespace alkuone::localapi
