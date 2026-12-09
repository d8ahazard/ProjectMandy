#include "../src/trainer/menu_presentation.hpp"
#include <cassert>
int main(){
    using namespace mandy;
    assert(menu_clip("abc",3)=="abc");assert(menu_clip("abcdef",5)=="ab...");
    assert(menu_clip("a\xc3\xa9zzz",5)=="a...");
    const auto lines=menu_lines("Apply selected clothing and keep the current hair and face.",24,3);
    assert(lines.size()==3&&lines[0]=="Apply selected clothing");
    assert(menu_lines("one\ntwo",20,3).size()==2);
    assert(menu_lines("abc",0,3).empty());
    assert(menu_lines("a very long explanation which must fit",12,1)[0]=="a very lo...");
}
