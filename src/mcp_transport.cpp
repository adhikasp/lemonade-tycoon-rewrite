#include "mcp_transport.h"
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>

namespace lt::mcp {
namespace {
constexpr std::size_t maxLine = 64 * 1024;
constexpr std::size_t maxClients = 8;
using Clock = std::chrono::steady_clock;
constexpr auto deadline = std::chrono::seconds(5);

class Fd {
public:
    explicit Fd(int fd = -1) : fd_(fd) {}
    ~Fd() { if (fd_ >= 0) close(fd_); }
    Fd(Fd&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Fd& operator=(Fd&& other) noexcept { std::swap(fd_, other.fd_); return *this; }
    int get() const { return fd_; }
    explicit operator bool() const { return fd_ >= 0; }
private:
    int fd_;
};

std::filesystem::path fallbackDir() {
    return std::filesystem::path("/tmp") / ("lemonade-tycoon-" + std::to_string(geteuid()));
}
bool address(const std::filesystem::path& path, sockaddr_un& value) {
    const auto s = path.string();
    if (!path.is_absolute() || s.size() >= sizeof(value.sun_path)) return false;
    value.sun_family = AF_UNIX;
    std::memcpy(value.sun_path, s.c_str(), s.size() + 1);
    return true;
}
bool privateDir(const std::filesystem::path& path) {
    struct stat st{};
    return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
           st.st_uid == geteuid() && (st.st_mode & 0077) == 0;
}
bool sameUser(int fd) {
    ucred cred{};
    socklen_t len = sizeof(cred);
    return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) == 0 && cred.uid == geteuid();
}
bool boundedLine(std::istream& in, std::string& line) {
    line.clear();
    for (char c; in.get(c);) {
        if (c == '\n') return true;
        if (line.size() == maxLine) { in.setstate(std::ios::failbit); return false; }
        line.push_back(c);
    }
    return in.eof() && !line.empty();
}
}

std::filesystem::path defaultSocket() {
    if (const char* env = std::getenv("LT_MCP_SOCKET"); env && *env) return env;
    if (const char* dir = std::getenv("XDG_RUNTIME_DIR"); dir && *dir)
        return std::filesystem::path(dir) / "lemonade-tycoon.sock";
    return fallbackDir() / "game.sock";
}

struct LocalServer::Impl {
    struct Client {
        Fd fd;
        Clock::time_point expires;
        std::string input, output;
        std::size_t sent = 0;
    };
    Handler handler;
    Fd listener, lock;
    std::filesystem::path bound;
    std::vector<Client> clients;
    ~Impl() { if (!bound.empty()) unlink(bound.c_str()); }

    bool step(Client& c, Clock::time_point now) {
        if (now >= c.expires) return false;
        if (c.output.empty()) {
            std::array<char, 4096> buf{};
            const auto n = recv(c.fd.get(), buf.data(), buf.size(), 0);
            if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
            if (n == 0) return false;
            c.input.append(buf.data(), static_cast<std::size_t>(n));
            const auto end = c.input.find('\n');
            if (end == std::string::npos) return c.input.size() <= maxLine;
            if (end > maxLine) return false;
            c.output = handler(std::string_view(c.input).substr(0, end));
            if (c.output.empty() || c.output.size() > maxLine) return false;
            c.output.push_back('\n');
        }
        const auto n = send(c.fd.get(), c.output.data() + c.sent, c.output.size() - c.sent, MSG_NOSIGNAL);
        if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
        c.sent += static_cast<std::size_t>(n);
        return n > 0 && c.sent < c.output.size();
    }
};

LocalServer::LocalServer() = default;
LocalServer::~LocalServer() = default;

bool LocalServer::start(const std::filesystem::path& path, Handler handler, std::string& error) {
    if (impl_) { error = "already listening"; return false; }
    sockaddr_un addr{};
    if (!address(path, addr)) { error = "socket must be a short absolute Unix path"; return false; }
    const auto parent = path.parent_path();
    if (parent == fallbackDir() && mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST) {
        error = "could not create private runtime directory"; return false;
    }
    if (!privateDir(parent)) { error = "socket directory must be private (0700) and owned by you"; return false; }
    auto server = std::make_unique<Impl>();
    server->lock = Fd(open((path.string() + ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600));
    struct stat st{};
    if (!server->lock || fstat(server->lock.get(), &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != geteuid() || flock(server->lock.get(), LOCK_EX | LOCK_NB) != 0) {
        error = "another instance owns the socket, or its lock is unsafe"; return false;
    }
    if (lstat(path.c_str(), &st) == 0) {
        if (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || unlink(path.c_str()) != 0) {
            error = "unsafe existing socket path"; return false;
        }
    } else if (errno != ENOENT) { error = "could not inspect socket path"; return false; }
    server->listener = Fd(socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!server->listener || bind(server->listener.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        error = std::strerror(errno); return false;
    }
    server->bound = path;
    if (chmod(path.c_str(), 0600) != 0 || listen(server->listener.get(), static_cast<int>(maxClients)) != 0) {
        error = std::strerror(errno); return false;
    }
    server->handler = std::move(handler);
    impl_ = std::move(server);
    return true;
}

void LocalServer::poll() {
    if (!impl_) return;
    const auto now = Clock::now();
    for (std::size_t i = 0; i < maxClients && impl_->clients.size() < maxClients; ++i) {
        Fd fd(accept4(impl_->listener.get(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
        if (!fd) break;
        if (sameUser(fd.get())) impl_->clients.push_back({std::move(fd), now + deadline, {}, {}, 0});
    }
    std::erase_if(impl_->clients, [&](auto& c) { return !impl_->step(c, now); });
}

int stdioBridge(const std::filesystem::path& path) {
    sockaddr_un addr{};
    if (!address(path, addr) || !privateDir(path.parent_path())) {
        std::cerr << "Lemonade MCP: invalid or non-private socket directory\n";
        return 1;
    }
    std::string line;
    while (boundedLine(std::cin, line)) {
        Fd fd(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
        const timeval timeout{deadline.count(), 0};
        if (!fd || setsockopt(fd.get(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) ||
            setsockopt(fd.get(), SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) ||
            connect(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || !sameUser(fd.get())) {
            std::cerr << "Lemonade MCP: cannot connect to the running game at " << path << '\n';
            return 1;
        }
        line.push_back('\n');
        std::size_t sent = 0;
        while (sent < line.size()) {
            const auto n = send(fd.get(), line.data() + sent, line.size() - sent, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { std::cerr << "Lemonade MCP: request failed\n"; return 1; }
            sent += static_cast<std::size_t>(n);
        }
        std::string response;
        std::array<char, 4096> buf{};
        while (true) {
            const auto n = recv(fd.get(), buf.data(), buf.size(), 0);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { std::cerr << "Lemonade MCP: game did not respond\n"; return 1; }
            if (n == 0) break;
            response.append(buf.data(), static_cast<std::size_t>(n));
            if (response.size() > maxLine + 1) return 1;
        }
        if (!response.empty()) std::cout << response << std::flush;
    }
    return std::cin.eof() ? 0 : 1;
}
}
