// kf::OwnedArray against JUCE's OwnedArray (0199 layer 7, piece 6, step 11): the same
// steps on each, what each holds and the order what goes is deleted in.
#include "Check.h"
#include "OwnedArray.h"

#include <juce_core/juce_core.h>

#include <string>
#include <vector>

namespace
{
struct Item
{
    Item (int n, std::vector<std::string>& l) : id (n), log (l) {}
    ~Item() { log.push_back ("deleted " + std::to_string (id) + (seenBy ? " (still listed: " + std::to_string (seenBy()) + ")" : std::string())); }
    int id;
    std::vector<std::string>& log;
    std::function<int()> seenBy;   // how many the list holds as it's deleted
};

template <typename List>
std::vector<std::string> run()
{
    std::vector<std::string> log;
    auto say = [&log] (const std::string& s) { log.push_back (s); };
    {
        List list;
        auto held = [&list]
        {
            std::string s;
            for (auto* i : list) s += std::to_string (i->id) + " ";
            return s;
        };
        auto make = [&] (int n) { auto* i = new Item (n, log); i->seenBy = [&list] { return list.size(); }; return i; };
        for (int n = 1; n <= 6; ++n) list.add (make (n));
        say ("added: " + held());
        list.insert (2, make (10));
        list.insert (-1, make (11));
        list.insert (99, make (12));
        say ("inserted: " + held());
        list.remove (0);
        say ("removed 0: " + held());
        list.remove (99);
        say ("removed 99: " + held());
        list.removeObject (list[3]);
        say ("removed the fourth: " + held());
        list.removeRange (1, 3);
        say ("removed a range: " + held());
        list.set (0, make (20));
        list.set (50, make (21));
        say ("set: " + held());
        say ("the first, the last, out of range: " + std::to_string (list.getFirst()->id) + " " + std::to_string (list.getLast()->id)
             + " " + std::to_string (list[100] == nullptr) + " " + std::to_string (list[-1] == nullptr));
        say ("index of the second: " + std::to_string (list.indexOf (list[1])) + ", contains it: " + std::to_string (list.contains (list[1])));
        if (auto* kept = list.removeAndReturn (1)) { say ("kept apart: " + std::to_string (kept->id)); delete kept; }
        list.swap (0, 1);
        list.swap (0, 9);
        say ("swapped: " + held());
        for (int n = 30; n <= 34; ++n) list.add (make (n));
        list.removeLast (2);
        say ("removed the last two: " + held());
        say ("size " + std::to_string (list.size()) + ", empty " + std::to_string (list.isEmpty()));
        list.clear();
        say ("cleared: " + held() + "empty " + std::to_string (list.isEmpty()));
        for (int n = 40; n <= 43; ++n) list.add (make (n));
        say ("before it goes: " + held());
    }
    say ("gone");
    return log;
}
} // namespace

TEST ("kf::OwnedArray (0199 layer 7, piece 6, step 11): what it holds and the order it deletes in, step for step as JUCE's OwnedArray")
{
    const auto juce = run<juce::OwnedArray<Item>>();
    const auto own = run<kf::OwnedArray<Item>>();
    CHECK_EQ (own.size(), juce.size());
    int apart = 0;
    for (size_t i = 0; i < std::max (own.size(), juce.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(none)");
        const auto b = i < own.size() ? own[i] : std::string ("(none)");
        if (a != b) { ++apart; std::printf ("    %zu: JUCE \"%s\", Kalibre's \"%s\"\n", i, a.c_str(), b.c_str()); }
    }
    std::printf ("    %zu lines, %d apart\n", juce.size(), apart);
    CHECK_EQ (apart, 0);
}
