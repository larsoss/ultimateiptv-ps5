// Small HTTP/1.1 over plain sockets: fetching playlists and pictures, and the setup page for the phone. No https yet.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace ui4 {
struct HttpAnswer { int status = 0; std::string body, error; bool ok() const { return status >= 200 && status < 300; } };
/** timeoutSec: how long the server may be silent; big playlists take a while to make. stop: gives up at once when it becomes true. */
HttpAnswer httpGet(const std::string& url, size_t maxBytes = 256u << 20, int timeoutSec = 90, const std::atomic<bool>* stop = nullptr);

/** Does https; empty: not possible. The program sets it (media/player.cpp has one). */
extern HttpAnswer (*secureGet)(const std::string& url, size_t maxBytes, int timeoutSec, const std::atomic<bool>* stop);

struct Request { std::string method, url, body; std::vector<std::pair<std::string, std::string>> headers; };

/** One page at a time, for the local network. handler(method, path, body) -> {status, html}. */
class HttpServer {
public:
    using Handler = std::function<HttpAnswer(const std::string& method, const std::string& path, const std::string& body)>;
    bool start(int port, Handler h);
    void stop();
    ~HttpServer() { stop(); }
private:
    std::atomic<int> fd{ -1 }; std::thread worker;
};
std::string localAddress();                                  // "192.168.1.20", or empty without a network
std::string formValue(const std::string& body, const std::string& name);     // application/x-www-form-urlencoded
}
