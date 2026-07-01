// BPlusTree.h - An in-memory B+ tree mapping primary keys to row ids.
//
// This is the indexing mechanism that gives O(log n) point lookups and ordered
// range scans instead of a full O(n) table scan. Keys are int64 primary keys;
// values are row ids (slot indices) into the table's record file.
//
// Design notes:
//  * Internal nodes hold separator keys and child pointers; leaves hold the
//    actual key/value pairs and are singly linked for efficient range scans.
//  * Insertion performs the standard node split on overflow.
//  * Deletion is lazy: a key is removed from its leaf but nodes are not merged.
//    Stale separators in internal nodes remain valid *guides* (search always
//    descends to the correct leaf), so lookups stay correct while keeping the
//    delete path simple and allocation-free.
//  * The tree is derived state: it is rebuilt from the persistent record file on
//    open and can be dumped/loaded as a sorted key list (see Table).
#ifndef MDB_BPLUSTREE_H
#define MDB_BPLUSTREE_H

#include <cstdint>
#include <vector>
#include <memory>
#include <algorithm>

namespace mdb {

class BPlusTree {
public:
    static const int ORDER = 64; // max children per internal node

    explicit BPlusTree() : root_(nullptr) {}

    void clear() { root_.reset(); firstLeaf_ = nullptr; }

    // Insert or overwrite the value for `key`. Returns false if the key already
    // existed (used to enforce primary-key uniqueness at the storage layer).
    bool insert(int64_t key, uint32_t value) {
        if (!root_) {
            root_ = std::unique_ptr<Node>(new Node(true));
            root_->keys.push_back(key);
            root_->values.push_back(value);
            firstLeaf_ = root_.get();
            return true;
        }
        // Duplicate check up front so we can report uniqueness violations.
        uint32_t existing;
        if (find(key, existing)) return false;

        Node* r = root_.get();
        if (static_cast<int>(r->keys.size()) >= ORDER - 1) {
            // Root is full: grow the tree by one level.
            std::unique_ptr<Node> newRoot(new Node(false));
            newRoot->children.push_back(std::move(root_));
            splitChild(newRoot.get(), 0);
            root_ = std::move(newRoot);
        }
        insertNonFull(root_.get(), key, value);
        return true;
    }

    // Point lookup. Returns true and sets `out` if found.
    bool find(int64_t key, uint32_t& out) const {
        Node* n = root_.get();
        while (n && !n->leaf) {
            int i = upperBound(n->keys, key);
            n = n->children[i].get();
        }
        if (!n) return false;
        auto it = std::lower_bound(n->keys.begin(), n->keys.end(), key);
        if (it != n->keys.end() && *it == key) {
            out = n->values[it - n->keys.begin()];
            return true;
        }
        return false;
    }

    // Lazy delete: remove the key from its leaf if present. Returns true if a key
    // was removed.
    bool erase(int64_t key) {
        Node* n = root_.get();
        while (n && !n->leaf) {
            int i = upperBound(n->keys, key);
            n = n->children[i].get();
        }
        if (!n) return false;
        auto it = std::lower_bound(n->keys.begin(), n->keys.end(), key);
        if (it != n->keys.end() && *it == key) {
            size_t idx = it - n->keys.begin();
            n->keys.erase(n->keys.begin() + idx);
            n->values.erase(n->values.begin() + idx);
            return true;
        }
        return false;
    }

    // Ordered scan of every live (key,value) pair via the linked leaf list.
    // Callback receives (key, value).
    template <typename Fn>
    void forEach(Fn fn) const {
        for (Node* leaf = firstLeaf_; leaf; leaf = leaf->next)
            for (size_t k = 0; k < leaf->keys.size(); ++k)
                fn(leaf->keys[k], leaf->values[k]);
    }

private:
    struct Node {
        bool leaf;
        std::vector<int64_t>  keys;
        std::vector<uint32_t> values;                 // leaves only
        std::vector<std::unique_ptr<Node>> children;  // internal only
        Node* next = nullptr;                          // leaf link
        explicit Node(bool isLeaf) : leaf(isLeaf) {}
    };

    // First index i such that key < keys[i]; i.e. the child to descend into.
    static int upperBound(const std::vector<int64_t>& keys, int64_t key) {
        return static_cast<int>(std::upper_bound(keys.begin(), keys.end(), key) - keys.begin());
    }

    // Split the full child `parent->children[idx]` around its median, pushing the
    // separator up into `parent`.
    void splitChild(Node* parent, int idx) {
        Node* child = parent->children[idx].get();
        int mid = static_cast<int>(child->keys.size()) / 2;

        std::unique_ptr<Node> right(new Node(child->leaf));

        if (child->leaf) {
            // Leaf split: median key is copied up (stays in the right leaf too).
            right->keys.assign(child->keys.begin() + mid, child->keys.end());
            right->values.assign(child->values.begin() + mid, child->values.end());
            child->keys.resize(mid);
            child->values.resize(mid);
            // Maintain the linked list of leaves.
            right->next = child->next;
            child->next = right.get();
            int64_t sep = right->keys.front();
            parent->keys.insert(parent->keys.begin() + idx, sep);
            parent->children.insert(parent->children.begin() + idx + 1, std::move(right));
        } else {
            // Internal split: median key moves up (removed from both children).
            int64_t sep = child->keys[mid];
            right->keys.assign(child->keys.begin() + mid + 1, child->keys.end());
            for (int c = mid + 1; c < static_cast<int>(child->children.size()); ++c)
                right->children.push_back(std::move(child->children[c]));
            child->keys.resize(mid);
            child->children.resize(mid + 1);
            parent->keys.insert(parent->keys.begin() + idx, sep);
            parent->children.insert(parent->children.begin() + idx + 1, std::move(right));
        }
    }

    void insertNonFull(Node* n, int64_t key, uint32_t value) {
        if (n->leaf) {
            int i = static_cast<int>(std::lower_bound(n->keys.begin(), n->keys.end(), key)
                                     - n->keys.begin());
            n->keys.insert(n->keys.begin() + i, key);
            n->values.insert(n->values.begin() + i, value);
            return;
        }
        int i = upperBound(n->keys, key);
        Node* child = n->children[i].get();
        if (static_cast<int>(child->keys.size()) >= ORDER - 1) {
            splitChild(n, i);
            if (key >= n->keys[i]) ++i; // separator may have shifted the target child
        }
        insertNonFull(n->children[i].get(), key, value);
    }

    std::unique_ptr<Node> root_;
    Node* firstLeaf_ = nullptr;
};

} // namespace mdb

#endif // MDB_BPLUSTREE_H
