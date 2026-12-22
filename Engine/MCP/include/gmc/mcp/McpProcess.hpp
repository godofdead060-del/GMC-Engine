#pragma once

#include "gmc/mcp/McpProtocol.hpp"

#include <memory>
#include <string>
#include <vector>

namespace gmc::mcp {

// Launches an MCP stdio server without invoking a command shell.
// The executable and each argument are passed separately to the OS process API.
class StdioProcess final {
public:
    StdioProcess();
    ~StdioProcess();
    StdioProcess(const StdioProcess&) = delete;
    StdioProcess& operator=(const StdioProcess&) = delete;
    StdioProcess(StdioProcess&&) noexcept;
    StdioProcess& operator=(StdioProcess&&) noexcept;

    [[nodiscard]] bool Start(const std::string& executable, const std::vector<std::string>& arguments = {});
    [[nodiscard]] bool Running() const noexcept;
    [[nodiscard]] std::optional<Json> Request(const Json& request);
    void Stop() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gmc::mcp
