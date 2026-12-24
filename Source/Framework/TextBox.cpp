// kf::ui::TextBox - a box to type a line, or a page, into (TextBox.h).
#include "TextBox.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace kf::ui
{
namespace
{
double now()
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

int roundToInt (float f) { return (int) std::lround (f); }

// What a character is, for moving by words: part of a word, a space, or anything else.
enum class Kind { space, other, word };
Kind kindOf (char32_t c) { return text::isLetterOrDigit (c) ? Kind::word : (text::isWhitespace (c) ? Kind::space : Kind::other); }

// What a double-click takes in as a word: letters, digits, and anything past ASCII.
bool inWord (char32_t c) { return text::isLetterOrDigit (c) || c > 128; }

// The right-click menu's items, by the numbers commands have always had.
enum MenuIds { del = 0x1002, cutId = 0x1003, copyId = 0x1004, pasteId = 0x1005, selectAllId = 0x1006, undoId = 0x1008, redoId = 0x1009 };
constexpr int mostEditsInAStep = 100;

// Line breaks as any system writes them, as "\n".
String asLines (const String& t) { return t.replace ("\r\n", "\n").replace ("\r", "\n"); }
}

namespace
{
void plainBackground (draw::Canvas& g, const TextBox& b)
{
    g.setColour (b.backgroundColour());
    g.fillAll();
}

void plainOutline (draw::Canvas& g, const TextBox& b)
{
    if (! b.isEnabled()) return;
    const bool focused = b.hasKeyboardFocus() && ! b.isReadOnly();
    g.setColour (focused ? b.focusedOutlineColour() : b.outlineColour());
    g.drawRect (b.localBounds(), focused ? 2.0f : 1.0f);
}
}

void Look::drawTextBoxBackground (draw::Canvas& g, const TextBox& b) { plainBackground (g, b); }
void Look::drawTextBoxOutline (draw::Canvas& g, const TextBox& b) { plainOutline (g, b); }

TextBox::TextBox() : alive (std::make_shared<bool> (true))
{
    setWantsKeyboardFocus (true);
    setMouseCursor (Cursor::Kind::iBeam);
    describe (Role::textBox, {});
    relayOut();
}

TextBox::~TextBox()
{
    *alive = false;
    stopTimer();
    blink.stopTimer();
}

// ---- What it holds ----

void TextBox::post (std::function<void (TextBox&)> f)
{
    messages::post ([stillHere = alive, this, f = std::move (f)] { if (*stillHere) f (*this); });
}

void TextBox::setText (const String& given, bool send)
{
    const auto newText = page ? asLines (given) : given;
    if (newText.length() == count && newText == words) return;
    auto oldCaret = caretPos;
    const bool wasAtEnd = oldCaret >= count;
    removeNow ({ 0, count }, caretPos);
    insertNow (newText, 0, caretPos);
    if (wasAtEnd) oldCaret = count;
    moveCaretTo (oldCaret, false);
    if (send) textChanged();
    checkLayout();
    scrollToMakeSureCursorIsVisible();
    undone.clear();
    redoable.clear();
    current.clear();
    repaint();
}

void TextBox::clear()
{
    removeNow ({ 0, count }, caretPos);
    checkLayout();
    undone.clear();
    redoable.clear();
    current.clear();
    repaint();
}

String TextBox::getTextInRange (Range r) const
{
    const int s = std::clamp (r.start, 0, count), e = std::clamp (r.end, 0, count);
    return e > s ? words.substring (s, e) : String();
}

void TextBox::setJustification (int j)
{
    if (justify == j) return;
    justify = j;
    relayOut();
    repaint();
}

void TextBox::setFont (draw::Font f)
{
    font = f;
    relayOut();
    scrollToMakeSureCursorIsVisible();
    repaint();
}

draw::Font TextBox::getFont() const
{
    if (font) return *font;
    auto* l = lookFor (*this);
    return l != nullptr ? l->textBoxFont() : draw::Font {};
}

void TextBox::setReadOnly (bool r)
{
    if (readOnlyNow == r) return;
    readOnlyNow = r;
    describe (r ? Role::text : Role::textBox, title(), description());
    if (auto* p = peer()) p->typingChanged();
    repaint();
}

void TextBox::setCaretVisible (bool v)
{
    if (caretWanted == v) return;
    caretWanted = v;
    updateCaretPosition();
}

void TextBox::setIndents (int left, int top)
{
    if (leftIndent == left && topIndent == top) return;
    leftIndent = left;
    topIndent = top;
    resized();
    repaint();
}

#define KF_COLOUR(name, field) \
    draw::Colour TextBox::name() const \
    { \
        if (own.field) return *own.field; \
        return (lookFor (*this) != nullptr ? lookFor (*this)->textBoxColours() : Look::TextBoxColours {}).field; \
    }
KF_COLOUR (backgroundColour, background)
KF_COLOUR (textColour, text)
KF_COLOUR (outlineColour, outline)
KF_COLOUR (focusedOutlineColour, focusedOutline)
KF_COLOUR (highlightColour, highlight)
KF_COLOUR (highlightedTextColour, highlightedText)
KF_COLOUR (caretColour, caret)
#undef KF_COLOUR

// ---- Where its words are ----

void TextBox::relayOut()
{
    if (page) { layOutPage(); checkLayout(); return; }
    line = draw::measurer().layOut (shownText(), getFont());
    checkLayout();
}

float TextBox::lineHeight() const { return line.height(); }

// Where the line starts across the box: as justified, but a line too long for it starts
// at its start, and a centred one is centred without the spaces at its end.
float TextBox::justificationOffset() const
{
    const auto alignment = (float) maximumTextWidth();
    if (count == 0)
    {
        if ((justify & draw::centredX) != 0) return std::max (0.0f, alignment * 0.5f);
        if ((justify & draw::right) != 0) return std::max (0.0f, alignment);
        return 0.0f;
    }
    if (alignment < line.width) return 0.0f;
    if ((justify & draw::centredX) != 0)
    {
        int last = count;
        while (last > 0 && text::isWhitespace (words[last - 1])) --last;
        const float withoutTrailing = line.carets[(size_t) last] - line.carets.front();
        return (alignment - withoutTrailing) / 2.0f;
    }
    if ((justify & draw::right) != 0) return alignment - line.width;
    return 0.0f;
}

float TextBox::caretX (int index) const
{
    index = std::clamp (index, 0, count);
    if (page) return xIn (rows[rowOf (index)], index);
    return justificationOffset() + (index < (int) line.carets.size() ? line.carets[(size_t) index] : 0.0f);
}

// Where the line stands down the box: at its top, bottom, or (the rest) its middle.
float TextBox::yOffset() const
{
    const auto bottomY = (float) maximumTextHeight();
    const auto height = lineHeight();
    if ((justify & draw::top) != 0 || height >= bottomY) return 0.0f;
    const auto bottom = std::max (0.0f, bottomY - height);
    if ((justify & draw::bottom) != 0) return bottom;
    return bottom * 0.5f;
}

// The words' width with their indents, and the scroll kept inside it.
void TextBox::checkLayout()
{
    const int vw = viewportWidth(), vh = viewportHeight();
    if (page)
    {
        holderWidth = vw;
        pageHeight = 2 * topIndent + (int) std::ceil (rows.back().top + rows.back().height);
        viewX = 0;
        viewY = std::clamp (viewY, 0, std::max (0, pageHeight - vh));
        tellScroll();
        return;
    }
    holderWidth = std::max (vw, (int) std::ceil (line.width) + leftIndent + 2);
    const int textBottom = topIndent + (int) std::ceil (yOffset() + lineHeight());
    const int holderHeight = std::max (textBottom, vh);
    viewX = std::clamp (viewX, 0, std::max (0, holderWidth - vw));
    viewY = std::clamp (viewY, 0, std::max (0, holderHeight - vh));
}

void TextBox::resized()
{
    relayOut();
    scrollToMakeSureCursorIsVisible();
}

// Where the line's top left is in the box: inside its border and indents, less the
// scroll, the line's place down it rounded to whole points.
draw::Point TextBox::textOrigin() const
{
    if (page) return { (float) (leftIndent + border.left), (float) (topIndent + border.top - viewY) };
    return { (float) (leftIndent + border.left - viewX),
             (float) (roundToInt ((float) topIndent + (float) border.top + yOffset()) - viewY) };
}

// The caret before a character: 2 points wide and the line's height, out to whole points.
draw::Rect TextBox::getCaretRectangleForCharIndex (int index) const
{
    if (page)
    {
        const auto& r = rows[rowOf (std::clamp (index, 0, count))];
        const auto from = textOrigin();
        // A space hanging past the edge: at the edge.
        return { from.x + std::floor (std::clamp (caretX (index), 0.0f, (float) maximumTextWidth())), from.y + r.top, 2.0f, r.height };
    }
    const float x = count == 0 ? justificationOffset() : caretX (index);
    const float left = std::floor (x), right = std::ceil (x + 2.0f);
    const auto origin = textOrigin();
    return { left + origin.x, origin.y, right - left, std::ceil (lineHeight()) };
}

// The character a point (in whole points, as a click gives it) is before: the first whose
// middle is right of it; past the line's bottom, or with no words, the end.
int TextBox::getTextIndexAt (draw::Point p) const
{
    const auto origin = textOrigin();
    const float x = (float) roundToInt (p.x) - origin.x;
    const float y = std::max (0.0f, (float) roundToInt (p.y) - origin.y);
    if (page)
    {
        const auto& last = rows.back();
        if (y >= last.top + last.height) return count;
        const auto after = std::upper_bound (rows.begin(), rows.end(), y, [] (float at, const Row& r) { return at < r.top; });
        return nearestIn (*std::prev (after), x);
    }
    if (count == 0 || y >= lineHeight()) return count;
    for (int i = 0; i < count; ++i)
        if (x < (caretX (i) + caretX (i + 1)) / 2.0f) return i;
    return count;
}

// A screen reader's or the system's point: kept inside the words' area first.
int TextBox::indexAt (draw::Point p) const
{
    if (page) return getTextIndexAt (p);
    const auto areas = textAreas ({ 0, count });
    if (areas.empty()) return getTextIndexAt (p);
    const auto& a = areas.front();
    return getTextIndexAt ({ std::clamp (p.x, a.x, a.right()), std::clamp (p.y, a.y, a.bottom()) });
}

std::vector<draw::Rect> TextBox::textAreas (Range r) const
{
    const int s = std::clamp (r.start, 0, count), e = std::clamp (r.end, 0, count);
    if (e <= s) return {};
    if (page)
    {
        std::vector<draw::Rect> areas;
        const auto from = textOrigin();
        for (size_t i = rowOf (s); i < rows.size() && rows[i].start < e; ++i)
        {
            const auto& r = rows[i];
            const float a = xIn (r, std::max (s, r.start)), b = xIn (r, std::min (e, r.end));
            const float left = std::floor (from.x + std::min (a, b));
            areas.push_back ({ left, from.y + r.top, std::ceil (from.x + std::max (a, b)) - left, r.height });
        }
        return areas;
    }
    // From the leftmost caret in the range to the rightmost (right to left text runs back).
    float lo = caretX (s), hi = lo;
    for (int i = s; i <= e; ++i) { lo = std::min (lo, caretX (i)); hi = std::max (hi, caretX (i)); }
    const auto origin = textOrigin();
    const float left = std::floor (lo + origin.x);
    return { { left, origin.y, std::ceil (hi + origin.x) - left, std::ceil (lineHeight()) } };
}

// Scrolled so the caret's seen: near the left edge (a twentieth of the width), a fifth of
// the width back; past the right (10 short of it), just far enough. Down the box, the
// words centred.
void TextBox::scrollToMakeSureCursorIsVisible()
{
    updateCaretPosition();
    if (! keepCaretSeen) return;
    const int vw = viewportWidth(), vh = viewportHeight();
    const auto caret = getCaretRectangle();
    if (page)
    {
        // Its row whole, with the page's own margin at its first and last.
        const auto& r = rows[rowOf (caretPos)];
        const int above = (int) std::floor (r.top), below = 2 * topIndent + (int) std::ceil (r.top + r.height);
        if (above < viewY) setScrollPosition (above);
        else if (below > viewY + vh) setScrollPosition (below - vh);
        return;
    }
    // The caret's place along the words, with their indent, unscrolled.
    const int caretInHolder = (int) caret.x - (border.left - viewX);
    const int relative = caretInHolder - viewX;
    int vx = viewX;
    const int w = getWidth();
    if (relative < std::max (1, roundToInt ((float) w * 0.05f)))
        vx += relative - roundToInt ((float) w * 0.2f);
    else if (relative > std::max (0, vw - 10))
        vx += relative + 10 - vw;
    vx = std::clamp (vx, 0, std::max (0, holderWidth + 8 - vw));
    const int textBottom = topIndent + (int) std::ceil (yOffset() + lineHeight());
    const int holderHeight = std::max (textBottom, vh);
    const int vy = (getHeight() - holderHeight - topIndent) / -2;
    const int newX = std::clamp (vx, 0, std::max (0, holderWidth - vw));
    const int newY = std::clamp (vy, 0, std::max (0, holderHeight - vh));
    if (newX != viewX || newY != viewY)
    {
        viewX = newX;
        viewY = newY;
        updateCaretPosition();
        repaint();
    }
}

// ---- The caret ----

bool TextBox::caretShouldShow() const { return hasKeyboardFocus(); }

void TextBox::updateCaretPosition()
{
    if (! caretWanted || getWidth() <= 0 || getHeight() <= 0)
    {
        blink.stopTimer();
        if (blink.shown) { blink.shown = false; repaint(); }
        return;
    }
    // Shown (if the keys are here), its blinking started again.
    blink.startTimer (380);
    blink.shown = caretShouldShow();
    repaint();
    if (auto* p = peer()) p->textChosenSaid();
}

void TextBox::Blink::timerCallback()
{
    shown = box.caretShouldShow() && ! shown;
    box.repaint();
}

void TextBox::moveCaret (int newCaretPos)
{
    goalX = -1;
    const int clamped = std::clamp (newCaretPos, 0, count);
    if (clamped == caretPos) return;
    caretPos = clamped;
    if (hasKeyboardFocus()) startTimer (350);
    scrollToMakeSureCursorIsVisible();
    updateCaretPosition();
    if (auto* p = peer()) p->textSaid();
}

void TextBox::setCaretPosition (int i) { moveCaretTo (i, false); }

void TextBox::setSelection (Range r)
{
    if (r == chosen) return;
    chosen = r;
    if (auto* p = peer()) p->textChosenSaid();
}

// The caret moved; choosing, the end of the chosen part nearest it goes with it (and
// becomes the other end if it passes it); else nothing's chosen.
void TextBox::moveCaretTo (int newPosition, bool selecting)
{
    if (selecting)
    {
        moveCaret (newPosition);
        if (dragType == Dragging::notDragging)
            dragType = std::abs (caretPos - chosen.start) < std::abs (caretPos - chosen.end) ? Dragging::start : Dragging::end;
        if (dragType == Dragging::start)
        {
            if (caretPos >= chosen.end) dragType = Dragging::end;
            setSelection ({ std::min (caretPos, chosen.end), std::max (caretPos, chosen.end) });
        }
        else
        {
            if (caretPos < chosen.start) dragType = Dragging::start;
            setSelection ({ std::min (caretPos, chosen.start), std::max (caretPos, chosen.start) });
        }
        repaint();
    }
    else
    {
        dragType = Dragging::notDragging;
        repaint();
        moveCaret (newPosition);
        setSelection ({ caretPos, caretPos });
    }
}

bool TextBox::moveCaretWithTransaction (int newPos, bool selecting)
{
    newTransaction();
    moveCaretTo (newPos, selecting);
    if (auto* p = peer()) p->endComposing();
    return true;
}

// Chosen with the caret at its end, or at its start if it was already where the range ends.
void TextBox::setHighlightedRegion (Range r)
{
    if (r == chosen) return;
    const bool cursorAtStart = r.end == chosen.start || r.end == chosen.end;
    moveCaretTo (cursorAtStart ? r.end : r.start, false);
    moveCaretTo (cursorAtStart ? r.start : r.end, true);
}

bool TextBox::moveCaretLeft (bool wholeWords, bool selecting)
{
    return moveCaretWithTransaction (wholeWords ? findWordBreakBefore (caretPos) : caretPos - 1, selecting);
}

bool TextBox::moveCaretRight (bool wholeWords, bool selecting)
{
    return moveCaretWithTransaction (wholeWords ? findWordBreakAfter (caretPos) : caretPos + 1, selecting);
}

// By words, looking at most 512 characters along: past any spaces, past the run of one
// kind after them, and (going right) past the spaces after that.
int TextBox::findWordBreakAfter (int position) const
{
    const auto t = getTextInRange ({ position, position + 512 });
    const int length = t.length();
    int i = 0;
    const auto skip = [&] (auto same) { while (i < length && same (t[i])) ++i; };
    const auto isSpace = [] (char32_t c) { return text::isWhitespace (c); };
    skip (isSpace);
    const auto kind = kindOf (t[i]);
    skip ([kind] (char32_t c) { return kindOf (c) == kind; });
    skip (isSpace);
    return position + i;
}

int TextBox::findWordBreakBefore (int position) const
{
    if (position <= 0) return 0;
    const int from = std::max (0, position - 512);
    const auto t = getTextInRange ({ from, position });
    int i = position - from;
    const auto skip = [&] (auto same) { while (i > 0 && same (t[i - 1])) --i; };
    skip ([] (char32_t c) { return text::isWhitespace (c); });
    if (i > 0)
    {
        const auto kind = kindOf (t[i - 1]);
        skip ([kind] (char32_t c) { return kindOf (c) == kind; });
    }
    return from + i;
}

// ---- Typing, and undoing it ----

// What's typed is undone in steps: a step ends after a fifth of a second's pause, a click,
// a moved caret, or the clipboard, and holds at most about a hundred edits.
void TextBox::newTransaction()
{
    lastTransaction = now();
    if (! current.empty())
    {
        undone.push_back (std::move (current));
        current.clear();
    }
}

void TextBox::timerCallback()
{
    if (! wasFocused && hasKeyboardFocus()) wasFocused = true;
    if (now() > lastTransaction + 0.2) newTransaction();
}

void TextBox::insertNow (const String& t, int at, int caretAfter)
{
    if (t.isEmpty()) return;
    at = std::clamp (at, 0, count);
    words = words.substring (0, at) + t + words.substring (at);
    count = words.length();
    relayOut();
    moveCaretTo (caretAfter, false);
    repaint();
}

void TextBox::removeNow (Range r, int caretAfter)
{
    const int s = std::clamp (r.start, 0, count), e = std::clamp (r.end, 0, count);
    if (e <= s) return;
    words = words.substring (0, s) + words.substring (e);
    count = words.length();
    relayOut();
    moveCaretTo (caretAfter, false);
    repaint();
}

void TextBox::apply (const Edit& e, bool forwards)
{
    const Range r { e.at, e.at + e.text.length() };
    if (e.insert)
    {
        if (forwards) insertNow (e.text, e.at, e.caretAfter);
        else removeNow (r, e.caretBefore);
    }
    else if (forwards)
        removeNow (r, e.caretAfter);
    else
    {
        // Words taken out, put back: then the caret where it was before.
        words = words.substring (0, e.at) + e.text + words.substring (e.at);
        count = words.length();
        relayOut();
        moveCaretTo (e.caretBefore, false);
    }
}

void TextBox::perform (Edit e)
{
    if ((int) current.size() > mostEditsInAStep) newTransaction();
    redoable.clear();
    apply (e, true);
    current.push_back (std::move (e));
}

void TextBox::insert (const String& t, int at, int caretAfter)
{
    if (t.isEmpty()) return;
    if (! readOnlyNow) perform ({ true, at, t, caretPos, caretAfter });
    else insertNow (t, at, caretAfter);
}

void TextBox::remove (Range r, int caretAfter)
{
    if (r.isEmpty()) return;
    if (! readOnlyNow) perform ({ false, r.start, getTextInRange (r), caretPos, caretAfter });
    else removeNow (r, caretAfter);
}

bool TextBox::undoOrRedo (bool undoing)
{
    if (readOnlyNow) return false;
    newTransaction();
    auto& from = undoing ? undone : redoable;
    auto& to = undoing ? redoable : undone;
    if (from.empty()) return false;
    auto step = std::move (from.back());
    from.pop_back();
    if (undoing)
        for (auto it = step.rbegin(); it != step.rend(); ++it) apply (*it, false);
    else
        for (auto& e : step) apply (e, true);
    to.push_back (std::move (step));
    repaint();
    textChanged();
    scrollToMakeSureCursorIsVisible();
    return true;
}

// Typed or pasted in place of what's chosen: only the characters allowed, no more than
// fit in the length allowed, line breaks as spaces.
void TextBox::insertTextAtCaret (const String& t)
{
    String filtered = t;
    if (allowedChars.isNotEmpty()) filtered = filtered.retainCharacters (allowedChars);
    if (limit > 0) filtered = filtered.substring (0, std::max (0, limit - (count - chosen.length())));
    const auto newText = page ? asLines (filtered) : filtered.replaceCharacters ("\r\n", "  ");
    const int insertIndex = chosen.start;
    const int newCaretPos = insertIndex + newText.length();
    remove (chosen, newText.isNotEmpty() ? newCaretPos - 1 : newCaretPos);
    insert (newText, insertIndex, newCaretPos);
    textChanged();
}

void TextBox::textChanged()
{
    checkLayout();
    post ([] (TextBox& b) { if (b.onTextChange) b.onTextChange(); });
    if (auto* p = peer()) p->textSaid();
}

bool TextBox::deleteBackwards (bool wholeWords)
{
    if (wholeWords) moveCaretTo (findWordBreakBefore (caretPos), true);
    else if (chosen.isEmpty() && chosen.start > 0) setSelection ({ chosen.end - 1, chosen.end });
    cut();
    return true;
}

bool TextBox::deleteForwards (bool)
{
    if (chosen.isEmpty() && chosen.start < count) setSelection ({ chosen.start, chosen.start + 1 });
    cut();
    return true;
}

void TextBox::copy()
{
    if (hidesText()) return;
    const auto t = getHighlightedText();
    if (t.isNotEmpty()) clipboard().copyText (t);
}

void TextBox::paste()
{
    if (readOnlyNow) return;
    const auto clip = clipboard().text();
    if (clip.isNotEmpty()) insertTextAtCaret (clip);
}

void TextBox::cut()
{
    if (readOnlyNow) return;
    moveCaret (chosen.end);
    insertTextAtCaret ({});
}

bool TextBox::copyToClipboard() { newTransaction(); copy(); return true; }
bool TextBox::cutToClipboard() { newTransaction(); copy(); cut(); return true; }
bool TextBox::pasteFromClipboard() { newTransaction(); paste(); return true; }

bool TextBox::selectAll()
{
    newTransaction();
    moveCaretTo (count, false);
    moveCaretTo (0, true);
    return true;
}

// ---- Keys ----

namespace
{
const Key copyKey ('C', Modifiers::command), selectAllKey ('A', Modifiers::command);
}

// The keys that move the caret, choose, delete and use the clipboard and undo, in the order
// they're looked for: Shift chooses as it moves; Alt or Ctrl, by words (or to the ends,
// with Home and End); on the Mac, Command and an arrow to the ends; two modifiers at once
// leave most of them alone. Whether the key was one of them, and what its function said.
std::optional<bool> TextBox::keyFunction (const Key& key)
{
    using M = Modifiers;
    const auto mods = key.modifiers();
    const bool shift = mods.isShiftDown();
    const bool ctrlOrAlt = mods.isCtrlDown() || mods.isAltDown();
    int held = (mods.isCtrlDown() ? 1 : 0) + (mods.isAltDown() ? 1 : 0);
    const int code = key.code();

    if (key == Key (Key::down, M::ctrl) && scrollUp()) return true;
    if (key == Key (Key::up, M::ctrl) && scrollDown()) return true;
   #if defined (__APPLE__)
    if (mods.isCommandDown() && ! ctrlOrAlt)
    {
        if (code == Key::up) return moveCaretToTop (shift);
        if (code == Key::down) return moveCaretToEnd (shift);
        if (code == Key::left) return moveCaretToStartOfLine (shift);
        if (code == Key::right) return moveCaretToEndOfLine (shift);
    }
    if (mods.isCommandDown()) ++held;
   #endif
    if (held < 2)
    {
        if (code == Key::left) return moveCaretLeft (ctrlOrAlt, shift);
        if (code == Key::right) return moveCaretRight (ctrlOrAlt, shift);
        if (code == Key::home) return ctrlOrAlt ? moveCaretToTop (shift) : moveCaretToStartOfLine (shift);
        if (code == Key::end) return ctrlOrAlt ? moveCaretToEnd (shift) : moveCaretToEndOfLine (shift);
    }
    if (held == 0)
    {
        if (code == Key::up) return moveCaretUp (shift);
        if (code == Key::down) return moveCaretDown (shift);
        if (code == Key::pageUp) return pageUp (shift);
        if (code == Key::pageDown) return pageDown (shift);
    }
    if (key == copyKey || key == Key (Key::insert, M::ctrl)) return copyToClipboard();
    if (key == Key ('X', M::command) || key == Key (Key::deleteForward, M::shift)) return cutToClipboard();
    if (key == Key ('V', M::command) || key == Key (Key::insert, M::shift)) return pasteFromClipboard();
    if (held < 2)
    {
        if (code == Key::backspace) return deleteBackwards (ctrlOrAlt);
        if (code == Key::deleteForward) return deleteForwards (ctrlOrAlt);
    }
    if (key == selectAllKey) return selectAll();
    if (key == Key ('Z', M::command)) return undo();
    if (key == Key ('Y', M::command) || key == Key ('Z', M::command | M::shift)) return redo();
    return std::nullopt;
}

// Read-only, only Copy and Select All. A key with a function is taken, whatever the function
// answered; then Return and Escape (told a moment later, taken unless asked not to), then
// a character typed.
bool TextBox::keyPressed (const Key& key)
{
    if (readOnlyNow && key != copyKey && key != selectAllKey) return false;
    if (keyFunction (key).has_value()) return true;
    const int code = key.code();

    if (page && code == Key::enter && ! key.modifiers().isCommandDown() && ! key.modifiers().isCtrlDown() && ! key.modifiers().isAltDown())
    {
        newTransaction();
        insertTextAtCaret ("\n");
        return true;
    }
    if (key == Key::enter)
    {
        newTransaction();
        post ([] (TextBox& b) { if (b.onReturnKey) b.onReturnKey(); });
        return consumeEscAndReturn;
    }
    if (code == Key::escape)
    {
        newTransaction();
        moveCaretTo (caretPos, false);
        post ([] (TextBox& b) { if (b.onEscapeKey) b.onEscapeKey(); });
        return consumeEscAndReturn;
    }
    if (key.character() >= ' ')
    {
        insertTextAtCaret (String::charToString (key.character()));
        lastTransaction = now();
        return true;
    }
    return false;
}

// ---- The mouse ----

// The right-click menu: Cut and Copy (not for a password's dots), Paste, Delete, Select
// All, and Undo and Redo where it can be typed into; each greyed where it can't be used.
void TextBox::showMenu()
{
    const bool writable = ! readOnlyNow;
    struct Item { int id; const char* words; bool usable; };
    const auto add = [] (Menu& m, std::initializer_list<Item> items)
    {
        for (const auto& i : items) m.addItem (i.id, i.words, i.usable);
    };
    Menu m;
    if (! hidesText()) add (m, { { cutId, "Cut", writable }, { copyId, "Copy", ! chosen.isEmpty() } });
    add (m, { { pasteId, "Paste", writable }, { del, "Delete", writable } });
    m.addSeparator();
    add (m, { { selectAllId, "Select All", true } });
    m.addSeparator();
    if (writable) add (m, { { undoId, "Undo", ! undone.empty() || ! current.empty() }, { redoId, "Redo", ! redoable.empty() } });
    auto* p = peer();
    if (p == nullptr) return;
    menuActive = true;
    MenuShape shape;
    shape.atPointer = true;
    p->showMenu (m, shape, [stillHere = alive, this] (int result)
    {
        if (! *stillHere) return;
        menuActive = false;
        switch (result)
        {
            case cutId: cutToClipboard(); break;
            case copyId: copyToClipboard(); break;
            case pasteId: pasteFromClipboard(); break;
            case del: cut(); break;
            case selectAllId: selectAll(); break;
            case undoId: undo(); break;
            case redoId: redo(); break;
            default: break;
        }
    });
}

// A click that chose everything as the keys came here doesn't move the caret: only once
// it's been clicked in (or if it doesn't choose all on focus).
bool TextBox::clicksPlaceCaret() const { return wasFocused || ! selectAllOnFocus; }

bool TextBox::menuClick (const Mouse& e) const { return menuEnabled && e.isPopupMenu(); }

void TextBox::mouseDown (const Mouse& e)
{
    newTransaction();
    if (! clicksPlaceCaret()) return;
    if (menuClick (e)) { showMenu(); return; }
    moveCaretTo (getTextIndexAt (e.position), e.mods.isShiftDown());
    if (auto* p = peer()) p->endComposing();
}

void TextBox::mouseDrag (const Mouse& e)
{
    if (clicksPlaceCaret() && ! menuClick (e)) moveCaretTo (getTextIndexAt (e.position), true);
}

void TextBox::mouseUp (const Mouse& e)
{
    newTransaction();
    startTimer (350);
    if (clicksPlaceCaret() && ! e.movedSinceDown && ! menuClick (e)) moveCaret (getTextIndexAt (e.position));
    wasFocused = true;
}

// Two clicks choose the word under the pointer, three its line, four everything.
void TextBox::mouseDoubleClick (const Mouse& e)
{
    int end = getTextIndexAt (e.position);
    int start = 0;
    if (e.clicks > 3)
        end = count;
    else
    {
        const auto widen = [&] (auto takes)
        {
            while (end < count && takes (words[end])) ++end;
            while (start > 0 && takes (words[start - 1])) --start;
        };
        while (end < count && inWord (words[end])) ++end;
        start = end;
        widen (inWord);
        if (e.clicks > 2) widen ([] (char32_t c) { return c != '\r' && c != '\n'; });
    }
    moveCaretTo (end, false);
    moveCaretTo (start, true);
}

// ---- Keys coming and going ----

void TextBox::focusGained()
{
    newTransaction();
    if (selectAllOnFocus)
    {
        moveCaretTo (0, false);
        moveCaretTo (count, true);
    }
    if (! wasFocused && hasKeyboardFocus()) wasFocused = true;
    if (focusCause() == Focus::mouse && selectAllOnFocus) wasFocused = false;
    repaint();
    updateCaretPosition();
}

void TextBox::focusLost()
{
    newTransaction();
    wasFocused = false;
    stopTimer();
    composing.clear();
    updateCaretPosition();
    post ([] (TextBox& b) { if (b.onFocusLost) b.onFocusLost(); });
    repaint();
}

// ---- Drawing ----

void TextBox::paint (draw::Canvas& g)
{
    if (auto* l = lookFor (*this)) l->drawTextBoxBackground (g, *this);
    else plainBackground (g, *this);

    const draw::Rect port { (float) border.left, (float) border.top, (float) viewportWidth(), (float) viewportHeight() };
    if (port.empty()) return;
    g.save();
    g.clipTo (port);
    if (page) { paintPage (g); g.restore(); return; }
    const float ox = (float) (border.left - viewX + leftIndent);
    const float oy = (float) (border.top - viewY + topIndent) + yOffset();
    const auto f = getFont();
    const float h = lineHeight();

    float selLeft = 0, selRight = 0;
    if (! chosen.isEmpty() && count > 0)
    {
        selLeft = ox + std::min (caretX (chosen.start), caretX (chosen.end));
        selRight = ox + std::max (caretX (chosen.start), caretX (chosen.end));
        g.setColour (highlightColour().withMultipliedAlpha (hasKeyboardFocus() ? 1.0f : 0.5f));
        g.fillRect ({ selLeft, oy, selRight - selLeft, h });
    }
    if (count > 0)
    {
        g.setFont (f);
        // The whole line at once, from where its leftmost letter stands.
        const float lineLeft = *std::min_element (line.carets.begin(), line.carets.end());
        const draw::Rect where { ox + justificationOffset() + lineLeft, oy, line.width + 1000.0f, h };
        const auto drawIn = [&] (draw::Rect clip, draw::Colour c)
        {
            if (clip.w <= 0) return;
            g.save();
            g.clipTo (clip);
            g.setColour (c);
            g.drawText (words, where, draw::topLeft, false);
            g.restore();
        };
        if (selRight > selLeft)
        {
            // Left to right: each part drawn where it stands in the line, in its colour;
            // otherwise (right to left, mixed) the whole line clipped into three.
            bool forwards = true;
            for (size_t i = 1; i < line.carets.size(); ++i) forwards = forwards && line.carets[i] >= line.carets[i - 1];
            const int s0 = std::min (chosen.start, chosen.end), s1 = std::max (chosen.start, chosen.end);
            if (forwards)
            {
                const auto part = [&] (int from, int to, draw::Colour c)
                {
                    if (to <= from) return;
                    g.setColour (c);
                    g.drawText (words.substring (from, to), { ox + caretX (from), oy, line.width + 1000.0f, h }, draw::topLeft, false);
                };
                part (0, s0, textColour());
                part (s0, s1, highlightedTextColour());
                part (s1, count, textColour());
            }
            else
            {
                drawIn ({ port.x, port.y, selLeft - port.x, port.h }, textColour());
                drawIn ({ selLeft, port.y, selRight - selLeft, port.h }, highlightedTextColour());
                drawIn ({ selRight, port.y, port.right() - selRight, port.h }, textColour());
            }
        }
        else
        {
            g.setColour (textColour());
            g.drawText (words, where, draw::topLeft, false);
        }
        // What the system is composing: a dotted line under it, on the baseline, 3 on and 3 off from its end.
        for (const auto& r : composing)
        {
            const int startX = roundToInt (ox + caretX (r.start)), endX = roundToInt (ox + caretX (r.end));
            const float baseline = (float) roundToInt (oy + line.ascent + 0.5f);
            g.setColour (textColour());
            for (int x = startX; x < endX; ++x)
                if (((x - endX) / 3) % 2 == 0) g.fillRect ({ (float) x, baseline, 1.0f, 1.0f });
        }
    }
    if (blink.shown)
    {
        const auto c = getCaretRectangle();
        g.setColour (caretColour());
        g.fillRect ({ c.x, c.y, 2.0f, c.h });
    }
    g.restore();
}

void TextBox::paintOver (draw::Canvas& g)
{
    if (hint.isNotEmpty() && ! hasKeyboardFocus() && count == 0)
    {
        g.setColour (hintColour);
        g.setFont (getFont());
        const draw::Rect area { (float) (border.left + leftIndent), (float) (border.top + topIndent),
                                (float) (viewportWidth() - leftIndent), (float) (viewportHeight() - topIndent) };
        if (! area.empty()) g.drawText (hint, area, justify, true);
    }
    if (auto* l = lookFor (*this)) l->drawTextBoxOutline (g, *this);
    else plainOutline (g, *this);
}

// ---- A page of lines (0216) ----

void TextBox::setMultiLine (bool b)
{
    if (page == b) return;
    page = b;
    paragraphs.clear();
    if (page) words = asLines (words);
    else rows.clear();
    count = words.length();
    viewX = viewY = 0;
    relayOut();
    moveCaretTo (caretPos, false);
    repaint();
}

// The paragraphs wrapped, those whose words are as they were kept: from the first and back
// from the last, so typing in one lays out that one.
void TextBox::layOutPage()
{
    const auto font = getFont();
    const int width = maximumTextWidth();
    if (width != wrappedTo || ! (font == wrappedIn)) paragraphs.clear();
    wrappedTo = width;
    wrappedIn = font;

    std::vector<std::u32string> texts (1);
    for (const auto c : words.characters())
        if (c == U'\n') texts.emplace_back();
        else texts.back() += c;

    const size_t most = std::min (texts.size(), paragraphs.size());
    size_t front = 0, back = 0;
    while (front < most && paragraphs[front]->text == texts[front]) ++front;
    while (back < most - front && paragraphs[paragraphs.size() - 1 - back]->text == texts[texts.size() - 1 - back]) ++back;
    std::vector<std::unique_ptr<Paragraph>> now (texts.size());
    for (size_t i = 0; i < front; ++i) now[i] = std::move (paragraphs[i]);
    for (size_t i = 0; i < back; ++i) now[now.size() - 1 - i] = std::move (paragraphs[paragraphs.size() - 1 - i]);
    for (size_t i = front; i < now.size() - back; ++i)
    {
        now[i] = std::make_unique<Paragraph>();
        now[i]->text = std::move (texts[i]);
        wrap (*now[i], (float) width, font);
    }
    paragraphs = std::move (now);

    rows.clear();
    int at = 0;
    float y = 0;
    for (const auto& p : paragraphs)
    {
        for (const auto& w : p->wrapped)
        {
            const float h = std::ceil (w.line.height());
            rows.push_back ({ at + w.start, at + w.end, &w == &p->wrapped.back(), y, h, &w });
            y += h;
        }
        at += (int) p->text.size() + 1;   // and its line break
    }
}

// Broken after the last space that leaves the words before it inside the width (spaces may
// hang past it), or inside a word too long for a row.
void TextBox::wrap (Paragraph& p, float width, const draw::Font& f) const
{
    const auto& t = p.text;
    const int n = (int) t.size();
    const auto add = [&] (int from, int to)
    {
        Wrapped w { from, to, String::fromCharacters (t.substr ((size_t) from, (size_t) (to - from))), {} };
        w.line = draw::measurer().layOut (w.text, f);
        p.wrapped.push_back (std::move (w));
    };
    if (n == 0) { add (0, 0); return; }
    const auto whole = draw::measurer().layOut (String::fromCharacters (t), f);
    const auto x = [&] (int i) { return whole.carets[(size_t) std::min (i, (int) whole.carets.size() - 1)]; };
    int from = 0;
    while (from < n)
    {
        int end = n, breakAt = from;
        for (int i = from + 1; i <= n; ++i)
        {
            if (text::isWhitespace (t[(size_t) i - 1])) { breakAt = i; continue; }
            if (std::abs (x (i) - x (from)) <= width) continue;
            end = breakAt > from ? breakAt : std::max (from + 1, i - 1);
            break;
        }
        add (from, end);
        from = end;
    }
}

// The row a place in the words is on: at a wrap, the row that starts there.
size_t TextBox::rowOf (int index) const
{
    const auto after = std::upper_bound (rows.begin(), rows.end(), index, [] (int at, const Row& r) { return at < r.start; });
    return after == rows.begin() ? 0 : (size_t) std::distance (rows.begin(), after) - 1;
}

float TextBox::xIn (const Row& r, int index) const
{
    const auto& carets = r.as->line.carets;
    if (carets.empty()) return 0;
    return carets[(size_t) std::clamp (index - r.start, 0, (int) carets.size() - 1)];
}

int TextBox::nearestIn (const Row& r, float x) const
{
    int best = r.start;
    float off = std::abs (x - xIn (r, r.start));
    for (int i = r.start + 1; i <= lastPlaceIn (r); ++i)
        if (const float d = std::abs (x - xIn (r, i)); d < off) { off = d; best = i; }
    return best;
}

int TextBox::rowsSeen() const { return std::max (1, (int) ((float) viewportHeight() / std::max (1.0f, rows.front().height)) - 1); }

// Up or down by rows, to the letter nearest where the caret was before the first of them;
// past the first row its start, past the last the end.
bool TextBox::moveByRows (int by, bool selecting)
{
    const float x = goalX >= 0 ? goalX : caretX (caretPos);
    const int to = (int) rowOf (caretPos) + by;
    if (to < 0) return moveCaretWithTransaction (0, selecting);
    if (to >= (int) rows.size()) return moveCaretWithTransaction (count, selecting);
    moveCaretWithTransaction (nearestIn (rows[(size_t) to], x), selecting);
    goalX = x;
    return true;
}

void TextBox::setScrollPosition (int y)
{
    const int to = page ? std::clamp (y, 0, std::max (0, pageHeight - viewportHeight())) : viewY;
    if (to == viewY) return;
    viewY = to;
    repaint();
    if (auto* p = peer()) p->textChosenSaid();   // where the caret's seen has moved
    tellScroll();
}

void TextBox::tellScroll()
{
    if (viewY == toldScroll && pageHeight == toldHeight && viewportHeight() == toldView) return;
    toldScroll = viewY;
    toldHeight = pageHeight;
    toldView = viewportHeight();
    if (onScroll) onScroll();
}

// A page scrolls by the wheel, as a scroll view does; at its end, what holds it may.
void TextBox::mouseWheel (const Mouse& m, const Wheel& w)
{
    const int was = viewY;
    if (page && w.deltaY != 0 && ! m.mods.isAltDown() && ! m.mods.isCtrlDown() && ! m.mods.isCommandDown())
    {
        const float by = w.deltaY * 14.0f * 16.0f;
        setScrollPosition (viewY - roundToInt (by < 0 ? std::min (by, -1.0f) : std::max (by, 1.0f)));
    }
    if (viewY == was) passWheelOn();
}

// Only the rows that show.
void TextBox::paintPage (draw::Canvas& g)
{
    const auto origin = textOrigin();
    const float foot = (float) (border.top + viewportHeight());
    const auto f = getFont();
    const auto ground = highlightColour().withMultipliedAlpha (hasKeyboardFocus() ? 1.0f : 0.5f);
    const auto first = std::upper_bound (rows.begin(), rows.end(), (float) border.top - origin.y, [] (float at, const Row& r) { return at < r.top + r.height; });
    for (auto it = first; it != rows.end() && origin.y + it->top < foot; ++it)
    {
        const auto& r = *it;
        const float y = origin.y + r.top;
        const int s = std::max (chosen.start, r.start), e = std::min (chosen.end, r.end);
        const bool breakChosen = r.endsParagraph && chosen.start <= r.end && chosen.end > r.end;
        const float a = xIn (r, s), b = xIn (r, std::max (s, e));
        const float left = origin.x + std::min (a, b), right = origin.x + std::max (a, b) + (breakChosen ? 5.0f : 0.0f);
        if (e > s || breakChosen)
        {
            g.setColour (ground);
            g.fillRect ({ left, y, right - left, r.height });
        }
        if (r.end > r.start)
        {
            g.setFont (f);
            const auto& carets = r.as->line.carets;
            const draw::Rect where { origin.x + *std::min_element (carets.begin(), carets.end()), y, r.as->line.width + 1000.0f, r.height };
            g.setColour (textColour());
            g.drawText (r.as->text, where, draw::topLeft, false);
            if (e > s && highlightedTextColour() != textColour())
            {
                g.save();
                g.clipTo ({ left, y, right - left, r.height });
                g.setColour (ground);
                g.fillRect ({ left, y, right - left, r.height });
                g.setColour (highlightedTextColour());
                g.drawText (r.as->text, where, draw::topLeft, false);
                g.restore();
            }
        }
        // What the system is composing, underlined as in one line.
        for (const auto& c : composing)
        {
            const int from = std::max (c.start, r.start), to = std::min (c.end, r.end);
            if (to <= from) continue;
            const int startX = roundToInt (origin.x + xIn (r, from)), endX = roundToInt (origin.x + xIn (r, to));
            g.setColour (textColour());
            for (int px = startX; px < endX; ++px)
                if (((px - endX) / 3) % 2 == 0) g.fillRect ({ (float) px, (float) roundToInt (y + r.as->line.ascent + 0.5f), 1.0f, 1.0f });
        }
    }
    if (blink.shown)
    {
        const auto c = getCaretRectangle();
        g.setColour (caretColour());
        g.fillRect (c);
    }
}

} // namespace kf::ui
