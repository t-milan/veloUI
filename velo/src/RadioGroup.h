#pragma once

#include "velo/Widget.h"

#include <algorithm>
#include <string>
#include <vector>

namespace velo::detail {

template <typename T>
void collectGroupMembers(const Widget& widget, const std::string& group, bool recursive, std::vector<T*>& out) {
    for (const auto& child : widget.getChildren()) {
        if (auto* item = dynamic_cast<T*>(child.get()); item && item->group == group) {
            out.push_back(item);
        }
        if (recursive) collectGroupMembers<T>(*child, group, true, out);
    }
}

template <typename T>
const Widget* groupScope(const T& self, bool unnamedUsesParent) {
    if (self.group.empty()) {
        return unnamedUsesParent ? self.parent() : nullptr;
    }
    const Widget* root = &self;
    while (root->parent()) root = root->parent();
    return root == &self ? nullptr : root;
}

template <typename T>
std::vector<T*> groupMembersOf(const T& self, bool unnamedUsesParent) {
    const Widget* scope = groupScope(self, unnamedUsesParent);
    if (!scope) return {const_cast<T*>(&self)};
    std::vector<T*> members;
    collectGroupMembers<T>(*scope, self.group, !self.group.empty(), members);
    return members;
}

template <typename T>
bool radioInTabOrder(const T& self, bool checked, bool unnamedUsesParent) {
    if (checked || (!unnamedUsesParent && self.group.empty())) return true;
    const std::vector<T*> members = groupMembersOf(self, unnamedUsesParent);
    const auto checkedOne         = [](const T* item) { return item->isChecked() && item->isEnabled(); };
    if (std::any_of(members.begin(), members.end(), checkedOne)) return false;
    const auto stop  = [](const T* item) { return item->tabStop && item->isEnabled(); };
    const auto first = std::find_if(members.begin(), members.end(), stop);
    return first == members.end() || *first == &self;
}

// Moves selection and focus within an exclusive group on arrow keys.
template <typename T, typename PassFocus>
bool radioMoveByStep(T& self, int step, bool unnamedUsesParent, PassFocus&& passFocusFn) {
    if (!unnamedUsesParent && self.group.empty()) return false;
    const std::vector<T*> members = groupMembersOf(self, unnamedUsesParent);
    const int count               = static_cast<int>(members.size());
    const int index = static_cast<int>(std::find(members.begin(), members.end(), &self) - members.begin());
    for (int i = 1; i < count; ++i) {
        T* next = members[((index + step * i) % count + count) % count];
        if (next->bounds.w <= 0 || next->bounds.h <= 0 || !next->isEnabled()) continue;
        next->click();
        passFocusFn(*next);
        return true;
    }
    return false;
}

} // namespace velo::detail
