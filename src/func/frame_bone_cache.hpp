#pragma once

#include <cstddef>
#include <vector>

// One-render-pass cache: a successfully sampled bone position is reused only
// for the current pass. Unsuccessful reads are not retained, so a later read
// may recover if the underlying object changes during the pass.
namespace frame_bone_cache {

template <typename Position>
class Positions {
public:
    explicit Positions(std::size_t expected = 0) { positions_.reserve(expected); }
    void clear() { positions_.clear(); }
    void reserve(std::size_t expected) { positions_.reserve(expected); }

    template <typename ReadPosition>
    bool get(int index, Position& out, ReadPosition&& read_position) {
        for (const Entry& entry : positions_) {
            if (entry.index == index) {
                out = entry.position;
                return true;
            }
        }
        Position fresh{};
        if (!read_position(index, fresh)) return false;
        positions_.push_back(Entry{index, fresh});
        out = fresh;
        return true;
    }

private:
    struct Entry {
        int index;
        Position position;
    };
    std::vector<Entry> positions_;
};

} // namespace frame_bone_cache
