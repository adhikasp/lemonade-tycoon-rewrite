#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace lt::mcp {
std::filesystem::path defaultSocket();

// Poll on the SDL thread so MCP actions and mouse input share one game state.
class LocalServer {
public:
    using Handler = std::function<std::string(std::string_view)>;
    LocalServer();
    ~LocalServer();
    LocalServer(const LocalServer&) = delete;
    LocalServer& operator=(const LocalServer&) = delete;
    [[nodiscard]] bool start(const std::filesystem::path&, Handler, std::string& error);
    void poll();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// A stdio server front door for clients that spawn local MCP subprocesses.
int stdioBridge(const std::filesystem::path&);
}
