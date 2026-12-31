#include "../src/func/esp_box_tint.hpp"
#include <cassert>
#include <cmath>
int main(){
 using esp_box_tint::Rgba;using esp_box_tint::resolve;
 Rgba white{1,1,1,1};
 const auto near=resolve(white,10,600,false);
 assert(near.r==1 && near.g==1 && near.b==1);
 const auto red=resolve({1,.1f,.1f,1},450,600,true);
 assert(red.r>.6f && red.r>red.g*8.f && std::fabs(red.g-red.b)<1e-6f);
 const auto custom=resolve({0.f,0.2f,1.f,0.8f},300,600,false);
 assert(custom.r==0 && custom.g==.2f && custom.b==1.f && custom.a==.8f);
 const auto far=resolve(white,600,600,true);
 assert(std::fabs(far.r-.64f)<1e-5f && far.r==far.g && far.g==far.b);
 assert(resolve({1,.1f,.1f,1},NAN,600,true).r==1.f);
}
