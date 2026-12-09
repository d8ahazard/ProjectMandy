// Original synthetic presentation fixtures. No game catalogue or native calls.
#include "../src/trainer/feature_catalogue.hpp"
#include "../src/trainer/wardrobe_model.hpp"
#include <iostream>
#include <stdexcept>
namespace {unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}}
int main(){try{using namespace mandy;
    check(readable_item_name("Weapon 0x12345678","weapon",51)=="Unidentified weapon 51","unknown weapon is not a memory label");
    check(readable_item_name("12345678","weapon",3)=="Unidentified weapon 3","bare hash fallback");
    check(readable_item_name("0X12345678","weapon",4)=="Unidentified weapon 4","upper-case hash fallback");
    check(readable_item_name("Armor garment 0x12345678 / 0x44E21C90","body armor",2)=="Unidentified body armor 2","unknown armor variant");
    check(readable_item_name("Red / Black Hoodie","hoodie",4)=="Red / Black Hoodie","color slash preserved");
    check(readable_item_name("Metal / Polymer","weapon",2)=="Metal / Polymer","material slash preserved");
    check(readable_item_name("Red / Black Hoodie / 0x12345678","hoodie",4)=="Red / Black Hoodie","debug suffix alone removed");
    FeatureCatalogue data;check(data.load(R"({"version":1,"build":1794606036,"entries":[{"kind":"weapon","key":"0x1","label":"Weapon 0x00000001","category":"registered_weapon","source":"fixture"},{"kind":"weapon","key":"0x2","label":"Pistol / 0x12345678","category":"registered_weapon","source":"fixture"},{"kind":"weapon","key":"0x3","label":"Synthetic internal name","label_basis":"exact weapon-spec name/hash match","category":"registered_weapon","source":"fixture"},{"kind":"armor","key":"0x4","state":"0x44","label":"Armor garment 0x00000004 / 0x00000044","category":"armortorso","source":"fixture"}]})"),"legacy private catalog accepted");
    check(data.at(CatalogueKind::Weapon,0)->label=="Unidentified weapon 1"&&data.at(CatalogueKind::Weapon,0)->label_basis=="unresolved","unresolved name evidence remains explicit");
    check(data.at(CatalogueKind::Weapon,0)->key==1&&data.at(CatalogueKind::Weapon,0)->debug_label=="Weapon 0x00000001","original diagnostic label and runtime key remain intact");
    check(data.at(CatalogueKind::Weapon,1)->label=="Pistol"&&data.at(CatalogueKind::Weapon,1)->label_basis=="supplied metadata name; localization unverified","named prefix is not misclassified as unresolved");
    check(data.at(CatalogueKind::Weapon,2)->label=="Synthetic internal name"&&data.at(CatalogueKind::Weapon,2)->label_basis=="exact weapon-spec name/hash match","internal-name confidence is retained");
    check(data.at(CatalogueKind::Armor,0)->label=="Unidentified body armor 1"&&data.at(CatalogueKind::Armor,0)->state==0x44,"per-kind ordinal and state remain correct");
    WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Available;reply.catalog_id="fixture";reply.total_items=1;reply.caps.browse=true;
    reply.categories={{"shoes","Shoes",WardrobeKind::Clothing}};reply.items={{"original-id","shoes","0x12345678 / 0x44E21C90",WardrobeBodyTag::Any,true,false,false,true}};reply.items[0].key=0x12345678;reply.items[0].state=0x44e21c90;
    WardrobeModel wardrobe([&](const auto&){return reply;});check(wardrobe.request(WardrobeOperation::Catalog).ok,"scene fixture accepted");
    check(wardrobe.item()&&wardrobe.item()->label=="Unidentified Shoes 1","verified category improves unknown clothing label");
    check(wardrobe.item()->key==0x12345678&&wardrobe.item()->state==0x44e21c90&&wardrobe.item()->id=="original-id"&&wardrobe.item()->compatible,"presentation does not alter authority or fit metadata");
    reply.items[0].label="Red / Black Shoes";wardrobe.request(WardrobeOperation::Catalog);check(wardrobe.item()->label=="Red / Black Shoes","wardrobe natural name preserved");
    reply.categories[0].label="0x12345678";reply.items[0].label="Kit 0x12345678";wardrobe.request(WardrobeOperation::Catalog);check(wardrobe.item()->label=="Unidentified clothing 1"&&wardrobe.category()->label=="Unidentified category 1","unknown category does not leak hashes into normal labels");
    std::cout<<checks<<" display-name checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
