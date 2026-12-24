/*
    kf::ui::TextBox - Kalibre's own box to type a line, or a page, into (stage 5b, layer 5,
    decision 0197): the search boxes, the Articulation Manager's delay, the
    Studio's ports, a slider's value typed in, a track's name.

    The keys a musician's hands know move the caret and choose (with Shift, by
    words with Alt or Ctrl, to the ends with Command on the Mac); a double-click
    takes a word, a triple-click the line; what's typed is undone in steps (a
    pause of a fifth of a second, a click or a moved caret starts a new one); a
    right-click gives Cut, Copy, Paste, Delete, Select All, Undo and Redo; what
    may be typed can be limited; and it tells, a moment later and in this order,
    onTextChange, onReturnKey, onEscapeKey, onFocusLost. Its words, caret and
    chosen part sit inside its border and indents, scrolled to keep the caret
    seen. Held key by key to the answers kept in Tests/App/References
    (Tests/App/TestOwnUi.cpp).

    Letters are laid out by the drawing's own shaper (kf::draw::measurer():
    kerning, joined letters, right to left), so the caret stands where the
    letters are drawn. What the system types (an accent held down, Japanese,
    Chinese or Korean input, dictation, the emoji picker) comes in through
    TextInput; a screen reader reads and moves it through the same.

    One line, or a page of them (setMultiLine, decision 0216: the Notepad's): words
    wrapped to its width, Return a new line, up and down by rows, scrolled by the
    wheel and to keep the caret seen (scrollPosition and onScroll, for a scroll
    bar beside it). Only the paragraph typed into is laid out again.
    The message thread only.
*/
#pragma once
#include "Controls.h"
#include "Messages.h"
#include <algorithm>
#include <memory>
#include <optional>

namespace kf::ui
{
class TextBox : public View, public TextInput, private Timer
{
public:
    TextBox();
    ~TextBox() override;

    // Its words. Set, the undo steps are forgotten; told (onTextChange) only if asked.
    void setText (const String&, bool sendTextChangeMessage = true);
    const String& getText() const { return words; }
    void clear();
    bool isEmpty() const { return words.isEmpty(); }
    int getTotalNumChars() const { return count; }

    // Shown, faint, while it's empty and not being typed into.
    void setTextToShowWhenEmpty (const String& t, draw::Colour c) { hint = t; hintColour = c; repaint(); }
    const String& getTextToShowWhenEmpty() const { return hint; }

    // At most maxLength characters (0: any number), only these (empty: any).
    void setInputRestrictions (int maxLength, const String& allowed = {}) { limit = maxLength; allowedChars = allowed; }
    void setJustification (int j);   // draw::Justify; topLeft at first
    int getJustificationType() const { return justify; }
    void setFont (draw::Font);
    draw::Font getFont() const;
    void setReadOnly (bool);
    bool isReadOnly() const { return readOnlyNow; }
    void setSelectAllWhenFocused (bool b) { selectAllOnFocus = b; }
    void setPopupMenuEnabled (bool b) { menuEnabled = b; }
    void setEscapeAndReturnKeysConsumed (bool b) { consumeEscAndReturn = b; }
    void setCaretVisible (bool);
    void setScrollToShowCursor (bool b) { keepCaretSeen = b; }
    void setKeyboardType (bool numbers) { numbersPad = numbers; }   // a keyboard for numbers, where the system has one
    struct Border { int top = 1, left = 1, bottom = 1, right = 3; };
    void setBorder (Border b) { border = b; resized(); }
    Border getBorder() const { return border; }
    void setIndents (int left, int top);
    int getLeftIndent() const { return leftIndent; }
    int getTopIndent() const { return topIndent; }

    // Its own colours; none: the look's.
    struct Colours
    {
        std::optional<draw::Colour> background, text, outline, focusedOutline, highlight, highlightedText, caret;
    };
    void setColours (const Colours& c) { own = c; repaint(); }
    const Colours& getColours() const { return own; }
    // What's used: its own, or the look's.
    draw::Colour backgroundColour() const;
    draw::Colour textColour() const;
    draw::Colour outlineColour() const;
    draw::Colour focusedOutlineColour() const;
    draw::Colour highlightColour() const;
    draw::Colour highlightedTextColour() const;
    draw::Colour caretColour() const;

    // A page of lines, from the top left, wrapped to its width; Return starts a new line
    // (onReturnKey isn't told). Line breaks are "\n" in getText, whatever came in.
    void setMultiLine (bool);
    bool isMultiLine() const { return page; }
    // How tall its words are with their indents, how far down they're scrolled, and told
    // when either changes (or its height).
    int contentHeight() const { return pageHeight; }
    int visibleHeight() const { return viewportHeight(); }
    int scrollPosition() const { return viewY; }
    void setScrollPosition (int);
    std::function<void()> onScroll;
    int rowCount() const { return page ? (int) rows.size() : 1; }   // as wrapped now

    std::function<void()> onTextChange, onReturnKey, onEscapeKey, onFocusLost;

    // The caret, and what's chosen (highlighted).
    int getCaretPosition() const { return caretPos; }
    void setCaretPosition (int);
    void moveCaretToEnd() { setCaretPosition (count); }
    Range getHighlightedRegion() const { return chosen; }
    void setHighlightedRegion (Range);
    String getHighlightedText() const { return getTextInRange (chosen); }
    String getTextInRange (Range) const;
    void insertTextAtCaret (const String&);
    // Where the caret is drawn for a character, and the character nearest a point (in the box).
    draw::Rect getCaretRectangleForCharIndex (int) const;
    draw::Rect getCaretRectangle() const { return getCaretRectangleForCharIndex (caretPos); }
    int getTextIndexAt (draw::Point) const;
    bool caretShown() const { return blink.shown; }   // blinking: drawn now

    // What the keys do (keyFunction); in one line, up and down go to its ends.
    bool moveCaretLeft (bool wholeWords, bool selecting);
    bool moveCaretRight (bool wholeWords, bool selecting);
    bool moveCaretUp (bool selecting) { return page ? moveByRows (-1, selecting) : moveCaretToStartOfLine (selecting); }
    bool moveCaretDown (bool selecting) { return page ? moveByRows (1, selecting) : moveCaretToEndOfLine (selecting); }
    bool pageUp (bool selecting) { return page ? moveByRows (-rowsSeen(), selecting) : moveCaretToStartOfLine (selecting); }
    bool pageDown (bool selecting) { return page ? moveByRows (rowsSeen(), selecting) : moveCaretToEndOfLine (selecting); }
    bool scrollUp() { return true; }
    bool scrollDown() { return true; }
    bool moveCaretToTop (bool selecting) { return moveCaretWithTransaction (0, selecting); }
    bool moveCaretToStartOfLine (bool selecting) { return moveCaretWithTransaction (page ? rows[rowOf (caretPos)].start : 0, selecting); }
    bool moveCaretToEnd (bool selecting) { return moveCaretWithTransaction (count, selecting); }
    bool moveCaretToEndOfLine (bool selecting) { return moveCaretWithTransaction (page ? lastPlaceIn (rows[rowOf (caretPos)]) : count, selecting); }
    bool deleteBackwards (bool wholeWords);
    bool deleteForwards (bool wholeWords);
    bool copyToClipboard();
    bool cutToClipboard();
    bool pasteFromClipboard();
    bool selectAll();
    bool undo() { return undoOrRedo (true); }
    bool redo() { return undoOrRedo (false); }
    void copy();
    void paste();
    void cut();

    void paint (draw::Canvas&) override;
    void paintOver (draw::Canvas&) override;
    void resized() override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseDoubleClick (const Mouse&) override;
    void mouseWheel (const Mouse&, const Wheel&) override;
    bool keyPressed (const Key&) override;
    void focusGained() override;
    void focusLost() override;
    void enablementChanged() override { repaint(); }
    void themeChanged() override { relayOut(); }
    String heardHelp() const override { return getTooltip(); }   // its tip, heard as help

    // TextInput: the system's typing and a screen reader.
    bool takesTyping() const override { return ! readOnlyNow; }
    bool readOnly() const override { return readOnlyNow; }
    bool numbersKeyboard() const override { return numbersPad; }
    Range chosenText() const override { return chosen; }
    void chooseText (Range r) override { setHighlightedRegion (r); }
    String textIn (Range r) const override { return getTextInRange (r); }
    void type (const String& t) override { insertTextAtCaret (t); }
    void setAllText (const String& t) override { setText (t); }
    int caretIndex() const override { return caretPos; }
    int characterCount() const override { return count; }
    draw::Rect caretArea (int index) const override { return getCaretRectangleForCharIndex (index); }
    int indexAt (draw::Point p) const override;
    std::vector<draw::Rect> textAreas (Range) const override;
    void underline (std::vector<Range> r) override { composing = std::move (r); repaint(); }
    const std::vector<Range>& underlined() const { return composing; }   // what the system is composing

private:
    String words;
    int count = 0;
    draw::LineLayout line;   // words laid out, in the font
    std::optional<draw::Font> font;
    String hint;
    draw::Colour hintColour;
    int limit = 0;
    String allowedChars;
    int justify = draw::topLeft;
    bool readOnlyNow = false, selectAllOnFocus = false, menuEnabled = true, consumeEscAndReturn = true;
    bool caretWanted = true, keepCaretSeen = true, numbersPad = false;
    bool wasFocused = false, menuActive = false;
    Border border;
    int leftIndent = 4, topIndent = 4;
    Colours own;
    std::vector<Range> composing;

    int caretPos = 0;
    Range chosen;
    enum class Dragging { notDragging, start, end } dragType = Dragging::notDragging;
    int viewX = 0, viewY = 0;   // how far its words are scrolled
    int holderWidth = 0;        // its words' width with its indents

    // Undo: inserts and removes, in steps.
    struct Edit
    {
        bool insert = true;
        int at = 0;
        String text;
        int caretBefore = 0, caretAfter = 0;
    };
    std::vector<std::vector<Edit>> undone, redoable;
    std::vector<Edit> current;
    double lastTransaction = 0;   // seconds

    // The caret's blinking: shown, hidden, every 380 ms.
    struct Blink : Timer
    {
        explicit Blink (TextBox& b) : box (b) {}
        void timerCallback() override;
        TextBox& box;
        bool shown = false;
    } blink { *this };

    // A page's rows: each paragraph (up to a line break) as it wraps, kept while its words,
    // the width and the font are the same; and every row in order, where it is in the words
    // and down the page.
    struct Wrapped { int start = 0, end = 0; String text; draw::LineLayout line; };   // from its paragraph's start
    struct Paragraph { std::u32string text; std::vector<Wrapped> wrapped; };
    struct Row { int start = 0, end = 0; bool endsParagraph = true; float top = 0, height = 0; const Wrapped* as = nullptr; };
    bool page = false;
    std::vector<std::unique_ptr<Paragraph>> paragraphs;
    std::vector<Row> rows;
    int wrappedTo = -1, pageHeight = 0, toldScroll = -1, toldHeight = -1, toldView = -1;
    draw::Font wrappedIn;
    float goalX = -1;   // where up and down aim for, while they follow one another
    void layOutPage();
    void wrap (Paragraph&, float width, const draw::Font&) const;
    size_t rowOf (int index) const;
    int lastPlaceIn (const Row& r) const { return r.endsParagraph ? r.end : std::max (r.start, r.end - 1); }
    float xIn (const Row&, int index) const;
    int nearestIn (const Row&, float x) const;
    bool moveByRows (int, bool selecting);
    int rowsSeen() const;
    void tellScroll();
    void paintPage (draw::Canvas&);

    std::shared_ptr<bool> alive;

    void timerCallback() override;   // every 350 ms while focused: a new undo step after a pause
    void relayOut();
    String shownText() const { return words; }
    float justificationOffset() const;      // the line's start, in its width
    float yOffset() const;
    int viewportWidth() const { return std::max (0, getWidth() - border.left - border.right); }
    int viewportHeight() const { return std::max (0, getHeight() - border.top - border.bottom); }
    int maximumTextWidth() const { return std::max (1, viewportWidth() - leftIndent - 2); }
    int maximumTextHeight() const { return std::max (1, viewportHeight() - topIndent); }
    float caretX (int index) const;   // in the line (justified), from the text's start
    float lineHeight() const;
    void checkLayout();
    void scrollToMakeSureCursorIsVisible();
    void updateCaretPosition();
    void newTransaction();
    bool undoOrRedo (bool undoing);
    void perform (Edit);
    void apply (const Edit&, bool forwards);
    void insertNow (const String&, int at, int caretAfter);
    void removeNow (Range, int caretAfter);
    void insert (const String&, int at, int caretAfter);
    void remove (Range, int caretAfter);
    void moveCaret (int);
    void moveCaretTo (int, bool selecting);
    bool moveCaretWithTransaction (int, bool selecting);
    void setSelection (Range);
    void textChanged();
    void post (std::function<void (TextBox&)>);
    int findWordBreakAfter (int) const;
    int findWordBreakBefore (int) const;
    void showMenu();
    bool caretShouldShow() const;
    draw::Point textOrigin() const;
    std::optional<bool> keyFunction (const Key&);
    bool clicksPlaceCaret() const;
    bool menuClick (const Mouse&) const;
};

} // namespace kf::ui
