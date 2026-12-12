#pragma once
#include <functional>
#include <memory>
#include <utility>
#include <typeindex>
#include <unordered_map>
#include <vector>
namespace gmc {
class EventBus {
    struct ChannelBase{virtual ~ChannelBase()=default;};
    template<class T>struct Channel final:ChannelBase{std::vector<std::function<void(const T&)>> listeners;};
public:
    template<class T,class F>void Subscribe(F&& fn){Get<T>().listeners.emplace_back(std::forward<F>(fn));}
    template<class T>void Publish(const T& event)const{
        auto it=channels_.find(std::type_index(typeid(T)));if(it==channels_.end())return;
        for(const auto& listener:static_cast<const Channel<T>&>(*it->second).listeners)listener(event);
    }
    void Clear(){channels_.clear();}
private:
    template<class T>Channel<T>& Get(){auto key=std::type_index(typeid(T));auto it=channels_.find(key);if(it==channels_.end())it=channels_.emplace(key,std::make_unique<Channel<T>>()).first;return static_cast<Channel<T>&>(*it->second);}
    std::unordered_map<std::type_index,std::unique_ptr<ChannelBase>>channels_;
};
}
