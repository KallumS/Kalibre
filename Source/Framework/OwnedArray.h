/*
    kf::OwnedArray - a list of objects it owns and deletes (docs/framework/containers.md).
    Written for Kalibre (decision 0201) from what Kalibre's code asks of it:

    - An object leaves the list before it's deleted, so while it's being
      deleted the list no longer holds it.
    - Clearing the list, or the list going, deletes from the last to the first
      (a view's later children before its earlier ones); removing a range
      deletes from its first to its last.
    - A position out of range reads as nullptr and changes nothing; insert
      past the end adds at the end; set past the end adds, set before the
      start does nothing.
    - No lock: one thread at a time.
*/

#pragma once

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

namespace kf
{

template <typename T>
class OwnedArray
{
public:
    OwnedArray() = default;
    OwnedArray (std::initializer_list<T*> first) : items (first) {}
    OwnedArray (OwnedArray&& other) noexcept { items.swap (other.items); }
    OwnedArray& operator= (OwnedArray&& other) noexcept
    {
        if (&other != this)
        {
            destroyAll();
            items.swap (other.items);
        }
        return *this;
    }
    OwnedArray (const OwnedArray&) = delete;
    OwnedArray& operator= (const OwnedArray&) = delete;
    ~OwnedArray() { destroyAll(); }

    // Empties the list, deleting what it held unless told not to; clear also gives back its memory.
    void clear (bool deleteObjects = true)      { empty (deleteObjects); std::vector<T*>().swap (items); }
    void clearQuick (bool deleteObjects)        { empty (deleteObjects); }

    int size() const noexcept                   { return static_cast<int> (items.size()); }
    bool isEmpty() const noexcept               { return items.empty(); }

    T* operator[] (int index) const noexcept    { return holds (index) ? items[static_cast<size_t> (index)] : nullptr; }
    T* getUnchecked (int index) const noexcept  { return items[static_cast<size_t> (index)]; }
    T* getFirst() const noexcept                { return (*this)[0]; }
    T* getLast() const noexcept                 { return (*this)[size() - 1]; }

    T** begin() noexcept                        { return items.data(); }
    T* const* begin() const noexcept            { return items.data(); }
    T** end() noexcept                          { return items.data() + items.size(); }
    T* const* end() const noexcept              { return items.data() + items.size(); }
    T** data() noexcept                         { return items.data(); }
    T* const* data() const noexcept             { return items.data(); }

    int indexOf (const T* object) const noexcept
    {
        const auto found = std::find (items.begin(), items.end(), object);
        return found == items.end() ? -1 : static_cast<int> (found - items.begin());
    }
    bool contains (const T* object) const noexcept { return indexOf (object) != -1; }

    T* add (T* object)                          { items.push_back (object); return object; }
    T* add (std::unique_ptr<T> object)          { return add (object.release()); }

    T* insert (int index, T* object)
    {
        const bool inside = index >= 0 && index <= size();
        items.insert (inside ? items.begin() + index : items.end(), object);
        return object;
    }
    T* insert (int index, std::unique_ptr<T> object) { return insert (index, object.release()); }

    T* set (int index, T* object, bool deleteOld = true)
    {
        if (index < 0) return nullptr;
        if (index >= size()) return add (object);
        auto& slot = items[static_cast<size_t> (index)];
        std::unique_ptr<T> replaced (deleteOld && slot != object ? slot : nullptr);
        slot = object;
        return object;   // `replaced` is deleted now, after the list holds the new one
    }
    T* set (int index, std::unique_ptr<T> object, bool deleteOld = true) { return set (index, object.release(), deleteOld); }

    void remove (int index, bool deleteObject = true)
    {
        std::unique_ptr<T> gone (removeAndReturn (index));
        if (! deleteObject) gone.release();
    }
    T* removeAndReturn (int index)
    {
        if (! holds (index)) return nullptr;
        T* const taken = items[static_cast<size_t> (index)];
        items.erase (items.begin() + index);
        return taken;
    }
    void removeObject (const T* object, bool deleteObject = true) { remove (indexOf (object), deleteObject); }

    void removeRange (int start, int count, bool deleteObjects = true)
    {
        const int from = std::clamp (start, 0, size());
        const int to = std::clamp (start + count, from, size());
        std::vector<T*> taken (items.begin() + from, items.begin() + to);
        items.erase (items.begin() + from, items.begin() + to);
        if (deleteObjects)
            for (T* object : taken) delete object;   // first to last
    }
    void removeLast (int howMany = 1, bool deleteObjects = true)
    {
        if (howMany >= size()) clear (deleteObjects);
        else removeRange (size() - howMany, howMany, deleteObjects);
    }

    void swap (int a, int b) noexcept
    {
        if (holds (a) && holds (b)) std::swap (items[static_cast<size_t> (a)], items[static_cast<size_t> (b)]);
    }
    void swapWith (OwnedArray& other) noexcept { items.swap (other.items); }

private:
    bool holds (int index) const noexcept { return index >= 0 && index < size(); }

    void empty (bool deleteObjects)
    {
        if (deleteObjects) destroyAll();
        else items.clear();
    }

    // Last to first, each out of the list before it's deleted.
    void destroyAll()
    {
        while (! items.empty())
        {
            std::unique_ptr<T> last (items.back());
            items.pop_back();
        }
    }

    std::vector<T*> items;
};

} // namespace kf
