/*
    kf::OwnedArray - a list that owns what it holds, JUCE's OwnedArray ported
    (0199 layer 7, piece 6, step 11). See docs/framework/containers.md.

    What Kalibre's views count on is kept: what goes is taken out of the list
    first and deleted after, and the whole list (clear, or the list going) is
    deleted from its last to its first, so a view's children made after another
    go before it, as JUCE's did. Out-of-range indexes give nullptr or do nothing,
    as JUCE's. No lock (JUCE's DummyCriticalSection, the one Kalibre used).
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
    OwnedArray (std::initializer_list<T*> items) : values (items) {}
    OwnedArray (OwnedArray&& o) noexcept : values (std::move (o.values)) { o.values.clear(); }
    OwnedArray& operator= (OwnedArray&& o) noexcept
    {
        if (this != &o)
        {
            deleteAllObjects();
            values = std::move (o.values);
            o.values.clear();
        }
        return *this;
    }
    OwnedArray (const OwnedArray&) = delete;
    OwnedArray& operator= (const OwnedArray&) = delete;
    ~OwnedArray() { deleteAllObjects(); }

    void clear (bool deleteObjects = true)
    {
        if (deleteObjects) deleteAllObjects();
        else values.clear();
        values.shrink_to_fit();
    }
    void clearQuick (bool deleteObjects)
    {
        if (deleteObjects) deleteAllObjects();
        else values.clear();
    }

    int size() const noexcept { return (int) values.size(); }
    bool isEmpty() const noexcept { return values.empty(); }

    T* operator[] (int i) const noexcept { return i >= 0 && i < size() ? values[(size_t) i] : nullptr; }
    T* getUnchecked (int i) const noexcept { return values[(size_t) i]; }
    T* getFirst() const noexcept { return values.empty() ? nullptr : values.front(); }
    T* getLast() const noexcept { return values.empty() ? nullptr : values.back(); }

    T** begin() noexcept { return values.data(); }
    T* const* begin() const noexcept { return values.data(); }
    T** end() noexcept { return values.data() + values.size(); }
    T* const* end() const noexcept { return values.data() + values.size(); }
    T** data() noexcept { return values.data(); }
    T* const* data() const noexcept { return values.data(); }

    int indexOf (const T* o) const noexcept
    {
        for (size_t i = 0; i < values.size(); ++i)
            if (values[i] == o) return (int) i;
        return -1;
    }
    bool contains (const T* o) const noexcept { return indexOf (o) >= 0; }

    T* add (T* o) { values.push_back (o); return o; }
    T* add (std::unique_ptr<T> o) { return add (o.release()); }
    // At the index, or at the end if it's out of range (JUCE's insert).
    T* insert (int at, T* o)
    {
        if (at < 0 || at > size()) values.push_back (o);
        else values.insert (values.begin() + at, o);
        return o;
    }
    T* insert (int at, std::unique_ptr<T> o) { return insert (at, o.release()); }
    // Replaces the one at `at` (the old one deleted after, unless it's the same);
    // past the end it's added, and a negative index does nothing (JUCE's set).
    T* set (int at, T* o, bool deleteOld = true)
    {
        if (at < 0) return nullptr;
        std::unique_ptr<T> old;
        if (at < size())
        {
            if (deleteOld && values[(size_t) at] != o) old.reset (values[(size_t) at]);
            values[(size_t) at] = o;
        }
        else values.push_back (o);
        return o;
    }
    T* set (int at, std::unique_ptr<T> o, bool deleteOld = true) { return set (at, o.release(), deleteOld); }

    void remove (int at, bool deleteObject = true)
    {
        std::unique_ptr<T> going;
        if (at >= 0 && at < size())
        {
            if (deleteObject) going.reset (values[(size_t) at]);
            values.erase (values.begin() + at);
        }
    }
    T* removeAndReturn (int at)
    {
        if (at < 0 || at >= size()) return nullptr;
        T* o = values[(size_t) at];
        values.erase (values.begin() + at);
        return o;
    }
    void removeObject (const T* o, bool deleteObject = true)
    {
        if (const int i = indexOf (o); i >= 0) remove (i, deleteObject);
    }
    // Those from `start`, kept to the list; taken out, then deleted from the first of
    // them to the last (JUCE's removeRange: unlike clearing, which goes from the last).
    void removeRange (int start, int count, bool deleteObjects = true)
    {
        const int end = std::clamp (start + count, 0, size());
        start = std::clamp (start, 0, size());
        if (end <= start) return;
        std::vector<T*> going (values.begin() + start, values.begin() + end);
        values.erase (values.begin() + start, values.begin() + end);
        if (deleteObjects)
            for (auto* o : going) delete o;
    }
    void removeLast (int howMany = 1, bool deleteObjects = true)
    {
        if (howMany >= size()) clear (deleteObjects);
        else removeRange (size() - howMany, howMany, deleteObjects);
    }
    void swap (int a, int b) noexcept
    {
        if (a >= 0 && a < size() && b >= 0 && b < size()) std::swap (values[(size_t) a], values[(size_t) b]);
    }
    void swapWith (OwnedArray& o) noexcept { values.swap (o.values); }

private:
    // JUCE's deleteAllObjects: from the last, each taken out before it's deleted.
    void deleteAllObjects()
    {
        while (! values.empty())
        {
            T* o = values.back();
            values.pop_back();
            delete o;
        }
    }

    std::vector<T*> values;
};

} // namespace kf
