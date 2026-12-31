#pragma once
// UI-only selection model: filenames are labels, not parsed profile contents.
#include <algorithm>
#include <string>
#include <vector>
#include <utility>

namespace ui::profile_catalog {
struct Catalog {
    std::vector<std::string> names;
    std::string selected;

    void refresh(std::vector<std::string> available) {
        names = std::move(available);
        if (std::find(names.begin(), names.end(), selected) == names.end())
            selected.clear();
    }

    bool choose(const std::string& name) {
        if (std::find(names.begin(), names.end(), name) == names.end()) return false;
        selected = name;
        return true;
    }

    bool empty() const { return names.empty(); }
    bool has_selection() const { return !selected.empty(); }
};
} // namespace ui::profile_catalog
