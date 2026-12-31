#include "core/http.hpp"
#include "core/provider.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace ui4 {
namespace {
struct Socket {
    int fd = -1;
    ~Socket() { if (fd >= 0) ::close(fd); }
    bool open(const std::string& host, const std::string& port, int sec) {
        addrinfo hint{}, *list = nullptr;
        hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), port.c_str(), &hint, &list) || !list) return false;
        for (addrinfo* a = list; a && fd < 0; a = a->ai_next) {
            int s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (s < 0) continue;
            int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
            int r = ::connect(s, a->ai_addr, a->ai_addrlen), err = 0; socklen_t n = sizeof err;
            if (r && errno == EINPROGRESS) { pollfd p{ s, POLLOUT, 0 }; r = ::poll(&p, 1, sec * 1000) == 1 && !getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &n) && !err ? 0 : -1; }
            if (r) { ::close(s); continue; }
            fcntl(s, F_SETFL, fl); fd = s; timeouts(s, sec);
        }
        freeaddrinfo(list);
        return fd >= 0;
    }
    static void timeouts(int s, int sec) { timeval t{ sec, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); }
    static bool send(int s, const std::string& d) { for (size_t i = 0; i < d.size();) { ssize_t n = ::send(s, d.data() + i, d.size() - i, MSG_NOSIGNAL); if (n <= 0) return false; i += (size_t)n; } return true; }
};
std::string header(const std::string& head, const std::string& name) {
    std::string l = lower(head); size_t p = l.find("\r\n" + name + ":");
    if (p == std::string::npos) return "";
    p += name.size() + 3; return trim(head.substr(p, head.find("\r\n", p) - p));
}
bool dechunk(const std::string& in, std::string& out) {
    for (size_t i = 0;;) {
        size_t e = in.find("\r\n", i);
        if (e == std::string::npos) return false;
        size_t n = 0; bool any = false;
        for (; i < e && std::isxdigit((unsigned char)in[i]); i++, any = true) { if (n >> 48) return false; n = n * 16 + (size_t)(std::isdigit((unsigned char)in[i]) ? in[i] - '0' : (in[i] | 32) - 'a' + 10); }
        if (!any) return false;
        if (!n) return true;
        i = e + 2;
        if (n > in.size() - i) return false;
        out.append(in, i, n); i += n + 2;
        if (i > in.size()) return false;
    }
}
/** Reads a whole answer. data: the body; false: a.error says why not. A redirect has no body. */
bool readAnswer(int fd, size_t maxBytes, int timeout, const std::atomic<bool>* stop, HttpAnswer& a, std::string& body, std::string& top) {
    std::string data; char buf[65536]; size_t head = std::string::npos, length = std::string::npos; bool chunked = false, closed = false;
    while (true) {
        if (head != std::string::npos && length != std::string::npos && data.size() >= head + length) break;
        int ready = 0;
        for (int i = 0; i < timeout * 4 && !ready && !(stop && *stop); i++) { pollfd p{ fd, POLLIN, 0 }; ready = ::poll(&p, 1, 250); }
        ssize_t n = ready > 0 ? ::recv(fd, buf, sizeof buf, 0) : -1;
        if (n < 0) { a.error = "the server stopped answering"; return false; }
        if (!n) { closed = true; break; }
        data.append(buf, (size_t)n);
        if (data.size() > maxBytes) { a.error = "too large"; return false; }
        if (head == std::string::npos && (head = data.find("\r\n\r\n")) != std::string::npos) {
            head += 4; std::string h = data.substr(0, head), len = header(h, "content-length");
            chunked = lower(header(h, "transfer-encoding")).find("chunked") != std::string::npos;
            if (!chunked && !len.empty()) length = (size_t)std::strtoull(len.c_str(), nullptr, 10);
            if (data.size() > 12) a.status = std::atoi(data.c_str() + 9);
            if (a.status == 204 || a.status == 304 || (a.status >= 300 && a.status < 400)) length = 0;
        }
    }
    if (head == std::string::npos) { a.error = "no answer from the server"; return false; }
    top = data.substr(0, head); if (a.status >= 300 && a.status < 400) return true;
    if (chunked) { if (!dechunk(data.substr(head), body)) { a.status = 0; a.error = "the answer was cut off"; } }
    else { body = data.substr(head); if (closed && length != std::string::npos && body.size() < length) { a.status = 0; a.error = "the answer was cut off"; } }
    return true;
}
}
HttpAnswer (*secureGet)(const std::string&, size_t, int, const std::atomic<bool>*) = nullptr;
HttpAnswer httpGet(const std::string& address, size_t maxBytes, int timeout, const std::atomic<bool>* stop) {
    std::string url = provider.route(trim(address)); const std::string agent = provider.agent(); HttpAnswer a;
    for (int hop = 0; hop < 6; hop++) {
        a = HttpAnswer();
        if (lower(url.substr(0, 8)) == "https://") { if (secureGet) return secureGet(url, maxBytes, timeout, stop); a.error = "https is not possible yet"; return a; }
        if (lower(url.substr(0, 7)) != "http://") { a.error = "not an http address"; return a; }
        size_t slash = url.find_first_of("/?", 7);
        std::string where = url.substr(7, (slash == std::string::npos ? url.size() : slash) - 7), path = slash == std::string::npos ? "/" : url.substr(slash, url.find('#', slash) - slash);
        if (path[0] == '?') path = "/" + path;
        if (size_t at = where.rfind('@'); at != std::string::npos) where.erase(0, at + 1);
        size_t colon = where.rfind(':'); std::string host = where.substr(0, colon), port = colon == std::string::npos ? "80" : where.substr(colon + 1);
        Socket s;
        if (!s.open(host, port, std::min(timeout, 10))) { a.error = "no connection with " + host; return a; }
        if (!Socket::send(s.fd, "GET " + path + " HTTP/1.1\r\nHost: " + where + "\r\nUser-Agent: " + agent + "\r\nAccept: */*\r\nConnection: close\r\n\r\n")) { a.error = "connection lost"; return a; }
        std::string data, top; if (!readAnswer(s.fd, maxBytes, timeout, stop, a, data, top)) return a;
        if (a.status >= 300 && a.status < 400) {
            std::string to = header(top, "location");
            if (to.empty()) { a.error = "redirect without an address"; return a; }
            url = to.find("://") != std::string::npos ? to : to.rfind("//", 0) == 0 ? "http:" + to : "http://" + where + (to[0] == '/' ? to : path.substr(0, path.rfind('/', path.find('?')) + 1) + to);
            continue;
        }
        a.body = std::move(data);
        if (a.status >= 400) a.error = "the server answered " + std::to_string(a.status);
        return a;
    }
    a.status = 0; a.error = "too many redirects"; return a;
}

HttpAnswer httpAsk(const Request& q, int timeout, const std::atomic<bool>* stop) {
    HttpAnswer a; if (lower(q.url.substr(0, 7)) != "http://") { a.error = "not an http address"; return a; }
    size_t slash = q.url.find('/', 7); std::string where = q.url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7), path = slash == std::string::npos ? "/" : q.url.substr(slash);
    size_t colon = where.rfind(':'); Socket s;
    if (!s.open(where.substr(0, colon), colon == std::string::npos ? "80" : where.substr(colon + 1), std::min(timeout, 5))) { a.error = "no connection"; return a; }
    std::string h = q.method + " " + path + " HTTP/1.1\r\nHost: " + where + "\r\nConnection: close\r\n"; for (auto& x : q.headers) h += x.first + ": " + x.second + "\r\n";
    if (!Socket::send(s.fd, h + "Content-Length: " + std::to_string(q.body.size()) + "\r\n\r\n" + q.body)) { a.error = "connection lost"; return a; }
    std::string top; readAnswer(s.fd, 8u << 20, timeout, stop, a, a.body, top); if (a.status >= 300) a.error = "the server answered " + std::to_string(a.status); return a;
}
std::vector<std::string> openPorts(const std::vector<std::string>& hosts, int port, int ms, const std::atomic<bool>* stop) {
    std::vector<std::string> found; const size_t MANY = 40;
    for (size_t from = 0; from < hosts.size() && !(stop && *stop); from += MANY) {
        std::vector<pollfd> p; std::vector<size_t> who;
        for (size_t i = from; i < std::min(hosts.size(), from + MANY); i++) {
            sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); if (inet_pton(AF_INET, hosts[i].c_str(), &a.sin_addr) != 1) continue;
            int s = ::socket(AF_INET, SOCK_STREAM, 0); if (s < 0) continue; fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
            if (!::connect(s, (sockaddr*)&a, sizeof a)) { found.push_back(hosts[i]); ::close(s); } else if (errno == EINPROGRESS) { p.push_back({ s, POLLOUT, 0 }); who.push_back(i); } else ::close(s);
        }
        size_t open = p.size(); timeval t0{}; gettimeofday(&t0, nullptr);
        while (open && !(stop && *stop)) {
            timeval t{}; gettimeofday(&t, nullptr); int left = ms - (int)((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_usec - t0.tv_usec) / 1000); if (left <= 0 || ::poll(p.data(), (nfds_t)p.size(), std::min(left, 200)) < 0) break;
            for (size_t k = 0; k < p.size(); k++) if (p[k].fd >= 0 && p[k].revents) { int err = 0; socklen_t n = sizeof err; if (!getsockopt(p[k].fd, SOL_SOCKET, SO_ERROR, &err, &n) && !err && (p[k].revents & POLLOUT)) found.push_back(hosts[who[k]]); ::close(p[k].fd); p[k].fd = -1; open--; }
        }
        for (auto& x : p) if (x.fd >= 0) ::close(x.fd);
    }
    return found;
}

bool HttpServer::start(int port, Handler h) {
    int s = ::socket(AF_INET, SOCK_STREAM, 0), on = 1;
    if (s < 0) return false;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(s, (sockaddr*)&a, sizeof a) || ::listen(s, 8)) { ::close(s); return false; }
    fd = s;
    worker = std::thread([this, s, h] {
        while (fd >= 0) {
            pollfd p{ s, POLLIN, 0 };
            if (::poll(&p, 1, 300) != 1) continue;
            Socket c; c.fd = ::accept(s, nullptr, nullptr);
            if (c.fd < 0) continue;
            Socket::timeouts(c.fd, 5);
            std::string in; char buf[8192]; size_t head = std::string::npos, need = 0;
            while (in.size() < 65536 && (head == std::string::npos || in.size() < head + need)) {
                ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
                if (n <= 0) break;
                in.append(buf, (size_t)n);
                if (head == std::string::npos && (head = in.find("\r\n\r\n")) != std::string::npos) { head += 4; need = (size_t)std::strtoull(header(in.substr(0, head), "content-length").c_str(), nullptr, 10); }
            }
            if (head == std::string::npos || in.size() < head + need) continue;
            size_t a = in.find(' '), b = in.find(' ', a + 1);
            if (b == std::string::npos) continue;
            HttpAnswer r = h(in.substr(0, a), in.substr(a + 1, b - a - 1), in.substr(head, need));
            Socket::send(c.fd, "HTTP/1.1 " + std::to_string(r.status) + " OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Length: " + std::to_string(r.body.size()) + "\r\nConnection: close\r\n\r\n" + r.body);
        }
    });
    return true;
}
void HttpServer::stop() { int s = fd.exchange(-1); if (worker.joinable()) worker.join(); if (s >= 0) ::close(s); }

std::string localAddress() {
    Socket s; s.fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(53); inet_pton(AF_INET, "9.9.9.9", &a.sin_addr);      // only picks a route, sends nothing
    socklen_t n = sizeof a; char b[INET_ADDRSTRLEN] = "";
    if (s.fd < 0 || ::connect(s.fd, (sockaddr*)&a, sizeof a) || getsockname(s.fd, (sockaddr*)&a, &n) || !inet_ntop(AF_INET, &a.sin_addr, b, sizeof b)) return "";
    return b;
}
std::string formValue(const std::string& body, const std::string& name) {
    for (size_t i = 0; i < body.size();) {
        size_t e = std::min(body.find('&', i), body.size()), q = body.find('=', i);
        if (q < e && body.compare(i, q - i, name) == 0 && q - i == name.size()) {
            std::string r;
            for (size_t k = q + 1; k < e; k++) {
                if (body[k] == '+') r += ' ';
                else if (body[k] == '%' && k + 2 < e && std::isxdigit((unsigned char)body[k + 1]) && std::isxdigit((unsigned char)body[k + 2])) { r += (char)std::strtol(body.substr(k + 1, 2).c_str(), nullptr, 16); k += 2; }
                else r += body[k];
            }
            return trim(r);
        }
        i = e + 1;
    }
    return "";
}
}
