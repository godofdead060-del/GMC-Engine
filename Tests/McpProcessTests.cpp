#include "gmc/mcp/McpProcess.hpp"

#include <cassert>
#include <iostream>

int main(int argc, char** argv) {
    assert(argc >= 2);
    gmc::mcp::StdioProcess process;
    assert(process.Start(argv[1], {}));
    assert(process.Running());
    gmc::mcp::Client client([&](const gmc::mcp::Json& request){return process.Request(request);});
    const auto initialized=client.Initialize();
    assert(initialized && initialized->at("serverInfo").at("name")=="GMC Engine Workspace MCP");
    const auto tools=client.ListTools();
    assert(tools && tools->at("tools").size()>=3);
    const auto info=client.CallTool("gmc.engine.info");
    assert(info && info->at("structuredContent").at("name")=="GMC Engine");
    process.Stop();
    assert(!process.Running());
    std::cout << "GMC MCP stdio process tests passed\n";
}
