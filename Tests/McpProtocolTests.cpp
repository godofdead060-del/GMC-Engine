#include "gmc/mcp/McpProtocol.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace gmc::mcp;
    Server server;
    assert(server.RegisterTool({"gmc.echo","Return the supplied value",
        Json{{"type","object"},{"properties",{{"value",{{"type","string"}}}}},{"required",{"value"}}},
        false,[](const Json& args){return Json{{"echo",args.at("value")}};}}));
    assert(!server.RegisterTool({"gmc.echo","duplicate",Json{{"type","object"}},false,[](const Json&){return Json{};}}));
    assert(server.RegisterTool({"gmc.delete","Destructive test",Json{{"type","object"}},true,[](const Json&){return Json{{"deleted",true}};}}));
    assert(server.RegisterResource({"gmc://status","Engine status","Status test resource","application/json",[]{return std::string("{\"ready\":true}");}}));

    auto init=server.Handle(Json{{"jsonrpc","2.0"},{"id",1},{"method","initialize"},{"params",{{"protocolVersion","2025-03-26"}}}});
    assert(init["result"]["protocolVersion"]=="2025-03-26");
    auto list=server.Handle(Json{{"jsonrpc","2.0"},{"id",2},{"method","tools/list"}});
    assert(list["result"]["tools"].size()==2);
    auto denied=server.Handle(Json{{"jsonrpc","2.0"},{"id",3},{"method","tools/call"},{"params",{{"name","gmc.delete"},{"arguments",Json::object()}}}});
    assert(denied["result"]["isError"]==true);
    server.SetApprovalHandler([](std::string_view,const Json&){return true;});
    auto allowed=server.Handle(Json{{"jsonrpc","2.0"},{"id",4},{"method","tools/call"},{"params",{{"name","gmc.delete"},{"arguments",Json::object()}}}});
    assert(allowed["result"]["structuredContent"]["deleted"]==true);
    auto resource=server.Handle(Json{{"jsonrpc","2.0"},{"id",5},{"method","resources/read"},{"params",{{"uri","gmc://status"}}}});
    assert(resource["result"]["contents"][0]["text"]=="{\"ready\":true}");

    Client client([&](const Json& request){return server.Handle(request);});
    assert(client.Initialize().has_value());
    assert(client.ListTools()->at("tools").size()==2);
    assert(client.CallTool("gmc.echo",Json{{"value","MCP"}})->at("structuredContent")["echo"]=="MCP");
    assert(client.ReadResource("gmc://status").has_value());
    std::cout << "GMC MCP protocol tests passed\n";
}
