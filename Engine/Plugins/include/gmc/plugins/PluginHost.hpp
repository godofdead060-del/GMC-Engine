#pragma once
#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gmc::plugins {

class IPlugin {
public:
    virtual ~IPlugin() = default;
    [[nodiscard]] virtual std::string_view Name() const noexcept = 0;
    virtual bool OnLoad() = 0;
    virtual void OnUpdate(float deltaSeconds) = 0;
    virtual void OnUnload() noexcept = 0;
};

class PluginHost final {
public:
    bool Register(std::unique_ptr<IPlugin> plugin) {
        if(!plugin||plugin->Name().empty()||Find(plugin->Name()))return false;
        entries_.push_back({std::move(plugin),false});
        return true;
    }

    bool LoadAll() {
        bool success=true;
        for(auto& entry:entries_){
            if(entry.loaded)continue;
            try{entry.loaded=entry.plugin->OnLoad();}
            catch(...){entry.loaded=false;}
            success=success&&entry.loaded;
        }
        return success;
    }

    void Update(float deltaSeconds) {
        if(deltaSeconds<0.0f)return;
        for(auto& entry:entries_)if(entry.loaded){
            try{entry.plugin->OnUpdate(deltaSeconds);}catch(...){}
        }
    }

    void UnloadAll() noexcept {
        for(auto it=entries_.rbegin();it!=entries_.rend();++it)if(it->loaded){
            it->plugin->OnUnload();it->loaded=false;
        }
    }

    [[nodiscard]] std::size_t Size() const noexcept { return entries_.size(); }
    [[nodiscard]] bool IsLoaded(std::string_view name) const noexcept {
        const auto* entry=Find(name);return entry&&entry->loaded;
    }

private:
    struct Entry { std::unique_ptr<IPlugin> plugin; bool loaded{}; };
    std::vector<Entry> entries_;

    Entry* Find(std::string_view name) noexcept {
        const auto it=std::find_if(entries_.begin(),entries_.end(),
            [&](const Entry& e){return e.plugin->Name()==name;});
        return it==entries_.end()?nullptr:&*it;
    }
    const Entry* Find(std::string_view name) const noexcept {
        const auto it=std::find_if(entries_.begin(),entries_.end(),
            [&](const Entry& e){return e.plugin->Name()==name;});
        return it==entries_.end()?nullptr:&*it;
    }
};

} // namespace gmc::plugins
