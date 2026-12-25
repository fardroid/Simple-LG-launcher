// A small HTTP server for the page a phone opens (Settings → Home screen → Set up from a phone). Plain HTTP on the home network: a TV
// has no certificate a browser would trust. It answers private addresses only, and only when it is asked for by its address in
// numbers, so a web site cannot reach it through a name of its own that leads here (DNS rebinding) nor post to it.
#pragma once

#include <functional>
#include <map>
#include <string>

struct WebRequest {
	std::string method, path;                       // "GET", "/api/state"
	std::map<std::string, std::string> query;       // decoded
	std::map<std::string, std::string> headers;     // names in small letters
	std::string body;
};

struct WebResponse {
	int status = 200;
	std::string type = "application/json", body;
	bool keep = false;                              // the browser may keep it (its address changes with it)
};

using WebHandler = std::function<WebResponse(const WebRequest &)>;

/** Listens on the first free port of `port` … port + 9, on threads of its own, for as long as the launcher runs. `handler` is called
 *  on those threads. Returns the port, or 0 when none could be had. */
int web_server_start (int port, WebHandler handler);
/** The TV's address in the home network ("192.168.1.20"); empty when it is in none. */
std::string local_address ();

// --- for the tests
/** The request in `raw` (its head, and the body after it); false when it is not one. */
bool parse_request (const std::string &head, WebRequest &out);
/** May this be answered? Host an address in numbers, and Origin (when there is one) the same page. */
bool same_site (const WebRequest &r);
bool private_address (unsigned long host_order);
