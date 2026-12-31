#pragma once
namespace movement_ground {
// rmy::ylzo reads hax+0x60 as contact and stores a derived state in rmy+0x30.
// hax+0x5C is HitDelay; hax+0x68 is a float, not an airborne indicator.
inline bool valid(unsigned char contact,unsigned char cached) noexcept {
    return contact<=1 && cached<=1;
}
inline bool grounded(unsigned char contact) noexcept {return contact==1;}
}
