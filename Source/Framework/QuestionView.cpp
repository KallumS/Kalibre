/*
    kf::ui::QuestionView - see QuestionView.h. A question's window with no icon: its
    size worked out from its words, fields and buttons, then each placed, then drawn.
*/

#include "QuestionView.h"

#include <algorithm>
#include <cmath>

namespace kf::ui
{

using Kind = Question::Field::Kind;

namespace
{
QuestionStyle styleNow() { return look() != nullptr ? look()->questionStyle() : QuestionStyle {}; }

float widthOf (const String& s, draw::Font f) { return draw::measurer().layOut (s, f).width; }

// A field with its label above it, 50 points high in all.
bool labelled (Kind k) { return k == Kind::text || k == Kind::choice; }
// A field that keeps its own size (and widens the window to fit it).
bool ownSize (Kind k) { return k == Kind::tick || k == Kind::view || k == Kind::lines || k == Kind::ticks; }

// Split at a character (never kept); `keepEmpty`: an empty piece between two is kept.
std::vector<String> splitAt (const String& s, char at, bool keepEmpty)
{
    std::vector<String> pieces;
    std::string piece;
    const auto finish = [&] { if (keepEmpty || ! piece.empty()) pieces.push_back (String (piece)); piece.clear(); };
    for (char c : s.toStdString())
    {
        if (c == at) finish();
        else if (c != '\r') piece += c;
    }
    finish();
    return pieces;
}

std::vector<String> wordsOf (const String& s)
{
    std::vector<String> words;
    std::string word;
    for (char c : s.toStdString())
    {
        if (c == ' ') { if (! word.empty()) words.push_back (String (word)); word.clear(); }
        else word += c;
    }
    if (! word.empty()) words.push_back (String (word));
    return words;
}

// Every line as long as fits this width, broken between words. A piece's paragraphs each
// start a line, but its first goes on from the last piece's last line (the title, then
// "\n\n" and the words).
WrappedText wrapAt (const std::vector<WrappedText::Piece>& pieces, float maxWidth)
{
    WrappedText out;
    for (auto& piece : pieces)
    {
        const auto paragraphs = splitAt (piece.text, '\n', true);
        const auto lineHeight = piece.lineHeight > 0 ? piece.lineHeight : draw::measurer().layOut ("Ag", piece.font).height();
        for (size_t p = 0; p < paragraphs.size(); ++p)
        {
            const auto words = wordsOf (paragraphs[p]);
            String line;
            const auto endLine = [&]
            {
                out.lines.push_back ({ line, piece.font.bold, widthOf (line, piece.font), lineHeight });
                line = {};
            };
            const bool goesOn = p == 0 && ! out.lines.empty() && &piece != &pieces.front();
            if (goesOn)
            {
                if (words.empty()) continue;
                line = out.lines.back().text;
                out.lines.pop_back();
            }
            for (auto& word : words)
            {
                const auto longer = line.isEmpty() ? word : line + " " + word;
                if (line.isNotEmpty() && widthOf (longer, piece.font) > maxWidth)
                {
                    endLine();
                    line = word;
                }
                else
                    line = longer;
            }
            endLine();
        }
    }
    for (auto& l : out.lines)
    {
        out.width = std::max (out.width, l.width);
        out.height += l.height;
    }
    return out;
}

// How uneven lines are: the mean of the square of each one's share left short of the longest.
float unevenness (const WrappedText& t)
{
    float longest = 0;
    for (auto& l : t.lines) longest = std::max (longest, l.width);
    float sum = 0;
    for (auto& l : t.lines)
    {
        const auto short_ = 1.0f - l.width / longest;
        sum += short_ * short_;
    }
    return sum / (float) t.lines.size();
}

// The narrowest letter's width (at least 1; 1 with none): how far each try narrows.
float narrowestLetter (const std::vector<WrappedText::Piece>& pieces)
{
    float narrowest = 1.0e9f;
    for (auto& p : pieces)
        for (char32_t c : p.text.characters())   // whole letters: a byte of one ("\xe2") is no text at all
            if (c != ' ' && c != '\n') narrowest = std::min (narrowest, std::max (1.0f, widthOf (String::charToString (c), p.font)));
    return narrowest > 1.0e8f ? 1.0f : narrowest;
}
} // namespace

// Balanced: tried narrower and narrower, a letter at a time, down to half the width,
// keeping the width whose lines are most even (stopping at one even enough, or at one
// that fits on a line).
WrappedText wrapText (const std::vector<WrappedText::Piece>& pieces, float maxWidth, bool balanced)
{
    if (! balanced) return wrapAt (pieces, maxWidth);
    const float step = narrowestLetter (pieces), narrowest = maxWidth / 2;
    float bestWidth = maxWidth, bestScore = 1.0e30f;
    for (float w = maxWidth; w > narrowest; w -= step)
    {
        const auto tried = wrapAt (pieces, w);
        if (tried.lines.size() < 2) return tried;
        const auto score = unevenness (tried);
        if (score < bestScore)
        {
            bestScore = score;
            bestWidth = w;
            if (score < 0.4f) break;
        }
    }
    return wrapAt (pieces, bestWidth);
}

// ---- its parts ----

// More words, under the fields: words read only, in a box sized by balanced lines, broken
// inside its border and indents (10 points narrower than the box), drawn in the look's box
// for words.
struct Words : View
{
    Words (const String& t, const QuestionStyle& s) : text (t), style (s)
    {
        setInterceptsMouseClicks (false, false);
        box.setReadOnly (true);
        bestWidth = 2 * (int) std::sqrt (s.messageHeight * widthOf (t, s.message));
    }
    void layOut (int width)
    {
        const std::vector<WrappedText::Piece> piece { { text, style.message, style.messageHeight } };
        const auto balanced = wrapText (piece, (float) width - 8.0f, true);
        setSize (width, std::min (width, (int) (balanced.height + style.messageHeight)));
        wrapped = wrapText (piece, (float) width - 10.0f, false);
    }
    void resized() override { box.setBounds (localBounds()); }
    void paint (draw::Canvas& c) override
    {
        if (look() != nullptr) look()->drawTextBoxBackground (c, box);
        c.setColour (style.text);
        c.setFont (style.message);
        float y = 5;
        for (auto& l : wrapped.lines)
        {
            c.drawText (l.text, { 5, y, (float) getWidth() - 10, l.height }, draw::Justify::centredLeft, false);
            y += l.height;
        }
        if (look() != nullptr) look()->drawTextBoxOutline (c, box);
    }
    String text;
    QuestionStyle style;
    WrappedText wrapped;
    TextBox box;   // not shown: what the look draws a box for words by
    int bestWidth = 0;
};

// Lines read through, a fixed number seen at once (the export queue, 0169).
struct LinesSeen : View
{
    static constexpr int rowHeight = 22;
    std::vector<String> lines;
    QuestionStyle style;
    void paint (draw::Canvas& c) override
    {
        c.setColour (style.text);
        c.setFont (style.message);
        for (size_t i = 0; i < lines.size(); ++i)
            c.drawText (lines[i], { 4, (float) i * rowHeight, (float) getWidth() - 8, (float) rowHeight }, draw::Justify::centredLeft, true);
    }
};

struct QuestionView::Part
{
    Kind kind;
    String name, label;
    std::unique_ptr<View> owned;            // a text box, a list, a tick, words, lines, ticks
    std::shared_ptr<View> held;             // a panel of Kalibre's own
    std::unique_ptr<View> inside;           // what a scrolled list shows
    std::vector<std::unique_ptr<TickBox>> ticks;
    View& view() const { return owned != nullptr ? *owned : *held; }
};

namespace
{
std::unique_ptr<TextBox> textField (const Question::Field& f, const QuestionStyle& style)
{
    auto box = std::make_unique<TextBox>();
    box->describe (Role::textBox, f.name);
    box->setSelectAllWhenFocused (true);
    box->setEscapeAndReturnKeysConsumed (false);
    TextBox::Colours c;
    c.outline = style.fieldOutline;
    box->setColours (c);
    box->setFont (style.message);
    box->setText (f.text, false);
    box->setCaretPosition (f.text.length());
    return box;
}

std::unique_ptr<ComboBox> choiceField (const Question::Field& f)
{
    auto list = std::make_unique<ComboBox> (f.name);
    for (size_t i = 0; i < f.items.size(); ++i) list->addItem (f.items[i], (int) i + 1);
    list->setSelectedItemIndex (f.chosen, ComboBox::Notify::none);
    return list;
}

// What's scrolled through, `rows` rows of `rowHeight` seen at once, a bar down the side;
// it's as wide as the field less the bar, and as tall as `height` (one row at least).
std::unique_ptr<Viewport> scrolled (View& inside, const Question::Field& f, int rowHeight, int height)
{
    auto port = std::make_unique<Viewport>();
    inside.setSize (f.width - port->getScrollBarThickness(), std::max (rowHeight, height));
    port->setViewedComponent (&inside);
    port->setScrollBarsShown (true, false);
    port->setSize (f.width, f.rows * rowHeight);
    port->describe (Role::list, f.name);
    return port;
}
} // namespace

QuestionView::QuestionView (const Question& q, float parentWidth, float parentHeight)
    : asked (q), style (styleNow()), parentW (parentWidth), parentH (parentHeight)
{
    describe (Role::dialog, q.title, q.title + ". " + q.message);
    build();
    layOut (parentWidth, parentHeight);
    asked.setCloser ([this, stillHere = alive] (int r) { if (*stillHere) answer (r); });
}

QuestionView::~QuestionView()
{
    *alive = false;
    asked.setCloser ({});
    for (auto& p : parts) remove (p->view());
    for (auto& b : buttons) remove (*b);
}

void QuestionView::build()
{
    for (auto& f : asked.fields())
    {
        auto part = std::make_unique<Part>();
        part->kind = f.kind;
        part->name = f.name;
        if (labelled (f.kind)) part->label = f.label;
        switch (f.kind)
        {
            case Kind::text: part->owned = textField (f, style); break;
            case Kind::choice: part->owned = choiceField (f); break;
            case Kind::tick:
            {
                auto t = std::make_unique<TickBox> (f.name);
                t->setToggleState (f.on, false);
                t->setSize (f.width, 24);
                part->owned = std::move (t);
                break;
            }
            case Kind::view: part->held = f.view; break;
            case Kind::words: part->owned = std::make_unique<Words> (f.text, style); break;
            case Kind::lines:
            {
                auto seen = std::make_unique<LinesSeen>();
                seen->style = style;
                auto shown = f;
                if (f.wrapped)
                {
                    // As many rows as they take, three at least, scrolled past the most.
                    const float room = (float) f.width - 8 - Viewport().getScrollBarThickness();
                    for (const auto& item : f.items)
                        for (const auto& line : wrapAt ({ { item, style.message, 0 } }, room).lines) seen->lines.push_back (line.text);
                    shown.rows = std::clamp ((int) seen->lines.size(), std::min (3, f.rows), f.rows);
                }
                else seen->lines = f.items;
                part->owned = scrolled (*seen, shown, LinesSeen::rowHeight, (int) seen->lines.size() * LinesSeen::rowHeight);
                part->inside = std::move (seen);
                break;
            }
            case Kind::ticks:
            {
                constexpr int rowHeight = 26;
                auto list = std::make_unique<View>();
                for (size_t i = 0; i < f.items.size(); ++i)
                {
                    auto t = std::make_unique<TickBox> (f.items[i]);
                    t->setToggleState (i < f.ons.size() && f.ons[i], false);
                    t->setBounds (draw::Rect { 4, (float) ((int) i * rowHeight), (float) f.width - 24, (float) rowHeight });
                    list->add (*t);
                    part->ticks.push_back (std::move (t));
                }
                part->owned = scrolled (*list, f, rowHeight, (int) f.items.size() * rowHeight);
                part->inside = std::move (list);
                break;
            }
        }
        add (part->view());
        parts.push_back (std::move (part));
    }
    // The buttons, each as wide as the look gives its words at the style's height.
    for (auto& b : asked.buttons())
    {
        auto button = std::make_unique<Button> (b.text);
        button->setWantsKeyboardFocus (true);
        button->setMouseClickGrabsKeyboardFocus (false);
        button->setEnabled (b.enabled);
        const auto h = style.buttonHeight;
        button->setSize ((int) (look() != nullptr ? look()->buttonWidth (*button, h) : h), (int) h);
        button->onClick = [this, stillHere = alive, result = b.result] { if (*stillHere) answer (result); };
        add (*button);
        buttons.push_back (std::move (button));
    }
}

// Its size: first the title and words, wrapped at a width that grows with how long they
// are (balanced if they take more lines than they have paragraphs); then as wide as they,
// the buttons in a row, and each field (its own width a fifth more) need, and no wider than
// seven tenths of the parent; as tall as all of it, and 50 short of the parent at most.
// Then the buttons centred along the bottom, the fields down from the words.
void QuestionView::layOut (float parentWidth, float parentHeight)
{
    parentW = parentWidth;
    parentH = parentHeight;
    const int titleHeight = 24, edge = 10, labelHeight = 18, buttonGap = 16;
    const int widest = (int) (parentW * 0.7f);
    const auto& message = asked.message;

    // The title and words.
    const auto longer = std::max (widthOf (message, style.message), widthOf (asked.title, style.message));
    int w = std::min (300 + (int) std::sqrt (style.messageHeight * longer) * 2, widest);
    std::vector<WrappedText::Piece> pieces { { asked.title, style.title, style.titleHeight } };
    int linesMeant = 1;
    if (message.isNotEmpty())
    {
        pieces.push_back ({ "\n\n" + message, style.message, style.messageHeight });
        linesMeant += 2;
    }
    auto words = wrapText (pieces, (float) w, false);
    if ((int) words.lines.size() > linesMeant) words = wrapText (pieces, (float) w, true);
    textLines = words.lines;
    textHeight = words.height;

    // The width and height for everything.
    w = std::min (std::max (350, (int) words.width + edge * 4), widest);
    const int wordsBottom = 16 + titleHeight + (int) words.height;
    int h = wordsBottom;
    int buttonsWidth = 40;
    for (auto& b : buttons) buttonsWidth += buttonGap + b->getWidth();
    w = std::max (buttonsWidth, w);
    for (auto& p : parts)
        if (labelled (p->kind)) h += 50;
    if (! buttons.empty()) h += 20 + buttons.front()->getHeight();
    for (auto& p : parts)
        if (ownSize (p->kind))
        {
            w = std::max (w, (p->view().getWidth() * 100) / 80);
            h += 10 + p->view().getHeight();
        }
    const auto moreWords = [this] (auto each)
    {
        for (auto& p : parts)
            if (p->kind == Kind::words) each (static_cast<Words&> (*p->owned));
    };
    moreWords ([&] (Words& more) { w = std::max (w, more.bestWidth); });
    w = std::min (w, widest);
    moreWords ([&] (Words& more)
    {
        more.layOut ((int) ((float) w * 0.8f));
        h += more.getHeight() + 10;
    });
    h = std::min ((int) parentH - 50, h);

    const auto at = bounds();
    setBounds (draw::Rect { at.x, at.y, (float) w, (float) h });
    textArea = { (float) edge, (float) edge, (float) (w - edge * 2), (float) (h - edge) };

    // The buttons, centred, their bottoms at 95% of its height.
    int rowWidth = -buttonGap;
    for (auto& b : buttons) rowWidth += b->getWidth() + buttonGap;
    int x = (w - rowWidth) / 2;
    for (auto& b : buttons)
    {
        const int top = (int) std::nearbyint ((float) h * 0.95f) - b->getHeight();
        b->setBounds (draw::Rect { (float) x, (float) top, (float) b->getWidth(), (float) b->getHeight() });
        x += b->getWidth() + buttonGap;
    }

    // The fields, 10 apart: a tenth of the width in (words centred), those with a label under
    // it, the boxes and lists eight tenths wide and 22 high. A tenth and eight tenths are
    // rounded to whole points, halves to even.
    int y = wordsBottom;
    const auto tenth = (float) std::nearbyint ((float) w * 0.1f), eightTenths = (float) std::nearbyint ((float) w * 0.8f);
    for (auto& p : parts)
    {
        auto& v = p->view();
        if (labelled (p->kind) && p->label.isNotEmpty()) y += labelHeight;
        if (ownSize (p->kind))
            v.setBounds (draw::Rect { tenth, (float) y, (float) v.getWidth(), (float) v.getHeight() });
        else if (p->kind == Kind::words)
            v.setBounds (draw::Rect { (float) ((w - v.getWidth()) / 2), (float) y, (float) v.getWidth(), (float) v.getHeight() });
        else
            v.setBounds (draw::Rect { tenth, (float) y, eightTenths, 22 });
        y += (labelled (p->kind) ? 22 : v.getHeight()) + 10;
    }
    repaint();
}

// A rounded box (4 round, its outline 2 wide), the title and words in it, each line
// centred, from 30 down; then each field's label just above it.
void QuestionView::paint (draw::Canvas& c)
{
    const auto b = localBounds();
    c.setColour (style.outline);
    c.drawRoundedRect (b, 4.0f, 2.0f);
    c.save();
    const draw::Rect inner { b.x + 1, b.y + 1, b.w - 2, b.h - 2 };
    c.clipTo (inner);
    c.setColour (style.background);
    c.fillRoundedRect (inner, 4.0f);
    c.setColour (style.text);
    float y = 30;
    for (auto& l : textLines)
    {
        c.setFont (l.title ? style.title : style.message);
        c.drawText (l.text, { inner.x, y, inner.w, l.height }, draw::Justify::centred, false);
        y += l.height;
    }
    c.restore();
    c.setColour (style.text);
    c.setFont (style.label);
    for (auto& p : parts)
        if (labelled (p->kind) && p->label.isNotEmpty())
        {
            const auto vb = p->view().bounds();
            c.drawFittedText (p->label, { vb.x, vb.y - 14, vb.w, 14 }, draw::Justify::centredLeft, 1, 0);
        }
}

// A button's key (Return or Escape, alone) clicks it; else Escape cancels, and Return
// clicks the only button.
bool QuestionView::keyPressed (const Key& k)
{
    const bool alone = k.modifiers().flags == 0;
    const auto& asks = asked.buttons();
    for (size_t i = 0; i < asks.size() && i < buttons.size(); ++i)
    {
        const bool itsKey = (asks[i].key == Question::Key::returnKey && k.code() == Key::enter)
                         || (asks[i].key == Question::Key::escapeKey && k.code() == Key::escape);
        if (itsKey && alone)
        {
            buttons[i]->triggerClick();
            return true;
        }
    }
    if (k.code() == Key::escape) { answer (0); return true; }
    if (k.code() == Key::enter && buttons.size() == 1) { buttons.front()->triggerClick(); return true; }
    return false;
}

// Dragged by its background, kept inside its parent.
void QuestionView::mouseDown (const Mouse& m) { grabbedAt = m.position; }

void QuestionView::mouseDrag (const Mouse& m)
{
    auto b = bounds();
    b.x += m.position.x - grabbedAt.x;
    b.y += m.position.y - grabbedAt.y;
    if (auto* p = parent())
    {
        b.x = std::clamp (b.x, 0.0f, std::max (0.0f, p->bounds().w - b.w));
        b.y = std::clamp (b.y, 0.0f, std::max (0.0f, p->bounds().h - b.h));
    }
    setBounds (b);
}

Button* QuestionView::readyButton() const
{
    const auto& asks = asked.buttons();
    for (size_t i = 0; i < asks.size() && i < buttons.size(); ++i)
        if (asks[i].key == Question::Key::returnKey && buttons[i]->isEnabled()) return buttons[i].get();
    return ! buttons.empty() && buttons.front()->isEnabled() ? buttons.front().get() : nullptr;
}

void QuestionView::answer (int result)
{
    if (done) return;
    done = true;
    if (onAnswer) onAnswer (result);
}

Question QuestionView::answered() const
{
    Question q = asked;
    auto& fields = q.fields();
    for (size_t i = 0; i < fields.size() && i < parts.size(); ++i)
    {
        auto& f = fields[i];
        auto& p = *parts[i];
        switch (f.kind)
        {
            case Kind::text: f.text = static_cast<TextBox&> (*p.owned).getText(); break;
            case Kind::choice: f.chosen = static_cast<ComboBox&> (*p.owned).getSelectedItemIndex(); break;
            case Kind::tick: f.on = static_cast<TickBox&> (*p.owned).getToggleState(); break;
            case Kind::ticks:
                for (size_t t = 0; t < p.ticks.size() && t < f.ons.size(); ++t) f.ons[t] = p.ticks[t]->getToggleState();
                break;
            case Kind::view: case Kind::lines: case Kind::words: break;
        }
    }
    return q;
}

// The first part of a kind (with this name, if one's given).
template <typename T>
static T* partOf (const std::vector<std::unique_ptr<QuestionView::Part>>& parts, Kind kind, const String* name)
{
    for (auto& p : parts)
        if (p->kind == kind && (name == nullptr || p->name == *name)) return static_cast<T*> (p->owned.get());
    return nullptr;
}

TextBox* QuestionView::textBox (const String& name) const { return partOf<TextBox> (parts, Kind::text, &name); }
ComboBox* QuestionView::choice (const String& name) const { return partOf<ComboBox> (parts, Kind::choice, &name); }
TickBox* QuestionView::tick (const String& name) const { return partOf<TickBox> (parts, Kind::tick, &name); }
TextBox* QuestionView::firstTextBox() const { return partOf<TextBox> (parts, Kind::text, nullptr); }

Button* QuestionView::button (int index) const
{
    return index >= 0 && index < (int) buttons.size() ? buttons[(size_t) index].get() : nullptr;
}

} // namespace kf::ui
