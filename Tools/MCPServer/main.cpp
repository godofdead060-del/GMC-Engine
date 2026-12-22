#include "gmc/mcp/McpProtocol.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
using gmc::mcp::Json;

namespace {
bool IsWithin(const fs::path& root, const fs::path& candidate) {
    auto r=root.begin(), c=candidate.begin();
    for(;r!=root.end();++r,++c) if(c==candidate.end() || *r!=*c) return false;
    return true;
}

Json MakeServer() {
    const fs::path root=fs::weakly_canonical(fs::current_path());
    gmc::mcp::Server server("GMC Engine Workspace MCP", "1.0.0");
    server.RegisterTool({"gmc.engine.info","Return GMC Engine MCP server and workspace information",
        Json{{"type","object"},{"properties",Json::object()}},false,
        [root](const Json&){return Json{{"name","GMC Engine"},{"mcpServer","ready"},
            {"workspace",root.generic_string()},{"access","read-only workspace inspection"}};}});
    server.RegisterTool({"gmc.workspace.list_files","List files under a workspace-relative directory (maximum 500 entries)",
        Json{{"type","object"},{"properties",{{"path",{{"type","string"},{"description","Workspace-relative directory; use . for root"}}}}}},
             {"required",{"path"}}},false,
        [root](const Json& args){
            const fs::path relative=args.at("path").get<std::string>();
            if(relative.is_absolute()) throw std::runtime_error("Absolute paths are not allowed");
            const fs::path target=fs::weakly_canonical(root/relative);
            if(!IsWithin(root,target)||!fs::is_directory(target)) throw std::runtime_error("Directory is outside the workspace or does not exist");
            Json entries=Json::array(); std::error_code ec;
            for(fs::recursive_directory_iterator it(target,fs::directory_options::skip_permission_denied,ec),end;
                it!=end&&entries.size()<500;it.increment(ec)){
                if(ec){ec.clear();continue;}
                if(it.depth()>8){it.disable_recursion_pending();continue;}
                const auto resolved=fs::weakly_canonical(it->path(),ec);
                if(ec||!IsWithin(root,resolved)){it.disable_recursion_pending();ec.clear();continue;}
                entries.push_back({{"path",fs::relative(it->path(),root).generic_string()},
                    {"type",it->is_directory()?"directory":"file"}});
            }
            return Json{{"entries",std::move(entries)},{"truncated",entries.size()>=500}};
        }});
    server.RegisterTool({"gmc.workspace.read_text","Read a UTF-8 text file in the workspace (maximum 256 KiB)",
        Json{{"type","object"},{"properties",{{"path",{{"type","string"}}}}},{"required",{"path"}}},false,
        [root](const Json& args){
            const fs::path relative=args.at("path").get<std::string>();
            if(relative.is_absolute()) throw std::runtime_error("Absolute paths are not allowed");
            const fs::path target=fs::weakly_canonical(root/relative);
            if(!IsWithin(root,target)||!fs::is_regular_file(target)) throw std::runtime_error("File is outside the workspace or does not exist");
            const auto size=fs::file_size(target);
            if(size>256u*1024u) throw std::runtime_error("File exceeds 256 KiB read limit");
            std::ifstream input(target,std::ios::binary);
            if(!input) throw std::runtime_error("Unable to open file");
            std::string data((std::istreambuf_iterator<char>(input)),{});
            return Json{{"path",fs::relative(target,root).generic_string()},{"text",std::move(data)}};
        }});
    return server.Handle(Json{{"jsonrpc","2.0"},{"id",0},{"method","tools/list"}})["result"];
}

} // namespace

int main() {
    const fs::path root=fs::weakly_canonical(fs::current_path());
    gmc::mcp::Server server("GMC Engine Workspace MCP","1.0.0");
    server.RegisterTool({"gmc.engine.info","Return GMC Engine MCP server and workspace information",
        Json{{"type","object"},{"properties",Json::object()}},false,
        [root](const Json&){return Json{{"name","GMC Engine"},{"mcpServer","ready"},
            {"workspace",root.generic_string()},{"access","read-only workspace inspection"}};}});
    server.RegisterTool({"gmc.workspace.list_files","List files under a workspace-relative directory (maximum 500 entries)",
        Json{{"type","object"},{"properties",{{"path",{{"type","string"}}}}},{"required",{"path"}}},false,
        [root](const Json& args){
            const fs::path relative=args.at("path").get<std::string>();
            if(relative.is_absolute()) throw std::runtime_error("Absolute paths are not allowed");
            const fs::path target=fs::weakly_canonical(root/relative);
            if(!IsWithin(root,target)||!fs::is_directory(target)) throw std::runtime_error("Directory is outside the workspace or missing");
            Json entries=Json::array();std::error_code ec;
            for(fs::recursive_directory_iterator it(target,fs::directory_options::skip_permission_denied,ec),end;
                it!=end&&entries.size()<500;it.increment(ec)){
                if(ec){ec.clear();continue;}
                if(it.depth()>8){it.disable_recursion_pending();continue;}
                const auto resolved=fs::weakly_canonical(it->path(),ec);
                if(ec||!IsWithin(root,resolved)){it.disable_recursion_pending();ec.clear();continue;}
                entries.push_back({{"path",fs::relative(it->path(),root).generic_string()},
                    {"type",it->is_directory()?"directory":"file"}});
            }
            const bool truncated=entries.size()>=500;
            return Json{{"entries",std::move(entries)},{"truncated",truncated}};
        }});
    server.RegisterTool({"gmc.workspace.read_text","Read a UTF-8 text file in the workspace (maximum 256 KiB)",
        Json{{"type","object"},{"properties",{{"path",{{"type","string"}}}}},{"required",{"path"}}},false,
        [root](const Json& args){
            const fs::path relative=args.at("path").get<std::string>();
            if(relative.is_absolute()) throw std::runtime_error("Absolute paths are not allowed");
            const fs::path target=fs::weakly_canonical(root/relative);
            if(!IsWithin(root,target)||!fs::is_regular_file(target)) throw std::runtime_error("File is outside the workspace or missing");
            if(fs::file_size(target)>256u*1024u) throw std::runtime_error("File exceeds 256 KiB read limit");
            std::ifstream input(target,std::ios::binary);
            if(!input) throw std::runtime_error("Unable to open file");
            return Json{{"path",fs::relative(target,root).generic_string()},
                {"text",std::string((std::istreambuf_iterator<char>(input)),{})}};
        }});

    std::string line;
    while(std::getline(std::cin,line)) {
        if(line.empty()) continue;
        Json request;
        try { request=Json::parse(line); }
        catch(...) { std::cout<<Json{{"jsonrpc","2.0"},{"id",nullptr},
            {"error",{{"code",-32700},{"message","Parse error"}}}}.dump()<<std::endl; continue; }
        Json response=server.Handle(request);
        if(!response.is_null()) std::cout<<response.dump()<<std::endl;
    }
    return 0;
}
