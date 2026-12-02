#pragma once

// Tiled scene-window layout used by the multi-scene workspace.
//
// The layout is a binary split tree. Leaves own one SceneTab*; split nodes own a
// ratio along one axis. `layout()` flattens the tree into pane rectangles plus
// draggable splitter handles. Everything here is pure geometry/state so it can
// be reasoned about without Vulkan or ImGui.
//
// Terminology: a *vertical* split places its children side by side (the handle
// is a vertical bar). A *horizontal* split stacks them (a horizontal bar).

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace scene {

class SceneTab;

class SceneWindowLayout {
public:
    struct Rect {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;
    };

    struct SplitHandle {
        int id = 0;
        Rect rect;      // the grab area (centred on the divider)
        Rect parent;    // the split area the handle resizes
        bool vertical = true; // true = children side by side
        float ratio = 0.5f;
    };

    bool empty() const { return root_ == nullptr; }
    bool contains(const SceneTab* tab) const;
    const SceneTab* focused() const { return focused_; }
    const SceneTab* maximized() const { return maximized_; }
    bool isMaximized(const SceneTab* tab) const {
        return tab != nullptr && maximized_ == tab;
    }

    std::vector<const SceneTab*> tabs() const;

    // Adds a pane for `tab`. With no root it becomes the only pane; otherwise
    // the focused leaf (or the first leaf) is split to make room. A tab that is
    // already open is only focused.
    void open(const SceneTab* tab, bool vertical = true);
    // Replaces the whole layout with a balanced tiling of `tabs`.
    void openAll(const std::vector<const SceneTab*>& tabs);
    // Removes the pane. The tab itself stays alive and returns to the tab bar.
    void close(const SceneTab* tab);
    void focus(const SceneTab* tab);
    // nullptr restores the tiled layout.
    void maximize(const SceneTab* tab);
    // Drop panes whose tab no longer exists.
    void prune(const std::function<bool(const SceneTab*)>& valid);

    // Flatten the tree in pre-order. Leaves and handles are rebuilt on every
    // call; handles keep stable ids so a drag can be tracked across frames.
    void layout(const Rect& area,
                std::vector<std::pair<const SceneTab*, Rect>>& leaves,
                std::vector<SplitHandle>& handles);

    // Updates the ratio of the split owning `handleId` from a pointer position.
    bool dragHandle(int handleId, float x, float y);

private:
    struct Node {
        bool leaf = true;
        const SceneTab* tab = nullptr;
        bool vertical = true;
        float ratio = 0.5f;
        int id = 0;
        Rect lastRect; // filled by layout(), used by dragHandle()
        std::unique_ptr<Node> a;
        std::unique_ptr<Node> b;
    };

    Node* firstLeaf(Node* node) const;
    const Node* findLeaf(const Node* node, const SceneTab* tab) const;
    Node* findLeaf(Node* node, const SceneTab* tab);
    Node* findById(Node* node, int id) const;
    bool removeLeaf(std::unique_ptr<Node>& node, const SceneTab* tab);
    void layoutNode(Node* node, const Rect& area,
                    std::vector<std::pair<const SceneTab*, Rect>>& leaves,
                    std::vector<SplitHandle>& handles);
    std::unique_ptr<Node> buildBalanced(const std::vector<const SceneTab*>& tabs,
                                        size_t begin, size_t end, bool vertical);

    std::unique_ptr<Node> root_;
    const SceneTab* focused_ = nullptr;
    const SceneTab* maximized_ = nullptr;
    int nextId_ = 1;
};

// ── Implementation (header-only) ─────────────────────────────────────────
inline SceneWindowLayout::Node* SceneWindowLayout::firstLeaf(Node* node) const {
    while (node && !node->leaf) node = node->a.get();
    return node;
}

inline const SceneWindowLayout::Node* SceneWindowLayout::findLeaf(
    const Node* node, const SceneTab* tab) const {
    if (!node) return nullptr;
    if (node->leaf) return node->tab == tab ? node : nullptr;
    if (const Node* hit = findLeaf(node->a.get(), tab)) return hit;
    return findLeaf(node->b.get(), tab);
}

inline SceneWindowLayout::Node* SceneWindowLayout::findLeaf(
    Node* node, const SceneTab* tab) {
    return const_cast<Node*>(findLeaf(static_cast<const Node*>(node), tab));
}

inline SceneWindowLayout::Node* SceneWindowLayout::findById(Node* node,
                                                            int id) const {
    if (!node) return nullptr;
    if (!node->leaf && node->id == id) return node;
    if (Node* hit = findById(node->a.get(), id)) return hit;
    return findById(node->b.get(), id);
}

inline bool SceneWindowLayout::contains(const SceneTab* tab) const {
    return tab != nullptr && findLeaf(root_.get(), tab) != nullptr;
}

inline std::vector<const SceneTab*> SceneWindowLayout::tabs() const {
    std::vector<const SceneTab*> out;
    std::function<void(const Node*)> walk = [&](const Node* n) {
        if (!n) return;
        if (n->leaf) {
            if (n->tab) out.push_back(n->tab);
            return;
        }
        walk(n->a.get());
        walk(n->b.get());
    };
    walk(root_.get());
    return out;
}

inline void SceneWindowLayout::open(const SceneTab* tab, bool vertical) {
    if (!tab) return;
    if (contains(tab)) {
        focus(tab);
        return;
    }
    if (!root_) {
        root_ = std::make_unique<Node>();
        root_->leaf = true;
        root_->tab = tab;
        focused_ = tab;
        return;
    }

    Node* target = findLeaf(root_.get(), focused_);
    if (!target) target = firstLeaf(root_.get());
    if (!target) return;
    // A new pane must become visible: leave any single-pane maximized view.
    maximized_ = nullptr;

    auto oldLeaf = std::make_unique<Node>();
    oldLeaf->leaf = true;
    oldLeaf->tab = target->tab;
    oldLeaf->id = 0;

    auto newLeaf = std::make_unique<Node>();
    newLeaf->leaf = true;
    newLeaf->tab = tab;
    newLeaf->id = 0;

    target->leaf = false;
    target->tab = nullptr;
    target->vertical = vertical;
    target->ratio = 0.5f;
    target->id = nextId_++;
    target->a = std::move(oldLeaf);
    target->b = std::move(newLeaf);
    focused_ = tab;
}

inline std::unique_ptr<SceneWindowLayout::Node> SceneWindowLayout::buildBalanced(
    const std::vector<const SceneTab*>& tabs, size_t begin, size_t end,
    bool vertical) {
    if (begin >= end) return nullptr;
    if (end - begin == 1) {
        auto leaf = std::make_unique<Node>();
        leaf->leaf = true;
        leaf->tab = tabs[begin];
        return leaf;
    }
    const size_t mid = begin + (end - begin) / 2;
    auto node = std::make_unique<Node>();
    node->leaf = false;
    node->vertical = vertical;
    node->ratio = static_cast<float>(mid - begin) /
                  static_cast<float>(end - begin);
    node->id = nextId_++;
    node->a = buildBalanced(tabs, begin, mid, !vertical);
    node->b = buildBalanced(tabs, mid, end, !vertical);
    return node;
}

inline void SceneWindowLayout::openAll(
    const std::vector<const SceneTab*>& tabs) {
    std::vector<const SceneTab*> unique;
    unique.reserve(tabs.size());
    for (const SceneTab* tab : tabs) {
        if (!tab) continue;
        if (std::find(unique.begin(), unique.end(), tab) != unique.end()) continue;
        unique.push_back(tab);
    }
    maximized_ = nullptr;
    nextId_ = 1;
    root_ = buildBalanced(unique, 0, unique.size(), true);
    focused_ = unique.empty() ? nullptr : unique.front();
}

inline bool SceneWindowLayout::removeLeaf(std::unique_ptr<Node>& node,
                                          const SceneTab* tab) {
    if (!node) return false;
    if (node->leaf) {
        if (node->tab != tab) return false;
        node.reset();
        return true;
    }
    if (removeLeaf(node->a, tab) || removeLeaf(node->b, tab)) {
        // Collapse a split with one remaining child.
        if (!node->a && node->b) {
            node = std::move(node->b);
        } else if (!node->b && node->a) {
            node = std::move(node->a);
        }
        return true;
    }
    return false;
}

inline void SceneWindowLayout::close(const SceneTab* tab) {
    if (!tab) return;
    if (focused_ == tab) focused_ = nullptr;
    if (maximized_ == tab) maximized_ = nullptr;
    removeLeaf(root_, tab);
    if (!root_) {
        focused_ = nullptr;
        maximized_ = nullptr;
        return;
    }
    if (!focused_) {
        if (const Node* first = firstLeaf(root_.get())) focused_ = first->tab;
    }
    if (maximized_ && !contains(maximized_)) maximized_ = nullptr;
}

inline void SceneWindowLayout::focus(const SceneTab* tab) {
    if (contains(tab)) focused_ = tab;
}

inline void SceneWindowLayout::maximize(const SceneTab* tab) {
    if (tab == nullptr) {
        maximized_ = nullptr;
        return;
    }
    if (contains(tab)) {
        maximized_ = tab;
        focused_ = tab;
    }
}

inline void SceneWindowLayout::prune(
    const std::function<bool(const SceneTab*)>& valid) {
    const std::vector<const SceneTab*> open = tabs();
    for (const SceneTab* tab : open) {
        if (!valid(tab)) close(tab);
    }
    if (focused_ && !contains(focused_)) focused_ = nullptr;
    if (!root_) maximized_ = nullptr;
}

inline void SceneWindowLayout::layoutNode(
    Node* node, const Rect& area,
    std::vector<std::pair<const SceneTab*, Rect>>& leaves,
    std::vector<SplitHandle>& handles) {
    if (!node) return;
    node->lastRect = area;
    if (node->leaf) {
        leaves.emplace_back(node->tab, area);
        return;
    }

    const float gap = 4.0f; // splitter grab thickness in layout space
    if (node->vertical) {
        float leftW = std::round((area.w - gap) * node->ratio);
        leftW = std::clamp(leftW, 24.0f, std::max(24.0f, area.w - gap - 24.0f));
        Rect a{area.x, area.y, leftW, area.h};
        Rect b{area.x + leftW + gap, area.y, std::max(0.0f, area.w - leftW - gap),
               area.h};
        layoutNode(node->a.get(), a, leaves, handles);
        layoutNode(node->b.get(), b, leaves, handles);
        SplitHandle h;
        h.id = node->id;
        h.parent = area;
        h.vertical = true;
        h.ratio = node->ratio;
        h.rect = {area.x + leftW, area.y, gap, area.h};
        handles.push_back(h);
    } else {
        float topH = std::round((area.h - gap) * node->ratio);
        topH = std::clamp(topH, 24.0f, std::max(24.0f, area.h - gap - 24.0f));
        Rect a{area.x, area.y, area.w, topH};
        Rect b{area.x, area.y + topH + gap, area.w,
               std::max(0.0f, area.h - topH - gap)};
        layoutNode(node->a.get(), a, leaves, handles);
        layoutNode(node->b.get(), b, leaves, handles);
        SplitHandle h;
        h.id = node->id;
        h.parent = area;
        h.vertical = false;
        h.ratio = node->ratio;
        h.rect = {area.x, area.y + topH, area.w, gap};
        handles.push_back(h);
    }
}

inline void SceneWindowLayout::layout(
    const Rect& area,
    std::vector<std::pair<const SceneTab*, Rect>>& leaves,
    std::vector<SplitHandle>& handles) {
    leaves.clear();
    handles.clear();
    if (!root_) return;
    if (maximized_ && contains(maximized_)) {
        root_->lastRect = area;
        leaves.emplace_back(maximized_, area);
        return;
    }
    layoutNode(root_.get(), area, leaves, handles);
}

inline bool SceneWindowLayout::dragHandle(int handleId, float x, float y) {
    Node* node = findById(root_.get(), handleId);
    if (!node || node->leaf) return false;
    const Rect& r = node->lastRect;
    if (node->vertical) {
        if (!(r.w > 1.0f)) return false;
        node->ratio = std::clamp((x - r.x) / r.w, 0.12f, 0.88f);
    } else {
        if (!(r.h > 1.0f)) return false;
        node->ratio = std::clamp((y - r.y) / r.h, 0.12f, 0.88f);
    }
    return true;
}

} // namespace scene
