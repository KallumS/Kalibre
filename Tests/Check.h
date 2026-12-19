// A test runner small enough to read in one go. No JUCE, no framework.
// From the family's apps (Miderator); show() added for containers.
#pragma once

#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace check
{
struct Test { const char* name; std::function<void()> fn; };
inline std::vector<Test>& all() { static std::vector<Test> t; return t; }
inline int& failures() { static int f = 0; return f; }
inline const char*& current() { static const char* c = ""; return c; }

struct Register { Register (const char* name, std::function<void()> fn) { all().push_back ({ name, std::move (fn) }); } };

inline void fail (const char* file, int line, const std::string& what)
{
    std::printf ("FAIL %s (%s:%d): %s\n", current(), file, line, what.c_str());
    std::fflush (stdout);   // seen even when a crash follows
    ++failures();
}

template <typename T>
void show (std::ostringstream& s, const T& v)
{
    if constexpr (requires { s << v; }) s << v;
    else if constexpr (requires { v.begin(); v.end(); })
    {
        s << "{";
        bool first = true;
        for (const auto& x : v) { if (! first) s << ", "; first = false; show (s, x); }
        s << "}";
    }
    else s << "(value)";
}

template <typename A, typename B>
std::string describe (const A& a, const B& b)
{
    std::ostringstream s;
    s << "got ";
    show (s, a);
    s << ", wanted ";
    show (s, b);
    return s.str();
}
template <typename T>
decltype (auto) kept (T&& v)
{
    if constexpr (std::is_copy_constructible_v<std::decay_t<T>>)
        return std::decay_t<T> (std::forward<T> (v));
    else
        return std::forward<T> (v);
}
} // namespace check

#define CHECK_CAT2(a, b) a##b
#define CHECK_CAT(a, b) CHECK_CAT2 (a, b)
#define TEST(name) \
    static void CHECK_CAT (test_, __LINE__)(); \
    static check::Register CHECK_CAT (reg_, __LINE__) (name, CHECK_CAT (test_, __LINE__)); \
    static void CHECK_CAT (test_, __LINE__)()
#define CHECK(cond) do { if (! (cond)) check::fail (__FILE__, __LINE__, #cond); } while (0)
// What CHECK_EQ compares is copied where it can be: (a) may give a
// reference into a temporary that's gone at the end of its line
// (valueOf (...).toStdString()), which Windows' CI read back as nothing and
// the address sanitizer calls use after scope. What can't be copied (an
// atomic) is kept by reference.
#define CHECK_EQ(a, b) do { const auto& va_ = check::kept (a); const auto& vb_ = check::kept (b); \
    if (! (va_ == vb_)) check::fail (__FILE__, __LINE__, std::string (#a " == " #b ": ") + check::describe (va_, vb_)); } while (0)
