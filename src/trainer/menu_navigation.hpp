// Original renderer-independent page stack; no input hooks or gameplay calls.
#pragma once
#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace mandy {
class MenuNavigation {
public:
    struct Frame {
        std::string page{"root"},selected;
        std::size_t cursor{};
        // Only a backend with an actual independently scrolled viewport sets
        // this. Legacy F4 derives its first row from cursor and leaves it empty.
        std::optional<std::size_t> first_visible;
    };
    static constexpr std::size_t max_depth=32;
    Frame& current(){return current_;}
    const Frame& current()const{return current_;}
    const std::vector<Frame>& parents()const{return parents_;}
    std::size_t depth()const{return parents_.size();}
    bool open(std::string page){
        if(page.empty()||page.size()>160)return false;
        if(page==current_.page)return true;
        if(parents_.size()>=max_depth)return false;
        parents_.push_back(current_);current_=Frame{std::move(page)};return true;
    }
    bool back(){if(parents_.empty())return false;current_=std::move(parents_.back());parents_.pop_back();return true;}
    bool ancestor(const std::string& page){
        for(std::size_t i=parents_.size();i>0;--i)if(parents_[i-1].page==page){current_=parents_[i-1];parents_.resize(i-1);return true;}
        return false;
    }
    bool route(std::vector<Frame> route){
        if(route.empty()||route.size()>max_depth+1||route.front().page!="root")return false;
        std::set<std::string> seen;
        for(const auto& frame:route)if(frame.page.empty()||frame.page.size()>160||!seen.insert(frame.page).second)return false;
        current_=std::move(route.back());route.pop_back();parents_=std::move(route);return true;
    }
    void reconcile(const std::vector<std::string>& actions){
        reconcile(actions.size(),[&](std::size_t index){return std::string_view(actions[index]);});
    }
    template<class ActionAt>void reconcile(std::size_t count,ActionAt action){
        if(!count){current_.cursor=0;current_.selected.clear();if(current_.first_visible)current_.first_visible=0;return;}
        std::size_t found=count;for(std::size_t i=0;i<count;++i)if(action(i)==current_.selected){found=i;break;}
        current_.cursor=found<count?found:std::min(current_.cursor,count-1);
        current_.selected=action(current_.cursor);
        if(current_.first_visible)*current_.first_visible=std::min(*current_.first_visible,current_.cursor);
    }
private:
    Frame current_;
    std::vector<Frame> parents_;
};
}
