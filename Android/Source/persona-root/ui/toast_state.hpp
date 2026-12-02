#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace persona::toast_motion {
// Every flash queues its own clear. React only remounts the pop when a
// message was absent; even an old timer is allowed to clear a newer message.
class State {
    std::vector<double> due_;
public:
    enum class Message { None, ThemeChanged, AllReset };
    static constexpr double lifetime=1300;
    Message message() const {return message_;}
    double age(double now) const {return now-mounted_at_;}
    void flash(Message message,double now){
        if(message_==Message::None)mounted_at_=now;
        message_=message;
        due_.push_back(now+lifetime);
    }
    void advance(double now){
        // On the locked browser the toast is still presented at elapsed
        // 1300 ms and cleared on the first sampled time strictly after it.
        if(std::erase_if(due_,[&](double due){return now-due>1e-8;}))message_=Message::None;
    }
private:
    Message message_=Message::None;
    double mounted_at_=0;
};
}
