#pragma once
#include <cstdint>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>
#include <stdexcept>

namespace gmc::ecs {
struct Entity {
    std::uint32_t index{~0u}, generation{};
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return index!=~0u; }
    friend constexpr bool operator==(Entity a,Entity b) noexcept {
        return a.index==b.index && a.generation==b.generation;
    }
};
class IStorage { public: virtual ~IStorage()=default; virtual void Erase(std::uint32_t)=0; };
template<class T> class Storage final : public IStorage {
public:
    std::unordered_map<std::uint32_t,T> values;
    void Erase(std::uint32_t id) override { values.erase(id); }
};
class Registry {
public:
    [[nodiscard]] Entity Create() {
        std::uint32_t id;
        if(free_.empty()){id=static_cast<std::uint32_t>(generations_.size());generations_.push_back(0);alive_.push_back(true);}
        else{id=free_.back();free_.pop_back();alive_[id]=true;}
        ++count_;return {id,generations_[id]};
    }
    bool Destroy(Entity e) {
        if(!Valid(e)) return false;
        for(auto& [_,s]:stores_) s->Erase(e.index);
        alive_[e.index]=false;++generations_[e.index];free_.push_back(e.index);--count_;return true;
    }
    [[nodiscard]] bool Valid(Entity e) const noexcept {
        return e.index<alive_.size() && alive_[e.index] && generations_[e.index]==e.generation;
    }
    [[nodiscard]] std::size_t Size() const noexcept { return count_; }
    [[nodiscard]] std::size_t Capacity() const noexcept { return alive_.size(); }
    [[nodiscard]] std::uint32_t GenerationAt(std::size_t index) const noexcept { return index<generations_.size()?generations_[index]:~0u; }
    [[nodiscard]] std::vector<Entity> Entities() const { std::vector<Entity> out;out.reserve(count_);for(std::uint32_t i=0;i<alive_.size();++i)if(alive_[i])out.push_back({i,generations_[i]});return out; }
    template<class T,class... Args> T& Add(Entity e,Args&&... args) {
        Require(e);auto& s=GetStorage<T>();auto [it,inserted]=s.values.try_emplace(e.index,std::forward<Args>(args)...);
        if(!inserted) throw std::logic_error("Component already exists on entity");
        return it->second;
    }
    template<class T> T* Get(Entity e) {
        if(!Valid(e)) return nullptr;auto* s=FindStorage<T>();if(!s)return nullptr;
        auto it=s->values.find(e.index);return it==s->values.end()?nullptr:&it->second;
    }
    template<class T> const T* Get(Entity e) const {
        if(!Valid(e)) return nullptr;auto* s=FindStorage<T>();if(!s)return nullptr;
        auto it=s->values.find(e.index);return it==s->values.end()?nullptr:&it->second;
    }
    template<class T> bool Remove(Entity e) {
        if(!Valid(e))return false;auto* s=FindStorage<T>();return s && s->values.erase(e.index)>0;
    }
    template<class T> bool Has(Entity e) const { return Get<T>(e)!=nullptr; }
private:
    void Require(Entity e) const { if(!Valid(e))throw std::invalid_argument("Invalid or stale entity"); }
    template<class T> Storage<T>& GetStorage() {
        const std::type_index key(typeid(T));auto it=stores_.find(key);
        if(it==stores_.end())it=stores_.emplace(key,std::make_unique<Storage<T>>()).first;
        return *static_cast<Storage<T>*>(it->second.get());
    }
    template<class T> Storage<T>* FindStorage() {
        auto it=stores_.find(std::type_index(typeid(T)));return it==stores_.end()?nullptr:static_cast<Storage<T>*>(it->second.get());
    }
    template<class T> const Storage<T>* FindStorage() const {
        auto it=stores_.find(std::type_index(typeid(T)));return it==stores_.end()?nullptr:static_cast<const Storage<T>*>(it->second.get());
    }
    std::vector<std::uint32_t> generations_;
    std::vector<bool> alive_;
    std::vector<std::uint32_t> free_;
    std::unordered_map<std::type_index,std::unique_ptr<IStorage>> stores_;
    std::size_t count_{};
};
} // namespace gmc::ecs
