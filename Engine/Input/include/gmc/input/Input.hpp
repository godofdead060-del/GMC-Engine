#pragma once
#include <cstdint>
#include <queue>
#include <utility>
namespace gmc::input {
enum class EventType : std::uint8_t { KeyDown,KeyUp,TouchDown,TouchMove,TouchUp };
struct Event { EventType type{};std::int32_t code{};float x{},y{}; };
class EventQueue {
public:
    void Push(Event e){events_.push(std::move(e));}
    [[nodiscard]] bool Poll(Event& out){
        if(events_.empty())return false;out=events_.front();events_.pop();return true;
    }
    [[nodiscard]] bool Empty() const noexcept{return events_.empty();}
    void Clear() noexcept{while(!events_.empty())events_.pop();}
private: std::queue<Event> events_;
};
} // namespace gmc::input
