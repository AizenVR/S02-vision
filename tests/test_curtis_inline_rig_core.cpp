#include "../src/func/curtis_inline_rig_core.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

using namespace vision_curtis_axes;
using namespace vision_curtis_axes::inline_rig;
struct FakeMemory {
    std::unordered_map<uint64_t, unsigned char> data;
    uint64_t refuse_write = 0;
    int write_count = 0;
    template<class T> void put(uint64_t address, T value) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
        for (size_t i=0; i<sizeof(T); ++i) data[address+i] = bytes[i];
    }
    template<class T> T get(uint64_t address) const {
        T v{};
        bool ok=read(address, &v, sizeof(v));
        assert(ok);
        return v;
    }
    bool read(uint64_t address, void* destination, size_t length) const {
        auto* dst = reinterpret_cast<unsigned char*>(destination);
        for (size_t i=0;i<length;++i) {
            auto found = data.find(address+i);
            if (found == data.end()) return false;
            dst[i] = found->second;
        }
        return true;
    }
    bool write(uint64_t address, const void* src, size_t length) {
        if (address == refuse_write) return false;
        ++write_count;
        const auto* bytes = reinterpret_cast<const unsigned char*>(src);
        for (size_t i=0;i<length;++i) data[address+i] = bytes[i];
        return true;
    }
};
static constexpr uint64_t pitch = 0x100100, yaw = 0x100200;
static constexpr uint64_t pn = 0x200100, yaw_native = 0x200200;
static constexpr uint64_t hierarchy = 0x300000;
FakeMemory fixture(uint32_t stride) {
    FakeMemory m{};
    m.put<uint64_t>(pitch+0x10, pn);
    m.put<uint64_t>(yaw+0x10, yaw_native);
    m.put<uint64_t>(pn+0x28, hierarchy);
    m.put<uint64_t>(yaw_native+0x28, hierarchy);
    m.put<int32_t>(pn+0x30, 1);
    m.put<int32_t>(yaw_native+0x30, 0);
    m.put<Quaternion>(hierarchy+0xA0+stride, {0.17f,0,0,0.9854497f});
    m.put<Quaternion>(hierarchy+0xA0, {0,0.258819f,0,0.9659258f});
    return m;
}
Result execute(FakeMemory& m, float yaw_target=50.f, bool session=true) {
    auto read = [&](uint64_t a, void* v, size_t n) {return m.read(a,v,n);};
    auto write = [&](uint64_t a, const void* v, size_t n) {return m.write(a,v,n);};
    auto valid = [&] {return session;};
    return apply(read,write,valid,pitch,yaw,25.f,yaw_target,30.f);
}
int main() {
    for (uint32_t stride : {0x30u,0x20u}) {
        FakeMemory m=fixture(stride);
        // Explicit fixture for the 0x20 alternative must make the other
        // stride unreadable so it cannot be selected spuriously.
        auto result=execute(m);
        assert(result && result.stride==stride && m.write_count==2);
        const auto qpitch=m.get<Quaternion>(hierarchy+0xA0+stride);
        const auto qyaw=m.get<Quaternion>(hierarchy+0xA0);
        assert(std::fabs(2*std::atan2(qpitch.x,qpitch.w)*57.29578-25)<0.01);
        assert(std::fabs(2*std::atan2(qyaw.y,qyaw.w)*57.29578-50)<0.01);
    }
    {
        auto m=fixture(0x30);
        m.put<uint64_t>(yaw_native+0x28, hierarchy+0x1000);
        assert(execute(m).failure==Failure::Hierarchy && m.write_count==0);
    }
    {
        auto m=fixture(0x30);
        m.put<int32_t>(pn+0x30, 5);
        assert(execute(m).failure==Failure::Index && m.write_count==0);
    }
    {
        auto m=fixture(0x30);
        m.put<Quaternion>(hierarchy+0xA0,{0,0.7071068f,0,0.7071068f});
        assert(execute(m).failure==Failure::YawMismatch && m.write_count==0);
    }
    {
        auto m=fixture(0x30);
        const Quaternion before = m.get<Quaternion>(hierarchy+0xD0);
        m.refuse_write = hierarchy + 0xA0;
        const Result result=execute(m);
        assert(result.failure==Failure::Rollback || result.failure==Failure::YawWrite);
        // Rollback of the pitch channel is attempted even if the yaw write fails.
        const auto after=m.get<Quaternion>(hierarchy+0xD0);
        assert(before.x==after.x && before.w==after.w);
    }
    {
        auto m=fixture(0x30);
        assert(execute(m,50.f,false).failure==Failure::SessionChanged);
        assert(m.write_count==0);
    }
}
