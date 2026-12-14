/*
    kf::WeakReference - a pointer that becomes null when its object goes, as
    JUCE's WeakReference (decision 0199, layer 6; docs/framework/threads.md).

    For a message posted to another thread about an object that may be gone by
    the time it runs: the object declares KF_DECLARE_WEAK_REFERENCEABLE (Class)
    (or a WeakReference<Class>::Master named masterReference, cleared in its
    destructor), and the message holds WeakReference<Class> (this), whose get()
    is null once the object has gone.

    As JUCE's: get() is safe only on the thread that deletes the object (the
    message thread, for Kalibre's uses); copies share one record of the object.
    Better than JUCE's: making a reference from any thread is safe (the record
    is made with the object, not on first use), so a plug-in's call from its
    audio thread may make one.

    No JUCE.
*/

#pragma once

#include <atomic>
#include <memory>

namespace kf
{

template <typename ObjectType>
class WeakReference
{
public:
    struct Shared { std::atomic<ObjectType*> object { nullptr }; };

    class Master
    {
    public:
        Master() : shared (std::make_shared<Shared>()) {}
        ~Master() { clear(); }
        // Every reference made from it reads null from now on.
        void clear() noexcept { shared->object = nullptr; cleared = true; }
        int getNumActiveWeakReferences() const noexcept { return (int) shared.use_count() - 1; }

    private:
        friend class WeakReference;
        std::shared_ptr<Shared> shared;
        std::atomic<bool> cleared { false };

        std::shared_ptr<Shared> sharedFor (ObjectType* o)
        {
            if (! cleared) shared->object = o;
            return shared;
        }

        Master (const Master&) = delete;
        Master& operator= (const Master&) = delete;
    };

    WeakReference() = default;
    WeakReference (ObjectType* o) : holder (o != nullptr ? o->masterReference.sharedFor (o) : nullptr) {}
    WeakReference (const WeakReference&) = default;
    WeakReference (WeakReference&&) noexcept = default;
    WeakReference& operator= (const WeakReference&) = default;
    WeakReference& operator= (WeakReference&&) noexcept = default;
    WeakReference& operator= (ObjectType* o) { return *this = WeakReference (o); }

    ObjectType* get() const noexcept { return holder != nullptr ? holder->object.load() : nullptr; }
    operator ObjectType*() const noexcept { return get(); }
    ObjectType* operator->() const noexcept { return get(); }
    bool wasObjectDeleted() const noexcept { return holder != nullptr && holder->object.load() == nullptr; }

    bool operator== (ObjectType* o) const noexcept { return get() == o; }
    bool operator!= (ObjectType* o) const noexcept { return get() != o; }

private:
    std::shared_ptr<Shared> holder;
};

} // namespace kf

#define KF_DECLARE_WEAK_REFERENCEABLE(Class) \
    kf::WeakReference<Class>::Master masterReference; \
    friend class kf::WeakReference<Class>;
