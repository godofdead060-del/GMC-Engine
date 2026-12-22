#include "gmc/mcp/McpProtocol.hpp"

#include <utility>
#include <istream>
#include <ostream>
#include <string>

namespace gmc::mcp {

RequestTransport MakeLineTransport(std::istream& input, std::ostream& output) {
    return [&input, &output](const Json& request) -> std::optional<Json> {
        try {
            output << request.dump() << '\n';
            output.flush();
            // JSON-RPC notifications have no response line.
            if (!request.contains("id")) return std::nullopt;
            std::string line;
            if (!std::getline(input, line)) return std::nullopt;
            return Json::parse(line);
        } catch (...) { return std::nullopt; }
    };
}

Server::Server(std::string name, std::string version)
    : name_(std::move(name)), version_(std::move(version)) {}

bool Server::RegisterTool(Tool tool) {
    if (tool.name.empty() || !tool.handler || tools_.contains(tool.name)) return false;
    if (!tool.inputSchema.is_object() || tool.inputSchema.value("type", std::string{}) != "object")
        return false;
    tools_.emplace(tool.name, std::move(tool));
    return true;
}

bool Server::RegisterResource(Resource resource) {
    if (resource.uri.empty() || !resource.read || resources_.contains(resource.uri)) return false;
    resources_.emplace(resource.uri, std::move(resource));
    return true;
}

void Server::SetApprovalHandler(ApprovalHandler approval) { approval_ = std::move(approval); }
std::size_t Server::ToolCount() const noexcept { return tools_.size(); }
std::size_t Server::ResourceCount() const noexcept { return resources_.size(); }

Json Server::Error(const Json& id, int code, std::string message) const {
    return Json{{"jsonrpc","2.0"},{"id",id},{"error",{{"code",code},{"message",std::move(message)}}}};
}
Json Server::Result(const Json& id, Json result) const {
    return Json{{"jsonrpc","2.0"},{"id",id},{"result",std::move(result)}};
}

Json Server::HandleToolsCall(const Json& id, const Json& params) {
    if (!params.is_object() || !params.contains("name") || !params["name"].is_string())
        return Error(id, -32602, "tools/call requires a tool name");
    const auto name = params["name"].get<std::string>();
    const auto it = tools_.find(name);
    if (it == tools_.end()) return Error(id, -32602, "Unknown tool: " + name);
    const Json arguments = params.value("arguments", Json::object());
    if (!arguments.is_object()) return Error(id, -32602, "Tool arguments must be an object");
    if (it->second.destructive && (!approval_ || !approval_(name, arguments)))
        return Result(id, Json{{"isError",true},{"content",Json::array({{{"type","text"},{"text","Action denied: user approval was not granted."}}})}});
    try {
        Json value = it->second.handler(arguments);
        std::string text = value.is_string() ? value.get<std::string>() : value.dump();
        return Result(id, Json{{"content",Json::array({{{"type","text"},{"text",text}}})},{"structuredContent",value},{"isError",false}});
    } catch (const std::exception& ex) {
        return Result(id, Json{{"isError",true},{"content",Json::array({{{"type","text"},{"text",std::string("Tool failed: ")+ex.what()}}})}});
    } catch (...) {
        return Result(id, Json{{"isError",true},{"content",Json::array({{{"type","text"},{"text","Tool failed with an unknown error"}}})}});
    }
}

Json Server::Handle(const Json& message) {
    if (!message.is_object() || message.value("jsonrpc", std::string{}) != "2.0" ||
        !message.contains("method") || !message["method"].is_string())
        return Error(message.is_object() ? message.value("id", Json(nullptr)) : Json(nullptr), -32600, "Invalid JSON-RPC request");
    const Json id = message.value("id", Json(nullptr));
    const bool notification = !message.contains("id");
    const auto method = message["method"].get<std::string>();
    const Json params = message.value("params", Json::object());
    if (notification) return Json(nullptr);
    if (method == "ping") return Result(id, Json::object());
    if (method == "initialize") {
        const std::string requested = params.value("protocolVersion", std::string("2024-11-05"));
        const std::string selected = (requested == "2025-03-26" || requested == "2024-11-05") ? requested : "2024-11-05";
        return Result(id, Json{{"protocolVersion",selected},
            {"capabilities",{{"tools",{{"listChanged",false}}},{"resources",{{"subscribe",false},{"listChanged",false}}}}},
            {"serverInfo",{{"name",name_},{"version",version_}}}});
    }
    if (method == "tools/list") {
        Json list = Json::array();
        for (const auto& [name, tool] : tools_) {
            list.push_back({{"name",name},{"description",tool.description},{"inputSchema",tool.inputSchema},
                {"annotations",{{"readOnlyHint",!tool.destructive},{"destructiveHint",tool.destructive}}}});
        }
        return Result(id, Json{{"tools",std::move(list)}});
    }
    if (method == "tools/call") return HandleToolsCall(id, params);
    if (method == "resources/list") {
        Json list = Json::array();
        for (const auto& [uri, resource] : resources_)
            list.push_back({{"uri",uri},{"name",resource.name},{"description",resource.description},{"mimeType",resource.mimeType}});
        return Result(id, Json{{"resources",std::move(list)}});
    }
    if (method == "resources/read") {
        const std::string uri = params.value("uri", std::string{});
        const auto it = resources_.find(uri);
        if (it == resources_.end()) return Error(id, -32602, "Unknown resource URI");
        try { return Result(id, Json{{"contents",Json::array({{{"uri",uri},{"mimeType",it->second.mimeType},{"text",it->second.read()}}})}}); }
        catch (...) { return Error(id, -32603, "Resource read failed"); }
    }
    if (method == "prompts/list") return Result(id, Json{{"prompts",Json::array()}});
    return Error(id, -32601, "Method not found: " + method);
}

Client::Client(RequestTransport transport) : transport_(std::move(transport)) {}
void Client::SetTransport(RequestTransport transport) { transport_ = std::move(transport); initialized_ = false; }
bool Client::Connected() const noexcept { return static_cast<bool>(transport_); }

std::optional<Json> Client::Request(std::string method, Json params) {
    if (!transport_) return std::nullopt;
    Json request{{"jsonrpc","2.0"},{"id",nextId_++},{"method",std::move(method)},{"params",std::move(params)}};
    try {
        auto response = transport_(request);
        if (!response || !response->is_object() || !response->contains("id") ||
            (*response)["id"] != request["id"] || response->contains("error") || !response->contains("result"))
            return std::nullopt;
        return (*response)["result"];
    } catch (...) { return std::nullopt; }
}

std::optional<Json> Client::Initialize() {
    auto result = Request("initialize", Json{{"protocolVersion","2025-03-26"},{"capabilities",Json::object()},
        {"clientInfo",{{"name","GMC Engine MCP Client"},{"version","1.0.0"}}}});
    initialized_ = result.has_value();
    if (initialized_) {
        try { (void)transport_(Json{{"jsonrpc","2.0"},{"method","notifications/initialized"}}); }
        catch (...) { initialized_ = false; return std::nullopt; }
    }
    return result;
}
std::optional<Json> Client::ListTools() { return initialized_ ? Request("tools/list") : std::nullopt; }
std::optional<Json> Client::CallTool(std::string_view name, Json arguments) {
    return initialized_ ? Request("tools/call",Json{{"name",name},{"arguments",std::move(arguments)}}) : std::nullopt;
}
std::optional<Json> Client::ListResources() { return initialized_ ? Request("resources/list") : std::nullopt; }
std::optional<Json> Client::ReadResource(std::string_view uri) {
    return initialized_ ? Request("resources/read",Json{{"uri",uri}}) : std::nullopt;
}

} // namespace gmc::mcp
