#include "src/server/WebServer.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

#include "src/core/io/WsSha1.hpp"

// ---------------------------------------------------------------- socket helpers ---
namespace {

bool sendAll(int fd, const uint8_t* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = ::send(fd, data + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}
bool sendAll(int fd, const std::string& s) {
    return sendAll(fd, reinterpret_cast<const uint8_t*>(s.data()), s.size());
}
bool readExact(int fd, uint8_t* out, size_t len) {
    size_t got = 0;
    while (got < len) {
        ssize_t n = ::recv(fd, out + got, len - got, 0);
        if (n <= 0) return false;
        got += (size_t)n;
    }
    return true;
}

std::string toLower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a]==' '||s[a]=='\t')) ++a;
    while (b > a && (s[b-1]==' '||s[b-1]=='\t'||s[b-1]=='\r')) --b;
    return s.substr(a, b - a);
}

std::string jsonEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out.push_back(c);
                }
                break;
        }
    }
    return out;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string percentDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hexValue(s[i + 1]);
            const int lo = hexValue(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i] == '+' ? ' ' : s[i]);
    }
    return out;
}

std::map<std::string, std::string> parseQueryString(const std::string& query) {
    std::map<std::string, std::string> out;
    size_t pos = 0;
    while (pos <= query.size()) {
        size_t amp = query.find('&', pos);
        const std::string pair = query.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        if (!pair.empty()) {
            const size_t eq = pair.find('=');
            const std::string key = percentDecode(eq == std::string::npos ? pair : pair.substr(0, eq));
            const std::string value = eq == std::string::npos ? std::string() : percentDecode(pair.substr(eq + 1));
            if (!key.empty()) out[key] = value;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return out;
}

// Parses "x,y,z" (whitespace and extra separators tolerated) into `values`.
bool parseFloatList(const std::string& text, float* values, size_t count) {
    size_t start = std::string::npos;
    size_t found = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char c = i < text.size() ? text[i] : ',';
        if (c == ',' || c == ' ' || c == '\t') {
            if (start != std::string::npos) {
                if (found >= count) return false;
                const std::string token = text.substr(start, i - start);
                char* end = nullptr;
                const double v = std::strtod(token.c_str(), &end);
                if (!end || *end != '\0') return false;
                values[found++] = static_cast<float>(v);
                start = std::string::npos;
            }
        } else if (start == std::string::npos) {
            start = i;
        }
    }
    return found == count;
}
} // namespace

WebServer::WebServer(uint16_t port) : port_(port) {}
WebServer::~WebServer() { stop(); }

void WebServer::setSnapshotProvider(std::function<std::vector<chunkproto::ChunkRecord>()> fn) {
    snapshotProvider_ = std::move(fn);
}

void WebServer::setMetaProvider(std::function<std::vector<chunkproto::SceneMetaLayer>()> fn) {
    metaProvider_ = std::move(fn);
}

void WebServer::setMeshProvider(std::function<bool(uint64_t, chunkproto::MeshData&)> fn) {
    meshProvider_ = std::move(fn);
}

size_t WebServer::clientCount() const {
    std::lock_guard<std::mutex> l(clientsMutex_);
    return clients_.size();
}
uint64_t WebServer::upsertsSent() const { return upsertsSent_.load(); }
uint64_t WebServer::deletesSent() const { return deletesSent_.load(); }
uint64_t WebServer::meshesSent() const { return meshesSent_.load(); }

void WebServer::pushUpsert(const chunkproto::ChunkRecord& rec) {
    std::lock_guard<std::mutex> l(pendingMutex_);
    pendingUpserts_.push_back(rec);
}

void WebServer::pushDelete(uint64_t id) {
    std::lock_guard<std::mutex> l(pendingMutex_);
    pendingDeletes_.push_back(id);
}

std::string WebServer::loadIndexHtml() {
    std::lock_guard<std::mutex> l(indexMutex_);
    // Re-read when the file changed on disk (one stat per page view), so
    // viewer edits take effect without restarting the server.
    if (!indexHtml_.empty() && !indexPath_.empty()) {
        std::error_code ec;
        if (!std::filesystem::exists(indexPath_, ec) ||
            std::filesystem::last_write_time(indexPath_, ec) == indexMtime_)
            return indexHtml_;
    }
    static const char* kCandidates[] = {
        "src/server/web/dist/index.html",  // CWD = repo root (vite build)
        "../src/server/web/dist/index.html",
        "web/index.html",              // CWD = bin/ after `make` copy of dist/
        "./web/index.html",
        "bin/web/index.html",
        "src/server/web/index.html",       // legacy single-file fallback (dev)
        "../src/server/web/index.html",
    };
    for (const char* p : kCandidates) {
        std::ifstream f(p, std::ios::binary);
        if (!f) continue;
        std::ostringstream ss;
        ss << f.rdbuf();
        indexHtml_ = ss.str();
        indexPath_ = p;
        std::error_code ec;
        indexMtime_ = std::filesystem::last_write_time(indexPath_, ec);
        // Web root = the directory holding index.html (dist/ or legacy web/).
        webRoot_ = std::filesystem::path(p).parent_path().string();
        if (webRoot_.empty()) webRoot_ = ".";
        std::cout << "[web] serving page from '" << p << "' (" << indexHtml_.size()
                  << " bytes, root '" << webRoot_ << "')\n";
        return indexHtml_;
    }
    std::cerr << "[web] index.html not found (tried src/server/web/dist/index.html, ../src/server/web/dist/index.html, web/index.html, ../web/index.html)\n";
    return {};
}

// Static asset from the built app (vite dist/): "<root>/<rel>" read fresh
// per request so `npm run build` takes effect without a server restart.
// Only regular files directly under webRoot_ (or its assets/ subdir) are
// served; anything else (.., absolute paths, directories) is rejected.
bool WebServer::loadWebAsset(const std::string& rel, std::string& out, std::string& contentType) {
    if (rel.empty() || rel[0] == '/' || rel.find("..") != std::string::npos) return false;
    std::lock_guard<std::mutex> l(indexMutex_);
    if (webRoot_.empty()) return false;
    std::error_code ec;
    std::filesystem::path full = std::filesystem::path(webRoot_) / rel;
    if (!std::filesystem::is_regular_file(full, ec)) return false;
    // Containment: canonical(full) must stay inside canonical(webRoot_).
    std::filesystem::path root = std::filesystem::weakly_canonical(webRoot_, ec);
    std::filesystem::path canon = std::filesystem::weakly_canonical(full, ec);
    if (ec) return false;
    {
        std::string rs = root.string(), cs = canon.string();
        if (cs.size() < rs.size() || cs.compare(0, rs.size(), rs) != 0) return false;
    }
    std::ifstream f(canon, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    auto endsWith = [&](const char* suf) {
        size_t n = std::strlen(suf);
        return canon.string().size() >= n &&
            canon.string().compare(canon.string().size() - n, n, suf) == 0;
    };
    if (endsWith(".js")) contentType = "text/javascript; charset=utf-8";
    else if (endsWith(".css")) contentType = "text/css; charset=utf-8";
    else if (endsWith(".html")) contentType = "text/html; charset=utf-8";
    else if (endsWith(".json") || endsWith(".map")) contentType = "application/json";
    else if (endsWith(".svg")) contentType = "image/svg+xml";
    else if (endsWith(".png")) contentType = "image/png";
    else if (endsWith(".ico")) contentType = "image/x-icon";
    else if (endsWith(".wasm")) contentType = "application/wasm";
    else if (endsWith(".mp4")) contentType = "video/mp4";
    else if (endsWith(".webm")) contentType = "video/webm";
    else if (endsWith(".woff2")) contentType = "font/woff2";
    else if (endsWith(".woff")) contentType = "font/woff";
    else if (endsWith(".ttf")) contentType = "font/ttf";
    else if (endsWith(".jpg") || endsWith(".jpeg")) contentType = "image/jpeg";
    else if (endsWith(".webp")) contentType = "image/webp";
    else contentType = "application/octet-stream";
    return true;
}

// Content type for a texture file (engine formats included: tif/tiff via GDAL,
// dds/ktx2 for GPU-compressed data, hdr for environment maps).
static const char* textureContentType(const std::string& lowerPath) {
    auto ends = [&](const char* s) {
        const size_t n = std::strlen(s);
        return lowerPath.size() >= n && lowerPath.compare(lowerPath.size() - n, n, s) == 0;
    };
    if (ends(".png")) return "image/png";
    if (ends(".jpg") || ends(".jpeg")) return "image/jpeg";
    if (ends(".bmp")) return "image/bmp";
    if (ends(".tga")) return "image/x-tga";
    if (ends(".tif") || ends(".tiff")) return "image/tiff";
    if (ends(".webp")) return "image/webp";
    if (ends(".gif")) return "image/gif";
    if (ends(".svg")) return "image/svg+xml";
    if (ends(".hdr")) return "image/vnd.radiance";
    if (ends(".exr")) return "image/x-exr";
    if (ends(".dds")) return "image/vnd-ms.dds";
    if (ends(".ktx")) return "image/ktx";
    if (ends(".ktx2")) return "image/ktx2";
    if (ends(".json")) return "application/json";
    return "application/octet-stream";
}

bool WebServer::loadTextureAsset(const std::string& rel, std::string& out, std::string& contentType) {
    if (rel.empty() || rel[0] == '/' || rel.find("..") != std::string::npos) return false;
    std::lock_guard<std::mutex> l(indexMutex_);
    if (textureRoot_.empty()) return false;
    std::error_code ec;
    const std::filesystem::path full = std::filesystem::path(textureRoot_) / rel;
    if (!std::filesystem::is_regular_file(full, ec)) return false;
    // Containment: the canonical path must stay inside the canonical root.
    const std::filesystem::path root = std::filesystem::weakly_canonical(textureRoot_, ec);
    const std::filesystem::path canon = std::filesystem::weakly_canonical(full, ec);
    if (ec) return false;
    const std::string rs = root.string();
    const std::string cs = canon.string();
    if (cs.size() < rs.size() || cs.compare(0, rs.size(), rs) != 0) return false;

    std::ifstream f(canon, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    std::string lower = cs;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    contentType = textureContentType(lower);
    return true;
}

std::string WebServer::listTexturesJson() {
    std::lock_guard<std::mutex> l(indexMutex_);
    std::ostringstream ss;
    ss << "{\"root\":\"" << textureRoot_ << "\",\"count\":";
    std::vector<std::pair<std::string, uintmax_t>> files;
    if (!textureRoot_.empty()) {
        std::error_code ec;
        const std::filesystem::path root = std::filesystem::weakly_canonical(textureRoot_, ec);
        if (!ec) {
            for (std::filesystem::recursive_directory_iterator it(root, ec), end; it != end;
                 it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                std::error_code relEc;
                const std::string rel =
                    std::filesystem::relative(it->path(), root, relEc).generic_string();
                if (relEc) continue;
                const uintmax_t size = it->file_size(ec);
                files.emplace_back(rel, ec ? 0u : size);
                if (files.size() >= 5000u) break; // bounded response
            }
        }
    }
    std::sort(files.begin(), files.end());
    ss << files.size() << ",\"files\":[";
    for (size_t i = 0; i < files.size(); ++i) {
        std::string lower = files[i].first;
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (i) ss << ",";
        ss << "{\"path\":\"" << files[i].first << "\",\"size\":" << files[i].second
           << ",\"mime\":\"" << textureContentType(lower) << "\"}";
    }
    ss << "]}\n";
    return ss.str();
}

void WebServer::start() {
    if (running_) return;
    if (textureRoot_.empty()) {
        static const char* kTextureCandidates[] = {
            "assets/textures",       // CWD = bin/ (make copies assets/)
            "../assets/textures",    // CWD = bin/, source tree
            "bin/assets/textures",   // CWD = repo root
            "./assets/textures",
        };
        for (const char* p : kTextureCandidates) {
            std::error_code ec;
            if (std::filesystem::is_directory(p, ec)) {
                textureRoot_ = p;
                std::cout << "[web] serving textures from '" << textureRoot_
                          << "' at /textures (list) and /textures/<path>\n";
                break;
            }
        }
        if (textureRoot_.empty()) {
            std::cout << "[web] no textures directory found; /textures will report an empty list\n";
        }
    }

    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) throw std::runtime_error("web: socket() failed");
    int one = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);
    if (::bind(listenFd_, (sockaddr*)&addr, sizeof(addr)) != 0) {
        int err = errno;
        ::close(listenFd_);
        listenFd_ = -1;
        throw std::runtime_error("web: bind(port " + std::to_string(port_) + ") failed: " +
            std::strerror(err) + " — is another server already holding this port? " +
            "(find it with: ss -ltnp | grep " + std::to_string(port_) + ")");
    }
    if (::listen(listenFd_, 16) != 0) {
        ::close(listenFd_);
        throw std::runtime_error("web: listen() failed");
    }
    running_ = true;
    // Preload page so a missing file is reported at startup, not on first GET.
    loadIndexHtml();
    acceptThread_ = std::thread(&WebServer::acceptLoop, this);
    flusherThread_ = std::thread(&WebServer::flusherLoop, this);
    std::cout << "[web] listening on http://0.0.0.0:" << port_ << "  (page / + ws /ws)\n";
}

void WebServer::stop() {
    if (!running_.exchange(false)) return;
    if (listenFd_ >= 0) {
        ::shutdown(listenFd_, SHUT_RDWR);
        ::close(listenFd_);
        listenFd_ = -1;
    }
    // Wake blocked WebSocket readers. The client threads close their own fds
    // and remove themselves from clients_; closing here would race with those
    // closes (and a recycled fd could be closed twice).
    {
        std::lock_guard<std::mutex> l(clientsMutex_);
        for (int fd : clients_) ::shutdown(fd, SHUT_RDWR);
        clients_.clear();
    }
    if (acceptThread_.joinable()) acceptThread_.join();
    if (flusherThread_.joinable()) flusherThread_.join();
}

void WebServer::acceptLoop() {
    while (running_) {
        sockaddr_in peer{};
        socklen_t plen = sizeof(peer);
        int fd = ::accept(listenFd_, (sockaddr*)&peer, &plen);
        if (fd < 0) {
            if (running_) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        if (!running_) {
            ::close(fd);
            break;
        }
        // The client thread owns a reference to the transport; SceneServer may
        // be reset (scene reload) while the request is still being served.
        auto self = shared_from_this();
        std::thread([self, fd]() { self->clientThread(fd); }).detach();
    }
}

void WebServer::flusherLoop() {
    using namespace std::chrono;
    while (running_) {
        std::this_thread::sleep_for(milliseconds(50));
        std::vector<chunkproto::ChunkRecord> ups;
        std::vector<uint64_t> dels;
        {
            std::lock_guard<std::mutex> l(pendingMutex_);
            if (pendingUpserts_.empty() && pendingDeletes_.empty()) continue;
            ups.swap(pendingUpserts_);
            dels.swap(pendingDeletes_);
        }
        // Tessellate the upserted chunks BEFORE taking the stream lock (the
        // provider is thread-safe); the MESH_BATCH frames go out with the
        // record batches below under one lock hold so they never interleave
        // inside a concurrent snapshot on another client thread. Empty
        // meshes are omitted (receivers treat a missing id as no geometry).
        std::vector<chunkproto::MeshData> upMeshes;
        if (meshProvider_) {
            upMeshes.reserve(ups.size());
            for (const auto& rec : ups) {
                // stop() joins this thread, and the initial scene load queues
                // one upsert per chunk (thousands), each a full CPU
                // tessellation - a whole batch would otherwise hold the process
                // open for a long time after SIGTERM. Bail out between meshes;
                // the records are dropped because the process is exiting and no
                // client can receive them.
                if (!running_.load(std::memory_order_relaxed)) break;
                chunkproto::MeshData mesh;
                mesh.id = rec.id;
                bool ok = false;
                try {
                    ok = meshProvider_(rec.id, mesh);
                } catch (const std::exception& e) {
                    std::cerr << "[web] mesh build failed for id=" << rec.id << ": " << e.what() << "\n";
                    continue;
                }
                if (ok && !(mesh.positions.empty() && mesh.indices.empty()))
                    upMeshes.push_back(std::move(mesh));
            }
        }
        // Send upserts in 512-record batches (each WS frame gzipped alone).
        // The whole flush holds streamMutex_ so it never interleaves inside a
        // concurrent snapshot (START..END) on another client thread.
        std::lock_guard<std::mutex> stream(streamMutex_);
        constexpr size_t kBatch = 512;
        for (size_t i = 0; i < ups.size(); i += kBatch) {
            size_t n = std::min(kBatch, ups.size() - i);
            auto raw = chunkproto::buildChunkBatch(ups.data() + i, n);
            auto gz = chunkproto::gzipCompress(raw);
            broadcastRaw(gz, 0x2);
            upsertsSent_ += n;
        }
        // Geometry for the same upserts, ~512KB raw (or 128 meshes) per frame.
        size_t mo = 0, mBytes = 0, mStart = 0;
        for (size_t i = 0; i < upMeshes.size(); ++i) {
            mo++;
            mBytes += upMeshes[i].positions.size() * 4 + upMeshes[i].indices.size() * 4;
            if (mo >= 128 || mBytes >= (512u << 10)) {
                auto raw = chunkproto::buildMeshBatch(upMeshes.data() + mStart, i + 1 - mStart);
                broadcastRaw(chunkproto::gzipCompress(raw), 0x2);
                mStart = i + 1;
                mo = 0;
                mBytes = 0;
            }
        }
        if (mStart < upMeshes.size()) {
            auto raw = chunkproto::buildMeshBatch(upMeshes.data() + mStart, upMeshes.size() - mStart);
            broadcastRaw(chunkproto::gzipCompress(raw), 0x2);
        }
        for (size_t i = 0; i < dels.size(); i += kBatch) {
            size_t n = std::min(kBatch, dels.size() - i);
            auto raw = chunkproto::buildDeleteBatch(dels.data() + i, n);
            auto gz = chunkproto::gzipCompress(raw);
            broadcastRaw(gz, 0x2);
            deletesSent_ += n;
        }
    }
}

void WebServer::clientThread(int fd) {
    if (!handleHttpOrWs(fd)) ::close(fd);
    // wsLoop closes fd itself on exit.
}

bool WebServer::handleHttpOrWs(int fd) {
    // Read until end of HTTP headers.
    std::string req;
    req.reserve(4096);
    char buf[4096];
    while (req.size() < 65536) {
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) { ::close(fd); return true; }
        req.append(buf, (size_t)n);
        if (req.find("\r\n\r\n") != std::string::npos) break;
    }
    size_t eol = req.find("\r\n");
    if (eol == std::string::npos) { ::close(fd); return true; }
    std::istringstream rl(req.substr(0, eol));
    std::string method, target, version;
    rl >> method >> target >> version;
    std::map<std::string, std::string> headers;
    size_t pos = eol + 2;
    while (true) {
        size_t nl = req.find("\r\n", pos);
        if (nl == std::string::npos || nl == pos) break;
        std::string line = req.substr(pos, nl - pos);
        size_t c = line.find(':');
        if (c != std::string::npos)
            headers[toLower(trim(line.substr(0, c)))] = trim(line.substr(c + 1));
        pos = nl + 2;
    }
    // Separate path from query string.
    const size_t q = target.find('?');
    const std::string path = (q == std::string::npos) ? target : target.substr(0, q);
    const std::string query = (q == std::string::npos) ? std::string() : target.substr(q + 1);

    auto itUp = headers.find("upgrade");
    bool wantsWs = (itUp != headers.end() && toLower(itUp->second) == "websocket") &&
                   path == "/ws";
    if (wantsWs) {
        auto itKey = headers.find("sec-websocket-key");
        if (itKey == headers.end()) {
            std::string r = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
            sendAll(fd, r);
            ::close(fd);
            return true;
        }
        std::string accept = wssha1::wsAcceptKey(itKey->second);
        std::ostringstream rs;
        rs << "HTTP/1.1 101 Switching Protocols\r\n"
           << "Upgrade: websocket\r\n"
           << "Connection: Upgrade\r\n"
           << "Sec-WebSocket-Accept: " << accept << "\r\n\r\n";
        if (!sendAll(fd, rs.str())) { ::close(fd); return true; }
        {
            std::lock_guard<std::mutex> l(clientsMutex_);
            clients_.push_back(fd);
        }
        std::cout << "[web] ws client connected (fd=" << fd << ", clients=" << clientCount() << ")\n";
        wsLoop(fd); // takes ownership; closes fd
        return true;
    }

    if (method != "GET") {
        std::string body = "method not allowed\n";
        std::ostringstream rs;
        rs << "HTTP/1.1 405 Method Not Allowed\r\n"
           << "Content-Type: text/plain; charset=utf-8\r\n"
           << "Content-Length: " << body.size() << "\r\n"
           << "Connection: close\r\n\r\n";
        sendAll(fd, rs.str());
        sendAll(fd, body);
        ::close(fd);
        return true;
    }
    if (path == "/state") {
        sendAgentState(fd);
        return true;
    }
    if (path == "/render") {
        sendAgentRender(fd, query);
        return true;
    }
    if (path == "/animation/video") {
        sendAnimationVideo(fd, query, headers);
        return true;
    }

    std::string body, ctype = "text/plain; charset=utf-8";
    int code = 200;
    std::string codeText = "OK";
    if (path == "/" || path == "/index.html") {
        body = loadIndexHtml();
        ctype = "text/html; charset=utf-8";
        if (body.empty()) {
            code = 500; codeText = "Internal Server Error";
            body = "index.html not found on server\n";
            ctype = "text/plain; charset=utf-8";
        }
    } else if (path == "/health") {
        std::ostringstream ss;
        ss << "{\"status\":\"ok\",\"clients\":" << clientCount()
           << ",\"upserts\":" << upsertsSent() << ",\"deletes\":" << deletesSent()
           << ",\"meshes\":" << meshesSent()
           << ",\"agent\":" << (hasAgentApi() ? "true" : "false")
           << ",\"render\":" << (renderHandler_ ? "true" : "false")
           << ",\"animation\":" << (hasAnimationApi() ? "true" : "false") << "}\n";
        body = ss.str();
        ctype = "application/json";
    } else if (path == "/textures" || path == "/textures/") {
        body = listTexturesJson();
        ctype = "application/json";
    } else if (path.rfind("/textures/", 0) == 0) {
        std::string texCtype;
        if (!loadTextureAsset(path.substr(10), body, texCtype)) {
            code = 404; codeText = "Not Found";
            body = "texture not found\n";
        } else {
            ctype = texCtype;
        }
    } else if (loadWebAsset(path.substr(1), body, ctype)) {
        // Built-app asset (vite dist/: ./assets/*, favicons, ...). Code path
        // unchanged on miss (falls through to 404 below).
    } else {
        code = 404; codeText = "Not Found";
        body = "not found\n";
    }
    std::ostringstream rs;
    rs << "HTTP/1.1 " << code << " " << codeText << "\r\n"
       << "Content-Type: " << ctype << "\r\n"
       << "Content-Length: " << body.size() << "\r\n"
       << "Cache-Control: no-store\r\n"
       << "Access-Control-Allow-Origin: *\r\n"
       << "Connection: close\r\n\r\n";
    sendAll(fd, rs.str());
    sendAll(fd, body);
    ::close(fd);
    return true;
}

void WebServer::sendRaw(int fd, const std::vector<uint8_t>& gzipped, uint8_t opcode) {
    std::lock_guard<std::mutex> l(sendMutex_);
    uint8_t h[10];
    size_t hlen = 0;
    h[0] = (uint8_t)(0x80 | (opcode & 0x0F));
    size_t n = gzipped.size();
    if (n < 126) {
        h[1] = (uint8_t)n; hlen = 2;
    } else if (n < 65536) {
        h[1] = 126; h[2] = (uint8_t)((n >> 8) & 0xFF); h[3] = (uint8_t)(n & 0xFF); hlen = 4;
    } else {
        h[1] = 127;
        for (int i = 0; i < 8; ++i) h[2+i] = (uint8_t)((n >> (56 - 8*i)) & 0xFF);
        hlen = 10;
    }
    // Best-effort: a failed send means the client is gone; wsLoop cleans up.
    sendAll(fd, h, hlen);
    if (n) sendAll(fd, gzipped.data(), n);
}

void WebServer::sendGzipped(int fd, const std::vector<uint8_t>& raw, uint8_t opcode) {
    auto gz = chunkproto::gzipCompress(raw);
    sendRaw(fd, gz, opcode);
}

void WebServer::broadcastRaw(const std::vector<uint8_t>& gzipped, uint8_t opcode) {
    std::vector<int> fds;
    {
        std::lock_guard<std::mutex> l(clientsMutex_);
        fds = clients_;
    }
    for (int fd : fds) sendRaw(fd, gzipped, opcode);
}

void WebServer::sendText(int fd, const std::string& text) {
    std::lock_guard<std::mutex> l(sendMutex_);
    uint8_t h[10];
    size_t hlen = 0;
    const size_t n = text.size();
    h[0] = static_cast<uint8_t>(0x80 | 0x1); // FIN + text opcode
    if (n < 126) {
        h[1] = static_cast<uint8_t>(n);
        hlen = 2;
    } else if (n < 65536) {
        h[1] = 126;
        h[2] = static_cast<uint8_t>((n >> 8) & 0xFF);
        h[3] = static_cast<uint8_t>(n & 0xFF);
        hlen = 4;
    } else {
        h[1] = 127;
        for (int i = 0; i < 8; ++i)
            h[2 + i] = static_cast<uint8_t>((n >> (56 - 8 * i)) & 0xFF);
        hlen = 10;
    }
    sendAll(fd, h, hlen);
    if (n) sendAll(fd, text);
}

void WebServer::broadcastText(const std::string& json) {
    std::vector<int> fds;
    {
        std::lock_guard<std::mutex> l(clientsMutex_);
        fds = clients_;
    }
    for (int fd : fds) sendText(fd, json);
}

void WebServer::sendAgentState(int fd) {
    std::string body;
    int code = 200;
    std::string codeText = "OK";
    if (!textHandler_) {
        code = 503;
        codeText = "Service Unavailable";
        body = "{\"ok\":false,\"error\":\"agent API unavailable (start the app with --serve or VULKAN_SERVE=1)\"}\n";
    } else {
        try {
            body = textHandler_(std::string("{\"cmd\":\"state\"}"));
        } catch (const std::exception& e) {
            code = 500;
            codeText = "Internal Server Error";
            body = std::string("{\"ok\":false,\"error\":\"") + jsonEscape(e.what()) + "\"}\n";
        }
        if (body.empty()) body = "{\"ok\":false,\"error\":\"empty state\"}\n";
    }
    std::ostringstream rs;
    rs << "HTTP/1.1 " << code << " " << codeText << "\r\n"
       << "Content-Type: application/json\r\n"
       << "Content-Length: " << body.size() << "\r\n"
       << "Cache-Control: no-store\r\n"
       << "Access-Control-Allow-Origin: *\r\n"
       << "Connection: close\r\n\r\n";
    sendAll(fd, rs.str());
    sendAll(fd, body);
    ::close(fd);
}

void WebServer::sendAgentRender(int fd, const std::string& query) {
    auto sendError = [&](int code, const char* codeText, const std::string& message) {
        const std::string body =
            std::string("{\"ok\":false,\"error\":\"") + jsonEscape(message) + "\"}\n";
        std::ostringstream rs;
        rs << "HTTP/1.1 " << code << " " << codeText << "\r\n"
           << "Content-Type: application/json\r\n"
           << "Content-Length: " << body.size() << "\r\n"
           << "Cache-Control: no-store\r\n"
           << "Access-Control-Allow-Origin: *\r\n"
           << "Connection: close\r\n\r\n";
        sendAll(fd, rs.str());
        sendAll(fd, body);
        ::close(fd);
    };

    if (!renderHandler_) {
        sendError(503, "Service Unavailable",
                  "Vulkan frame capture unavailable on this server (bin/server is CPU-only; "
                  "run bin/app with --serve or VULKAN_SERVE=1)");
        return;
    }

    const std::map<std::string, std::string> q = parseQueryString(query);
    AgentRenderRequest request;
    auto get = [&](const char* key) -> const std::string* {
        auto it = q.find(key);
        return it == q.end() ? nullptr : &it->second;
    };
    if (const std::string* format = get("format")) {
        std::string f = toLower(*format);
        if (f == "jpg" || f == "jpeg") request.format = "jpeg";
        else if (f == "png" || f.empty()) request.format = "png";
        else {
            sendError(400, "Bad Request", "format must be png, jpg or jpeg");
            return;
        }
    }
    if (const std::string* ui = get("ui")) {
        request.includeUi = (*ui == "1" || *ui == "true" || *ui == "yes");
    }
    if (const std::string* pos = get("pos")) {
        if (!parseFloatList(*pos, request.position, 3)) {
            sendError(400, "Bad Request", "pos must be x,y,z");
            return;
        }
        request.hasPosition = true;
    }
    if (const std::string* quat = get("quat")) {
        if (!parseFloatList(*quat, request.orientation, 4)) {
            sendError(400, "Bad Request", "quat must be x,y,z,w");
            return;
        }
        request.hasOrientation = true;
    }
    if (const std::string* target = get("target")) {
        if (!parseFloatList(*target, request.target, 3)) {
            sendError(400, "Bad Request", "target must be x,y,z");
            return;
        }
        request.hasTarget = true;
    }
    if (const std::string* up = get("up")) {
        if (!parseFloatList(*up, request.up, 3)) {
            sendError(400, "Bad Request", "up must be x,y,z");
            return;
        }
        request.hasUp = true;
    }
    if (const std::string* fov = get("fov")) {
        char* end = nullptr;
        const double v = std::strtod(fov->c_str(), &end);
        if (!end || *end != '\0') {
            sendError(400, "Bad Request", "fov must be a number");
            return;
        }
        request.fov = static_cast<float>(v);
        request.hasFov = true;
    }
    if (const std::string* width = get("width")) {
        request.width = static_cast<uint32_t>(std::strtoul(width->c_str(), nullptr, 10));
    }
    if (const std::string* height = get("height")) {
        request.height = static_cast<uint32_t>(std::strtoul(height->c_str(), nullptr, 10));
    }
    auto parseSingleFloat = [](const std::string& text, float& out) {
        char* end = nullptr;
        const double value = std::strtod(text.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(value)) return false;
        out = static_cast<float>(value);
        return true;
    };
    if (const std::string* phase = get("wphase")) {
        if (!parseSingleFloat(*phase, request.wildlifePhase)) {
            sendError(400, "Bad Request", "wphase must be a number");
            return;
        }
        request.hasWildlifePhase = true;
    }
    if (const std::string* speed = get("wspeed")) {
        if (!parseSingleFloat(*speed, request.wildlifeSpeed)) {
            sendError(400, "Bad Request", "wspeed must be a number");
            return;
        }
        request.hasWildlifeSpeed = true;
    }
    if (const std::string* altitude = get("waltitude")) {
        if (!parseSingleFloat(*altitude, request.wildlifeAltitude)) {
            sendError(400, "Bad Request", "waltitude must be a number");
            return;
        }
        request.hasWildlifeAltitude = true;
    }
    if (const std::string* behavior = get("wbehavior")) {
        request.hasWildlifeBehavior = true;
        request.wildlifeBehavior = *behavior;
    }
    if (const std::string* terrain = get("wterrain")) {
        request.hasWildlifeTerrain = true;
        request.wildlifeTerrain = *terrain;
    }
    if (const std::string* posx = get("wposx")) {
        if (!parseSingleFloat(*posx, request.wildlifePosX)) {
            sendError(400, "Bad Request", "wposx must be a number");
            return;
        }
        request.hasWildlifePosX = true;
    }
    if (const std::string* posz = get("wposz")) {
        if (!parseSingleFloat(*posz, request.wildlifePosZ)) {
            sendError(400, "Bad Request", "wposz must be a number");
            return;
        }
        request.hasWildlifePosZ = true;
    }

    AgentRenderResult result;
    std::string error;
    bool ok = false;
    try {
        ok = renderHandler_(request, result, error);
    } catch (const std::exception& e) {
        error = e.what();
    } catch (...) {
        error = "unknown render error";
    }
    if (!ok) {
        sendError(500, "Internal Server Error", error.empty() ? "render failed" : error);
        return;
    }
    if (result.bytes.empty()) {
        sendError(500, "Internal Server Error", "render produced no bytes");
        return;
    }
    if (result.contentType.empty()) {
        result.contentType = request.format == "jpeg" ? "image/jpeg" : "image/png";
    }
    std::ostringstream rs;
    rs << "HTTP/1.1 200 OK\r\n"
       << "Content-Type: " << result.contentType << "\r\n"
       << "Content-Length: " << result.bytes.size() << "\r\n"
       << "Cache-Control: no-store\r\n"
       << "X-Render-Width: " << result.width << "\r\n"
       << "X-Render-Height: " << result.height << "\r\n"
       << "Access-Control-Allow-Origin: *\r\n"
       << "Connection: close\r\n\r\n";
    sendAll(fd, rs.str());
    if (!result.bytes.empty())
        sendAll(fd, result.bytes.data(), result.bytes.size());
    ::close(fd);
}

void WebServer::sendAnimationVideo(int fd, const std::string& query,
                                   const std::map<std::string, std::string>& headers) {
    auto sendError = [&](int code, const char* codeText, const std::string& message) {
        const std::string body =
            std::string("{\"ok\":false,\"error\":\"") + jsonEscape(message) + "\"}\n";
        std::ostringstream rs;
        rs << "HTTP/1.1 " << code << " " << codeText << "\r\n"
           << "Content-Type: application/json\r\n"
           << "Content-Length: " << body.size() << "\r\n"
           << "Cache-Control: no-store\r\n"
           << "Access-Control-Allow-Origin: *\r\n"
           << "Connection: close\r\n\r\n";
        sendAll(fd, rs.str());
        sendAll(fd, body);
        ::close(fd);
    };

    if (!animationVideoHandler_) {
        sendError(503, "Service Unavailable",
                  "animation video retrieval is unavailable on this server");
        return;
    }
    std::string filePath, contentType, error;
    int status = 200;
    bool ok = false;
    try {
        ok = animationVideoHandler_(query, filePath, contentType, error, status);
    } catch (const std::exception& e) {
        error = e.what();
    } catch (...) {
        error = "unknown animation video error";
    }
    if (!ok) {
        if (status == 404) sendError(404, "Not Found", error.empty() ? "not found" : error);
        else if (status == 409) sendError(409, "Conflict", error.empty() ? "video not ready" : error);
        else if (status == 400) sendError(400, "Bad Request", error.empty() ? "bad request" : error);
        else sendError(500, "Internal Server Error", error.empty() ? "video unavailable" : error);
        return;
    }
    std::error_code ec;
    if (filePath.empty() || !std::filesystem::is_regular_file(filePath, ec)) {
        sendError(404, "Not Found", "rendered video file is missing");
        return;
    }
    const uint64_t totalSize = std::filesystem::file_size(filePath, ec);
    if (ec) {
        sendError(500, "Internal Server Error", "cannot stat rendered video");
        return;
    }
    if (contentType.empty()) contentType = "video/mp4";

    uint64_t rangeStart = 0;
    uint64_t rangeEnd = totalSize > 0 ? totalSize - 1 : 0;
    bool partial = false;
    if (const auto it = headers.find("range"); it != headers.end() && totalSize > 0) {
        const std::string& raw = it->second;
        if (raw.rfind("bytes=", 0) == 0) {
            const std::string spec = raw.substr(6);
            const size_t dash = spec.find('-');
            if (dash != std::string::npos) {
                const std::string a = trim(spec.substr(0, dash));
                const std::string b = trim(spec.substr(dash + 1));
                try {
                    if (a.empty() && !b.empty()) {
                        const uint64_t suffix = std::stoull(b);
                        rangeStart = suffix >= totalSize ? 0 : totalSize - suffix;
                        rangeEnd = totalSize - 1;
                        partial = true;
                    } else if (!a.empty()) {
                        rangeStart = std::stoull(a);
                        if (!b.empty()) rangeEnd = std::stoull(b);
                        if (rangeEnd >= totalSize) rangeEnd = totalSize - 1;
                        partial = true;
                    }
                } catch (...) {
                    rangeStart = 0;
                    rangeEnd = totalSize - 1;
                    partial = false;
                }
                if (partial && (rangeStart > rangeEnd || rangeStart >= totalSize)) {
                    std::ostringstream rs;
                    rs << "HTTP/1.1 416 Range Not Satisfiable\r\n"
                       << "Content-Range: bytes */" << totalSize << "\r\n"
                       << "Content-Length: 0\r\n"
                       << "Cache-Control: no-store\r\n"
                       << "Access-Control-Allow-Origin: *\r\n"
                       << "Connection: close\r\n\r\n";
                    sendAll(fd, rs.str());
                    ::close(fd);
                    return;
                }
            }
        }
    }

    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        sendError(500, "Internal Server Error", "cannot open rendered video");
        return;
    }
    const uint64_t length = totalSize == 0 ? 0 : rangeEnd - rangeStart + 1;
    std::string filename = std::filesystem::path(filePath).filename().string();
    for (char& c : filename) {
        if (c == '"' || c == '\r' || c == '\n') c = '_';
    }
    std::ostringstream rs;
    rs << "HTTP/1.1 " << (partial ? "206 Partial Content" : "200 OK") << "\r\n"
       << "Content-Type: " << contentType << "\r\n"
       << "Content-Length: " << length << "\r\n"
       << "Accept-Ranges: bytes\r\n";
    if (partial)
        rs << "Content-Range: bytes " << rangeStart << "-" << rangeEnd << "/" << totalSize << "\r\n";
    rs << "Content-Disposition: inline; filename=\"" << filename << "\"\r\n"
       << "Cache-Control: no-store\r\n"
       << "Access-Control-Allow-Origin: *\r\n"
       << "Connection: close\r\n\r\n";
    if (!sendAll(fd, rs.str())) { ::close(fd); return; }
    if (length > 0) {
        in.seekg(static_cast<std::streamoff>(rangeStart), std::ios::beg);
        std::vector<char> buffer(64 * 1024);
        uint64_t remaining = length;
        while (remaining > 0 && in) {
            const size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, buffer.size()));
            in.read(buffer.data(), static_cast<std::streamsize>(chunk));
            const std::streamsize got = in.gcount();
            if (got <= 0) break;
            if (!sendAll(fd, reinterpret_cast<const uint8_t*>(buffer.data()),
                         static_cast<size_t>(got))) break;
            remaining -= static_cast<uint64_t>(got);
        }
    }
    ::close(fd);
}

void WebServer::sendSnapshotTo(int fd) {
    if (!snapshotProvider_) {
        auto end = chunkproto::buildSnapshotEnd();
        sendGzipped(fd, end, 0x2);
        return;
    }
    std::vector<chunkproto::ChunkRecord> all;
    try {
        all = snapshotProvider_();
    } catch (const std::exception& e) {
        std::cerr << "[web] snapshot failed: " << e.what() << "\n";
        return;
    }
    std::cout << "[web] snapshot -> fd=" << fd << " chunks=" << all.size() << "\n";
    std::lock_guard<std::mutex> stream(streamMutex_);
    sendGzipped(fd, chunkproto::buildSnapshotStart((uint32_t)all.size()), 0x2);
    if (metaProvider_) {
        try {
            auto meta = metaProvider_();
            if (!meta.empty())
                sendGzipped(fd, chunkproto::buildSceneMeta(meta.data(), meta.size()), 0x2);
        } catch (const std::exception& e) {
            std::cerr << "[web] scene-meta failed: " << e.what() << "\n";
        }
    }
    constexpr size_t kBatch = 512;
    for (size_t i = 0; i < all.size(); i += kBatch) {
        size_t n = std::min(kBatch, all.size() - i);
        sendGzipped(fd, chunkproto::buildChunkBatch(all.data() + i, n), 0x2);
    }
    // Geometry push: one MESH_BATCH frame per ~512KB raw (or 128 meshes), so
    // render clients hold tessellation for every chunk without requesting.
    // Empty meshes are omitted; receivers treat a missing id as no geometry.
    if (meshProvider_) {
        std::vector<chunkproto::MeshData> pending;
        size_t pendingBytes = 0, nMesh = 0;
        auto flushMeshes = [&]() {
            if (pending.empty()) return;
            sendGzipped(fd, chunkproto::buildMeshBatch(pending.data(), pending.size()), 0x2);
            nMesh += pending.size();
            pending.clear();
            pendingBytes = 0;
        };
        for (const auto& rec : all) {
            chunkproto::MeshData mesh;
            mesh.id = rec.id;
            bool ok = false;
            try {
                ok = meshProvider_(rec.id, mesh);
            } catch (const std::exception& e) {
                std::cerr << "[web] mesh build failed for id=" << rec.id << ": " << e.what() << "\n";
                continue;
            }
            if (!ok || (mesh.positions.empty() && mesh.indices.empty())) continue;
            pendingBytes += mesh.positions.size() * 4 + mesh.indices.size() * 4;
            pending.push_back(std::move(mesh));
            if (pending.size() >= 128 || pendingBytes >= (512u << 10)) flushMeshes();
        }
        flushMeshes();
        std::cout << "[web] snapshot meshes -> fd=" << fd << " sent=" << nMesh << "\n";
    }
    sendGzipped(fd, chunkproto::buildSnapshotEnd(), 0x2);
}

void WebServer::sendMeshTo(int fd, uint64_t chunkId) {
    chunkproto::MeshData mesh;
    mesh.id = chunkId;
    if (meshProvider_) {
        try {
            meshProvider_(chunkId, mesh);
        } catch (const std::exception& e) {
            std::cerr << "[web] mesh build failed for id=" << chunkId << ": " << e.what() << "\n";
            mesh = chunkproto::MeshData();
            mesh.id = chunkId;
        }
    }
    const size_t nTris = mesh.indices.size() / 3;
    std::cout << "[web] mesh -> fd=" << fd << " id=" << chunkId
              << " verts=" << (mesh.positions.size() / 3)
              << " tris=" << nTris << "\n";
    // Whole unicast holds streamMutex_ so it can never interleave inside a
    // broadcast flush (or snapshot) sharing this fd's stream.
    std::lock_guard<std::mutex> stream(streamMutex_);
    sendGzipped(fd, chunkproto::buildMeshData(mesh), 0x2);
    ++meshesSent_;
}

void WebServer::sendAllMeshesTo(int fd) {
    if (!snapshotProvider_ || !meshProvider_) return;
    std::vector<chunkproto::ChunkRecord> all;
    try {
        all = snapshotProvider_();
    } catch (const std::exception& e) {
        std::cerr << "[web] all-meshes snapshot failed: " << e.what() << "\n";
        return;
    }
    size_t sent = 0, skipped = 0;
    for (const auto& rec : all) {
        chunkproto::MeshData mesh;
        mesh.id = rec.id;
        bool ok = false;
        try {
            ok = meshProvider_(rec.id, mesh);
        } catch (const std::exception& e) {
            std::cerr << "[web] mesh build failed for id=" << rec.id << ": " << e.what() << "\n";
            continue;
        }
        if (!ok || (mesh.positions.empty() && mesh.indices.empty())) { skipped++; continue; }
        // Whole unicast holds streamMutex_ so it can never interleave inside
        // a broadcast flush (or snapshot) sharing this fd's stream.
        std::lock_guard<std::mutex> stream(streamMutex_);
        sendGzipped(fd, chunkproto::buildMeshData(mesh), 0x2);
        ++meshesSent_;
        sent++;
    }
    std::cout << "[web] all-meshes -> fd=" << fd
              << " chunks=" << all.size() << " sent=" << sent
              << " skipped-empty=" << skipped << "\n";
}

void WebServer::wsLoop(int fd) {
    std::vector<uint8_t> frag;
    uint8_t fragOpcode = 0;
    auto removeClient = [&]() {
        std::lock_guard<std::mutex> l(clientsMutex_);
        clients_.erase(std::remove(clients_.begin(), clients_.end(), fd), clients_.end());
    };
    while (running_) {
        uint8_t h[2];
        if (!readExact(fd, h, 2)) break;
        bool fin = (h[0] & 0x80) != 0;
        uint8_t opcode = h[0] & 0x0F;
        bool masked = (h[1] & 0x80) != 0;
        uint64_t len = h[1] & 0x7F;
        if (len == 126) {
            uint8_t e[2];
            if (!readExact(fd, e, 2)) break;
            len = ((uint64_t)e[0] << 8) | e[1];
        } else if (len == 127) {
            uint8_t e[8];
            if (!readExact(fd, e, 8)) break;
            len = 0;
            for (int i = 0; i < 8; ++i) len = (len << 8) | e[i];
        }
        if (len > (16u << 20)) break; // 16MB cap per frame
        uint8_t mask[4] = {};
        if (masked && !readExact(fd, mask, 4)) break;
        std::vector<uint8_t> payload((size_t)len);
        if (len && !readExact(fd, payload.data(), (size_t)len)) break;
        if (masked) {
            for (uint64_t i = 0; i < len; ++i) payload[(size_t)i] ^= mask[i % 4];
        }
        if (opcode == 0x8) break; // close
        if (opcode == 0x9) { // ping -> pong
            std::lock_guard<std::mutex> l(sendMutex_);
            uint8_t ph[2] = {(uint8_t)(0x80 | 0xA), (uint8_t)std::min<uint64_t>(len, 125)};
            sendAll(fd, ph, 2);
            if (len) sendAll(fd, payload.data(), std::min<uint64_t>(len, 125));
            continue;
        }
        if (opcode == 0xA) continue; // pong
        if (opcode == 0x0) { // continuation
            frag.insert(frag.end(), payload.begin(), payload.end());
            if (!fin) continue;
            payload.swap(frag);
            frag.clear();
            opcode = fragOpcode;
        } else if (!fin) {
            frag = payload;
            fragOpcode = opcode;
            continue;
        }
        if (opcode == 0x1) {
            // UTF-8 JSON agent command. Handled on this client thread; the
            // host marshals scene mutations onto its render thread itself.
            std::string response;
            if (textHandler_) {
                try {
                    response = textHandler_(std::string(payload.begin(), payload.end()));
                } catch (const std::exception& e) {
                    response = std::string("{\"ok\":false,\"error\":\"") + e.what() + "\"}";
                } catch (...) {
                    response = "{\"ok\":false,\"error\":\"unknown agent error\"}";
                }
            } else if (animationTextHandler_) {
                try {
                    response = animationTextHandler_(std::string(payload.begin(), payload.end()));
                } catch (const std::exception& e) {
                    response = std::string("{\"ok\":false,\"error\":\"") + jsonEscape(e.what()) + "\"}";
                } catch (...) {
                    response = "{\"ok\":false,\"error\":\"unknown animation error\"}";
                }
            } else {
                response = "{\"ok\":false,\"error\":\"agent API unavailable\"}";
            }
            if (!response.empty()) sendText(fd, response);
            continue;
        }
        if (opcode == 0x2) {
            // Binary client frames are gzip blobs carrying the chunk protocol.
            std::vector<uint8_t> raw;
            try {
                raw = chunkproto::gzipDecompress(payload.data(), payload.size());
            } catch (...) {
                // Fall back to raw bytes (lets curl/text probes fail loudly).
                continue;
            }
            if (raw.empty()) continue;
            uint8_t type = raw[0];
            if (type == chunkproto::MSG_REQUEST_ALL) {
                sendSnapshotTo(fd);
            } else if (type == chunkproto::MSG_REQUEST_MESH) {
                // 0x02 + u64 LE chunk id; short/unknown payloads ignored.
                if (raw.size() >= 9) {
                    uint64_t id = 0;
                    for (int i = 0; i < 8; ++i)
                        id |= (uint64_t)raw[1 + i] << (8 * i);
                    sendMeshTo(fd, id);
                }
            } else if (type == chunkproto::MSG_REQUEST_ALL_MESHES) {
                // 0x03: stream one MESH_DATA per live chunk (empties skipped).
                sendAllMeshesTo(fd);
            }
            // (unknown types ignored)
        }
    }
    removeClient();
    ::close(fd);
    std::cout << "[web] ws client disconnected (fd=" << fd << ", clients=" << clientCount() << ")\n";
}
