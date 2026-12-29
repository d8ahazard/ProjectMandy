// Original keyboard-movable, bounded normalized addon pane. No game state.
#pragma once
#include "json.hpp"
#include <algorithm>
#include <cmath>
namespace mandy {
struct MenuLayout {
    static constexpr float default_x=.175f,default_y=.01f;
    float x{default_x},y{default_y};
    static constexpr float width=.40f,max_height=.665f;
    // Temporary wardrobe dock. Never overwrite the normal F4 position.
    static constexpr float wardrobe_width=.30f;
    static constexpr float dock(bool left){return left?.012f:1.f-wardrobe_width-.012f;}
    void reset(){x=default_x;y=default_y;}
    bool load(const json::Value& value){
        const auto* schema=value.get("schema"),*a=value.get("x"),*b=value.get("y");
        if(!schema||schema->number()!=1||!a||!b||!std::holds_alternative<double>(a->data)||!std::holds_alternative<double>(b->data))return false;
        const auto left=a->number(),top=b->number();
        if(!std::isfinite(left)||!std::isfinite(top))return false;
        x=static_cast<float>(left);y=static_cast<float>(top);clamp();return true;
    }
    void move(int dx,int dy){x+=static_cast<float>(dx)*.015f;y+=static_cast<float>(dy)*.015f;clamp();}
    json::Value save()const{return json::Value::Object{{"schema",1},{"x",static_cast<double>(x)},{"y",static_cast<double>(y)}};}
private:
    void clamp(){x=std::clamp(x,.01f,1.f-width-.01f);y=std::clamp(y,.01f,1.f-max_height-.01f);}
};
}
