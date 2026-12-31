#include "../src/ui/esp_style_prefs.hpp"
#include "../src/func/esp_box_tint.hpp"
#include <cassert>
#include <cmath>
#include <string>
#include <cstdio>
#include <unistd.h>
int main(){
 assert(cfg::esp::box_col.x==1.f && cfg::esp::box_col.y==1.f && cfg::esp::box_col.z==1.f);
 assert(ui::esp_style_prefs::colors().size()==17);
 ui::clr::accent=ImVec4(.96f,.25f,.31f,1.f);
 ui::clr::apply_accent();
 assert(ui::clr::accent_light.x > ui::clr::accent.x);
 assert(ui::clr::accent_dark.y < ui::clr::accent.y);
 cfg::esp::box_col=ImVec4(.15f,.23f,.77f,1.f);
 const auto serialized=ui::esp_style_prefs::serialize();
 assert(serialized.find("box_col=0.150000 0.230000 0.770000 1.000000")!=std::string::npos);
 assert(serialized.find("theme_accent=0.960000 0.250000 0.310000 1.000000")!=std::string::npos);
 const std::string test_path="/tmp/vision254-style-"+std::to_string(::getpid());
 assert(ui::esp_style_prefs::save(test_path));
 cfg::esp::box_col=ImVec4(1.f,1.f,1.f,1.f);
 ui::clr::accent=ImVec4(.78f,.78f,.78f,1.f);
 assert(ui::esp_style_prefs::load(test_path));
 assert(std::fabs(cfg::esp::box_col.z-.77f)<1e-5f);
 assert(std::fabs(ui::clr::accent.x-.96f)<1e-5f);
 ::unlink(test_path.c_str());
}
