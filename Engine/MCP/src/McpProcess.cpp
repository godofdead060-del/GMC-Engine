#include "gmc/mcp/McpProcess.hpp"

#include <mutex>
#include <chrono>
#include <string>
#include <utility>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <poll.h>
#endif

namespace gmc::mcp {

struct StdioProcess::Impl {
    mutable std::mutex mutex;
    bool running{false};
#ifdef _WIN32
    HANDLE process{nullptr};
    HANDLE input{nullptr};
    HANDLE output{nullptr};
#else
    pid_t process{-1};
    int input{-1};
    int output{-1};
#endif
};

StdioProcess::StdioProcess() : impl_(std::make_unique<Impl>()) {}
StdioProcess::~StdioProcess() { Stop(); }
StdioProcess::StdioProcess(StdioProcess&& other) noexcept : impl_(std::move(other.impl_)) {}
StdioProcess& StdioProcess::operator=(StdioProcess&& other) noexcept {
    if (this != &other) { Stop(); impl_ = std::move(other.impl_); }
    return *this;
}

#ifdef _WIN32
namespace {
std::string QuoteArgument(const std::string& value) {
    std::string out="\"";
    std::size_t slashes=0;
    for(char ch:value) {
        if(ch=='\\') { ++slashes; continue; }
        if(ch=='"') { out.append(slashes*2+1,'\\'); out.push_back('"'); slashes=0; continue; }
        out.append(slashes,'\\'); slashes=0; out.push_back(ch);
    }
    out.append(slashes*2,'\\'); out.push_back('"');
    return out;
}
}
#endif

bool StdioProcess::Start(const std::string& executable, const std::vector<std::string>& arguments) {
    if (!impl_ || executable.empty()) return false;
    Stop();
#ifndef _WIN32
    static std::once_flag ignoreSigpipe;
    std::call_once(ignoreSigpipe, []{ std::signal(SIGPIPE, SIG_IGN); });
#endif
#ifdef _WIN32
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    HANDLE childInputRead=nullptr, parentInputWrite=nullptr;
    HANDLE parentOutputRead=nullptr, childOutputWrite=nullptr;
    if(!CreatePipe(&childInputRead,&parentInputWrite,&security,0))return false;
    if(!SetHandleInformation(parentInputWrite,HANDLE_FLAG_INHERIT,0) ||
       !CreatePipe(&parentOutputRead,&childOutputWrite,&security,0) ||
       !SetHandleInformation(parentOutputRead,HANDLE_FLAG_INHERIT,0)) {
        CloseHandle(childInputRead);CloseHandle(parentInputWrite);
        if(parentOutputRead)CloseHandle(parentOutputRead);if(childOutputWrite)CloseHandle(childOutputWrite);
        return false;
    }
    std::string command=QuoteArgument(executable);
    for(const auto& arg:arguments)command+=" "+QuoteArgument(arg);
    STARTUPINFOA startup{};startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdInput=childInputRead;startup.hStdOutput=childOutputWrite;startup.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION info{};
    const BOOL created=CreateProcessA(nullptr,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&info);
    CloseHandle(childInputRead);CloseHandle(childOutputWrite);
    if(!created){CloseHandle(parentInputWrite);CloseHandle(parentOutputRead);return false;}
    CloseHandle(info.hThread);
    impl_->process=info.hProcess;impl_->input=parentInputWrite;impl_->output=parentOutputRead;impl_->running=true;
#else
    int toChild[2]{-1,-1},fromChild[2]{-1,-1};
    if(pipe(toChild)!=0)return false;
    if(pipe(fromChild)!=0){close(toChild[0]);close(toChild[1]);return false;}
    const pid_t pid=fork();
    if(pid<0){close(toChild[0]);close(toChild[1]);close(fromChild[0]);close(fromChild[1]);return false;}
    if(pid==0){
        dup2(toChild[0],STDIN_FILENO);dup2(fromChild[1],STDOUT_FILENO);
        close(toChild[0]);close(toChild[1]);close(fromChild[0]);close(fromChild[1]);
        std::vector<char*> argv;argv.reserve(arguments.size()+2);
        argv.push_back(const_cast<char*>(executable.c_str()));
        for(const auto& arg:arguments)argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp(executable.c_str(),argv.data());
        _exit(127);
    }
    close(toChild[0]);close(fromChild[1]);
    impl_->process=pid;impl_->input=toChild[1];impl_->output=fromChild[0];impl_->running=true;
#endif
    return true;
}

bool StdioProcess::Running() const noexcept {
    if(!impl_)return false;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->running;
}

std::optional<Json> StdioProcess::Request(const Json& request) {
    if(!impl_)return std::nullopt;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if(!impl_->running)return std::nullopt;
    const std::string line=request.dump()+"\n";
#ifdef _WIN32
    DWORD written=0;
    if(!WriteFile(impl_->input,line.data(),static_cast<DWORD>(line.size()),&written,nullptr)||written!=line.size())return std::nullopt;
    if(!request.contains("id"))return std::nullopt;
    std::string response;
    const ULONGLONG deadline=GetTickCount64()+30000;
    for(;;){
        DWORD available=0;
        while(available==0){
            if(GetTickCount64()>=deadline)return std::nullopt;
            if(!PeekNamedPipe(impl_->output,nullptr,0,nullptr,&available,nullptr))return std::nullopt;
            if(available==0)Sleep(10);
        }
        char ch{};DWORD count=0;
        if(!ReadFile(impl_->output,&ch,1,&count,nullptr)||count==0)return std::nullopt;
        if(ch=='\n')break;
        if(response.size()>=4u*1024u*1024u)return std::nullopt;
        response.push_back(ch);
    }
#else
    std::size_t offset=0;
    while(offset<line.size()){
        const auto count=write(impl_->input,line.data()+offset,line.size()-offset);
        if(count<0){if(errno==EINTR)continue;return std::nullopt;}
        offset+=static_cast<std::size_t>(count);
    }
    if(!request.contains("id"))return std::nullopt;
    std::string response;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    for(;;){
        pollfd descriptor{impl_->output,POLLIN,0};
        const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-std::chrono::steady_clock::now()).count();
        if(remaining<=0)return std::nullopt;
        const int ready=poll(&descriptor,1,static_cast<int>(remaining));
        if(ready<0){if(errno==EINTR)continue;return std::nullopt;}
        if(ready==0)return std::nullopt;
        char ch{};const auto count=read(impl_->output,&ch,1);
        if(count<0){if(errno==EINTR)continue;return std::nullopt;}
        if(count==0)return std::nullopt;
        if(ch=='\n')break;
        if(response.size()>=4u*1024u*1024u)return std::nullopt;
        response.push_back(ch);
    }
#endif
    try{return Json::parse(response);}catch(...){return std::nullopt;}
}

void StdioProcess::Stop() noexcept {
    if(!impl_)return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
#ifdef _WIN32
    if(impl_->input){CloseHandle(impl_->input);impl_->input=nullptr;}
    if(impl_->output){CloseHandle(impl_->output);impl_->output=nullptr;}
    if(impl_->process){
        if(WaitForSingleObject(impl_->process,1000)==WAIT_TIMEOUT){TerminateProcess(impl_->process,1);WaitForSingleObject(impl_->process,1000);}
        CloseHandle(impl_->process);impl_->process=nullptr;
    }
#else
    if(impl_->input>=0){close(impl_->input);impl_->input=-1;}
    if(impl_->output>=0){close(impl_->output);impl_->output=-1;}
    if(impl_->process>0){
        int status=0;
        pid_t result=waitpid(impl_->process,&status,WNOHANG);
        if(result==0){kill(impl_->process,SIGTERM);waitpid(impl_->process,&status,0);}
        impl_->process=-1;
    }
#endif
    impl_->running=false;
}

} // namespace gmc::mcp
