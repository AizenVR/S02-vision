#include "../src/ui/menu_search.hpp"
#include <cassert>
#include <string>
int main() {
    using namespace ui::menu_search;
    assert(std::string(subpages[0][0]) == "AIMBOT");
    assert(std::string(subpages[0][1]) == "SILENTAIM");
    assert(std::string(subpages[0][2]) == "RECOIL");
    auto find_entry=[](const char* label,int tab,int subtab) {
        for (const auto& item:entries)
            if(std::string(item.label)==label && item.tab==tab && item.subtab==subtab)
                return true;
        return false;
    };
    assert(find_entry("Enable",0,0));
    assert(find_entry("Fire Check",0,0));
    assert(find_entry("Draw FOV",0,0));
    assert(find_entry("Visible Check",0,0));
    assert(find_entry("Partes do corpo",0,0));
    assert(find_entry("Silent Aim",0,1));
    assert(find_entry("Chams 3D",1,1));
    assert(find_entry("Exibir radar",1,1));
    assert(find_entry("Setas fora da tela",1,1));
    assert(!find_entry("Exibir radar",1,0));
    assert(!find_entry("Setas fora da tela",1,0));
    assert(find_entry("Skeleton",1,0));
    assert(find_entry("Chapeu chines 3D",1,1));
    assert(std::string(subpages[1][0]) == "PLAYERS");
    assert(std::string(subpages[1][1]) == "OTHERS");
    assert(std::string(pages[1])=="ESP");
    assert(find("chams").size()>0);
    assert(!find_entry("Automatic Fire",2,3));
    assert(!find_entry("Anti Aim",2,3));
    assert(!find_entry("Chat Spammer",2,3));
    assert(!find_entry("Name",1,0));
    assert(find("esp nome").empty());
    assert(find("skin").empty());
    assert(std::string(subpages[3][0]).empty());
    assert(find_entry("No Recoil",0,2));
    assert(std::string(subpages[2][3]) == "RAGE");
}
