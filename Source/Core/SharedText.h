/*
    SharedText - a piece of text that copies share (decision 0142).

    A plug-in's saved settings can be megabytes (a sampler's), and every
    undo step keeps a copy of the whole song: 500 steps of a song with a few
    big plug-ins came to gigabytes, and each edit copied them all again. A
    plug-in's state, its B settings and its ARA state are kept in one of
    these: a copy shares the text, and setting a new one replaces it for that
    copy alone, so a song and its undo steps hold each state once.

    Reads as a std::string (`str()`, or where a std::string is wanted);
    never changed in place, only replaced. No JUCE in here (the core).
*/

#pragma once

#include <memory>
#include <ostream>
#include <string>

namespace kal
{

class SharedText
{
public:
    SharedText() = default;
    SharedText (std::string s) { set (std::move (s)); }
    SharedText (const char* s) { set (s != nullptr ? std::string (s) : std::string()); }
    SharedText& operator= (std::string s) { set (std::move (s)); return *this; }
    SharedText& operator= (const char* s) { set (s != nullptr ? std::string (s) : std::string()); return *this; }

    const std::string& str() const { static const std::string none; return text ? *text : none; }
    operator const std::string&() const { return str(); }
    bool empty() const { return text == nullptr || text->empty(); }
    size_t size() const { return text ? text->size() : 0; }
    const char* c_str() const { return str().c_str(); }
    // Whether two hold the very same text, not a copy of it (tests).
    bool sharesWith (const SharedText& other) const { return text != nullptr && text == other.text; }

    friend bool operator== (const SharedText& a, const SharedText& b) { return a.text == b.text || a.str() == b.str(); }
    friend bool operator== (const SharedText& a, const std::string& b) { return a.str() == b; }
    friend bool operator== (const SharedText& a, const char* b) { return a.str() == (b != nullptr ? b : ""); }
    friend std::ostream& operator<< (std::ostream& o, const SharedText& t) { return o << t.str(); }

private:
    void set (std::string s) { text = s.empty() ? nullptr : std::make_shared<const std::string> (std::move (s)); }
    std::shared_ptr<const std::string> text;
};

} // namespace kal
