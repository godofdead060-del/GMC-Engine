#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gmc::scripting {

enum class NodeType : std::uint8_t { Constant, Add, Subtract, Multiply, Divide, Sine, Clamp01 };

struct FloatNode {
    std::uint32_t id{};
    NodeType type{NodeType::Constant};
    float value{};
    std::uint32_t inputA{};
    std::uint32_t inputB{};
};

class VisualGraph final {
public:
    bool AddNode(FloatNode node) {
        if(nodes_.contains(node.id)||!std::isfinite(node.value))return false;
        nodes_.emplace(node.id,node);
        return true;
    }
    bool RemoveNode(std::uint32_t id) {
        if(!nodes_.erase(id))return false;
        for(auto& [key,node]:nodes_){(void)key;if(node.inputA==id)node.inputA=0;if(node.inputB==id)node.inputB=0;}
        return true;
    }
    bool Connect(std::uint32_t from,std::uint32_t to,bool secondInput=false) {
        if(from==to||!nodes_.contains(from)||!nodes_.contains(to))return false;
        auto& target=nodes_.at(to);
        if(secondInput)target.inputB=from;else target.inputA=from;
        return true;
    }
    bool SetConstant(std::uint32_t id,float value) {
        auto it=nodes_.find(id);if(it==nodes_.end()||it->second.type!=NodeType::Constant||!std::isfinite(value))return false;
        it->second.value=value;return true;
    }
    [[nodiscard]] bool Evaluate(std::uint32_t outputNode,float& result) const {
        std::unordered_set<std::uint32_t> visiting;
        std::unordered_map<std::uint32_t,float> cache;
        return EvaluateNode(outputNode,result,visiting,cache);
    }
    [[nodiscard]] std::size_t Size() const noexcept { return nodes_.size(); }

private:
    std::unordered_map<std::uint32_t,FloatNode> nodes_;

    bool EvaluateNode(std::uint32_t id,float& out,std::unordered_set<std::uint32_t>& visiting,
                      std::unordered_map<std::uint32_t,float>& cache) const {
        if(const auto found=cache.find(id);found!=cache.end()){out=found->second;return true;}
        const auto it=nodes_.find(id);if(it==nodes_.end()||!visiting.insert(id).second)return false;
        const auto& node=it->second;
        float a=0.0f,b=0.0f;
        if(node.type!=NodeType::Constant&&!EvaluateNode(node.inputA,a,visiting,cache)){visiting.erase(id);return false;}
        if((node.type==NodeType::Add||node.type==NodeType::Subtract||
            node.type==NodeType::Multiply||node.type==NodeType::Divide)&&
            !EvaluateNode(node.inputB,b,visiting,cache)){visiting.erase(id);return false;}
        switch(node.type){
            case NodeType::Constant:out=node.value;break;
            case NodeType::Add:out=a+b;break;
            case NodeType::Subtract:out=a-b;break;
            case NodeType::Multiply:out=a*b;break;
            case NodeType::Divide:if(std::abs(b)<1.0e-8f){visiting.erase(id);return false;}out=a/b;break;
            case NodeType::Sine:out=std::sin(a);break;
            case NodeType::Clamp01:out=std::clamp(a,0.0f,1.0f);break;
        }
        visiting.erase(id);
        if(!std::isfinite(out))return false;
        cache.emplace(id,out);
        return true;
    }
};

} // namespace gmc::scripting
