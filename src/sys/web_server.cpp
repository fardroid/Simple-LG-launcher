#include "sys/web_server.h"

#include "core/log.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <thread>

namespace {

const size_t MAX_HEAD = 16 << 10, MAX_BODY = 12 << 20;
const int MAX_CONNECTIONS = 12;
const double HEAD_MS = 10000, BODY_MS = 90000;
std::atomic<int> connections{0};

double now () {
	using namespace std::chrono;
	return (double)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int hex (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

std::string decode (const std::string &s) {
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '+') out += ' ';
		else if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { out += (char)(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; }
		else out += s[i];
	}
	return out;
}

/** More of the request; false when it ended, failed or took too long. */
bool receive (int fd, std::string &into, double until) {
	double left = until - now();
	if (left <= 0) return false;
	pollfd p{fd, POLLIN, 0};
	if (poll(&p, 1, (int)left) <= 0) return false;
	char buf[16384];
	ssize_t n = recv(fd, buf, sizeof buf, 0);
	if (n <= 0) return false;
	into.append(buf, (size_t)n);
	return true;
}

bool send_all (int fd, const std::string &data) {
	size_t at = 0;
	double until = now() + BODY_MS;
	while (at < data.size()) {
		pollfd p{fd, POLLOUT, 0};
		if (now() > until || poll(&p, 1, 10000) <= 0) return false;
		ssize_t n = send(fd, data.data() + at, data.size() - at, 0);
		if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
		if (n <= 0) return false;
		at += (size_t)n;
	}
	return true;
}

const char *reason (int status) {
	switch (status) {
		case 200: return "OK";
		case 204: return "No Content";
		case 400: return "Bad Request";
		case 403: return "Forbidden";
		case 404: return "Not Found";
		case 413: return "Payload Too Large";
		default: return "Error";
	}
}

void answer (int fd, const WebResponse &r) {
	std::string head = "HTTP/1.1 " + std::to_string(r.status) + " " + reason(r.status) + "\r\nContent-Type: " + r.type +
		"\r\nContent-Length: " + std::to_string(r.body.size()) + "\r\nCache-Control: " + (r.keep ? "private, max-age=86400" : "no-store") +
		"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n\r\n";
	send_all(fd, head + r.body);
}

void serve (int fd, const WebHandler &handler) {
	std::string data;
	double until = now() + HEAD_MS;
	size_t end;
	while ((end = data.find("\r\n\r\n")) == std::string::npos) if (data.size() > MAX_HEAD || !receive(fd, data, until)) return;
	WebRequest r;
	if (!parse_request(data.substr(0, end), r)) { answer(fd, {400, "text/plain", "", false}); return; }
	if (!same_site(r)) { answer(fd, {403, "text/plain", "", false}); return; }
	size_t length = 0;
	auto it = r.headers.find("content-length");
	if (it != r.headers.end()) length = strtoul(it->second.c_str(), nullptr, 10);
	if (length > MAX_BODY || r.headers.count("transfer-encoding")) { answer(fd, {413, "text/plain", "", false}); return; }
	r.body = data.substr(end + 4);
	until = now() + BODY_MS;
	while (r.body.size() < length) if (!receive(fd, r.body, until)) return;
	r.body.resize(length);
	answer(fd, handler(r));
}

void accept_loop (int fd, WebHandler handler) {
	for (;;) {
		sockaddr_in peer{};
		socklen_t n = sizeof peer;
		int c = accept(fd, (sockaddr *)&peer, &n);
		if (c < 0) {
			if (errno != EINTR && errno != ECONNABORTED) std::this_thread::sleep_for(std::chrono::seconds(1));
			continue;
		}
		if (!private_address(ntohl(peer.sin_addr.s_addr)) || connections >= MAX_CONNECTIONS) { close(c); continue; }
		connections++;
		std::thread([c, &handler] {
			serve(c, handler);
			shutdown(c, SHUT_WR);
			close(c);
			connections--;
		}).detach();
	}
}

}  // namespace

bool private_address (unsigned long a) {
	return (a >> 24) == 127 || (a >> 24) == 10 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8 || (a >> 16) == 0xA9FE;
}

bool parse_request (const std::string &head, WebRequest &r) {
	size_t eol = head.find("\r\n");
	std::string line = head.substr(0, eol);
	size_t a = line.find(' '), b = line.rfind(' ');
	if (a == std::string::npos || b <= a || line.compare(b + 1, 7, "HTTP/1.") != 0) return false;
	r.method = line.substr(0, a);
	if (r.method != "GET" && r.method != "POST") return false;
	std::string target = line.substr(a + 1, b - a - 1);
	if (target.empty() || target[0] != '/') return false;
	size_t q = target.find('?');
	r.path = decode(target.substr(0, q));
	while (q != std::string::npos) {
		size_t next = target.find('&', q + 1);
		std::string pair = target.substr(q + 1, next == std::string::npos ? std::string::npos : next - q - 1);
		size_t eq = pair.find('=');
		if (!pair.empty()) r.query[decode(pair.substr(0, eq))] = eq == std::string::npos ? "" : decode(pair.substr(eq + 1));
		q = next;
	}
	while (eol != std::string::npos) {
		size_t next = head.find("\r\n", eol + 2);
		std::string h = head.substr(eol + 2, next == std::string::npos ? std::string::npos : next - eol - 2);
		size_t colon = h.find(':');
		if (colon != std::string::npos) {
			std::string name = h.substr(0, colon);
			for (auto &c : name) c = (char)tolower((unsigned char)c);
			size_t from = h.find_first_not_of(" \t", colon + 1), to = h.find_last_not_of(" \t");
			r.headers[name] = from == std::string::npos ? "" : h.substr(from, to - from + 1);
		}
		eol = next;
	}
	return true;
}

bool same_site (const WebRequest &r) {
	auto host = r.headers.find("host");
	if (host == r.headers.end()) return false;
	in_addr a;
	if (inet_pton(AF_INET, host->second.substr(0, host->second.find(':')).c_str(), &a) != 1) return false;
	auto origin = r.headers.find("origin");
	return origin == r.headers.end() || origin->second == "http://" + host->second;
}

std::string local_address () {
	ifaddrs *list = nullptr;
	if (getifaddrs(&list) != 0) return "";
	std::string found;
	for (ifaddrs *i = list; i; i = i->ifa_next) {
		if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
		if (strncmp(i->ifa_name, "p2p", 3) == 0) continue;          // Wi-Fi Direct: a network of the TV's own
		in_addr a = ((sockaddr_in *)i->ifa_addr)->sin_addr;
		if (!private_address(ntohl(a.s_addr))) continue;
		char text[INET_ADDRSTRLEN];
		// the cable before Wi-Fi when both are there
		if (inet_ntop(AF_INET, &a, text, sizeof text) && (found.empty() || strncmp(i->ifa_name, "eth", 3) == 0)) found = text;
	}
	freeifaddrs(list);
	return found;
}

int web_server_start (int port, WebHandler handler) {
	signal(SIGPIPE, SIG_IGN);           // a phone that goes away in the middle of an answer
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { logf("phone: no socket: %s", strerror(errno)); return 0; }
	int one = 1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	for (int p = port; p < port + 10; p++) {
		sockaddr_in a{};
		a.sin_family = AF_INET;
		a.sin_port = htons((unsigned short)p);
		a.sin_addr.s_addr = htonl(INADDR_ANY);
		if (bind(fd, (sockaddr *)&a, sizeof a) != 0) continue;
		if (listen(fd, 16) != 0) break;
		std::thread([fd, handler] { accept_loop(fd, handler); }).detach();
		return p;
	}
	logf("phone: cannot listen: %s", strerror(errno));
	close(fd);
	return 0;
}
