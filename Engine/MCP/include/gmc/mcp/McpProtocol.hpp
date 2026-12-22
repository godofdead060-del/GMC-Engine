#pragma once

#include <functional>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace gmc::mcp {

using Json = nlohmann::json;
using ToolHandler = std::function<Json(const Json&)>;
using ApprovalHandler = std::function<bool(std::string_view, const Json&)>;
using RequestTransport = std::function<std::optional<Json>(const Json&)>;\n\n// Newline-delimited JSON-RPC transport for MCP stdio subprocess pipes.\n[[nodiscard]] RequestTransport MakeLineTransport(std::istream& input, std::ostream& output);

struct Tool {
    std::string name;
    std::string description;
    Json inputSchema{Json::object({{"type","object"},{"properties",Json::object()}})};
    bool destructive{false};
    ToolHandler handler;
};

struct Resource {
    std::string uri;
    std::string name;
    std::string description;
    std::string mimeType{"text/plain"};
    std::function<std::string()> read;
};

// MCP JSON-RPC 2.0 server core. The host supplies the transport and approval UI.
class Server final {
public:
    explicit Server(std::string name = "GMC Engine", std::string version = "1.0.0");
    bool RegisterTool(Tool tool);
    bool RegisterResource(Resource resource);
    void SetApprovalHandler(ApprovalHandler approval);
    [[nodiscard]] Json Handle(const Json& message);
    [[nodiscard]] std::size_t ToolCount() const noexcept;
    [[nodiscard]] std::size_t ResourceCount() const noexcept;

private:
    Json Error(const Json& id, int code, std::string message) const;
    Json Result(const Json& id, Json result) const;
    Json HandleToolsCall(const Json& id, const Json& params);
    std::string name_;
    std::string version_;
    std::map<std::string, Tool, std::less<>> tools_;
    std::map<std::string, Resource, std::less<>> resources_;
    ApprovalHandler approval_;
};

// MCP client core. A stdio, socket, or in-process transport can be attached by the host.
class Client final {
public:
    explicit Client(RequestTransport transport = {});
    void SetTransport(RequestTransport transport);
    [[nodiscard]] bool Connected() const noexcept;
    [[nodiscard]] std::optional<Json> Initialize();
    [[nodiscard]] std::optional<Json> ListTools();
    [[nodiscard]] std::optional<Json> CallTool(std::string_view name, Json arguments = Json::object());
    [[nodiscard]] std::optional<Json> ListResources();
    [[nodiscard]] std::optional<Json> ReadResource(std::string_view uri);

private:
    [[nodiscard]] std::optional<Json> Request(std::string method, Json params = Json::object());
    RequestTransport transport_;
    std::int64_t nextId_{1};
    bool initialized_{false};
};

} // namespace gmc::mcp
