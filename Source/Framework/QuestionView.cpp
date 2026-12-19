/*
    kf::ui::QuestionView - see QuestionView.h. JUCE's AlertWindow
    (juce_AlertWindow.cpp: updateLayout, paint, keyPressed, AlertTextComp)
    and LookAndFeel_V4::drawAlertBox, for a window with no icon.
*/

#include "QuestionView.h"

#include <algorithm>
#include <cmath>

namespace kf::ui
{

namespace
{
QuestionStyle styleNow() { return look() != nullptr ? look()->questionStyle() : QuestionStyle {}; }

float widthOf (const String& s, draw::Font f) { return draw::measurer().layOut (s, f).width; }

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

std::vector<String> paragraphsOf (const String& s)
{
    std::vector<String> out;
    std::string line;
    for (char c : s.toStdString())
    {
        if (c == '\n') { out.push_back (String (line)); line.clear(); }
        else if (c != '\r') line += c;
    }
    out.push_back (String (line));
    return out;
}

// The widest every line can be at this width, broken between words.
WrappedText wrapAt (const std::vector<WrappedText::Piece>& pieces, float maxWidth)
{
    WrappedText out;
    for (auto& piece : pieces)
    {
        const auto paragraphs = paragraphsOf (piece.text);
        for (size_t p = 0; p < paragraphs.size(); ++p)
        {
            // A piece's first paragraph goes on with the last line (the title, then "\n\n" and the words).
            const auto words = wordsOf (paragraphs[p]);
            const auto lineHeight = piece.lineHeight > 0 ? piece.lineHeight : draw::measurer().layOut ("Ag", piece.font).height();
            String line;
            auto finish = [&]
            {
                const auto w = widthOf (line, piece.font);
                out.lines.push_back ({ line, piece.font.bold, w, lineHeight });
                line = {};
            };
            const bool continues = p == 0 && ! out.lines.empty() && &piece != &pieces.front();
            if (continues && words.empty()) continue;
            if (continues) { line = out.lines.back().text; out.lines.pop_back(); }
            if (words.empty()) { finish(); continue; }
            for (auto& word : words)
            {
                const auto tried = line.isEmpty() ? word : line + " " + word;
                if (line.isNotEmpty() && widthOf (tried, piece.font) > maxWidth) { finish(); line = word; }
                else line = tried;
            }
            finish();
        }
    }
    for (auto& l : out.lines) { out.width = std::max (out.width, l.width); out.height += l.height; }
    return out;
}
} // namespace

WrappedText wrapText (const std::vector<WrappedText::Piece>& pieces, float maxWidth, bool balanced)
{
    if (! balanced) return wrapAt (pieces, maxWidth);
    // JUCE's createLayoutWithBalancedLineLengths: narrower, a narrow glyph at a
    // time, down to half, keeping the width whose lines are most even.
    float step = 1.0e9f;
    for (auto& p : pieces)
        for (char c : p.text.toStdString())
            if (c != ' ' && c != '\n') step = std::min (step, std::max (1.0f, widthOf (String (std::string (1, c)), p.font)));
    if (step > 1.0e8f) step = 1;
    const float minimum = maxWidth / 2;
    float bestWidth = maxWidth, bestScore = 1.0e30f;
    for (float w = maxWidth; w > minimum; w -= step)
    {
        const auto t = wrapAt (pieces, w);
        if (t.lines.size() < 2) return t;
        float longest = 0;
        for (auto& l : t.lines) longest = std::max (longest, l.width);
        float score = 0;
        for (auto& l : t.lines) { const auto unused = 1.0f - l.width / longest; score += unused * unused; }
        score /= (float) t.lines.size();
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

// More words, under the fields (JUCE's AlertTextComp): a box of words read
// only, sized by a balanced layout, the words broken in it as JUCE's TextEditor
// broke them (its border 1, 1, 1, 3, its indents 4, 4, 2 at the right), and
// drawn in the look's box for words as JUCE's look drew that TextEditor.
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
        const auto balanced = wrapText ({ { text, style.message, style.messageHeight } }, (float) width - 8.0f, true);
        setSize (width, std::min (width, (int) (balanced.height + style.messageHeight)));
        wrapped = wrapText ({ { text, style.message, style.messageHeight } }, (float) width - 10.0f, false);
    }
    void resized() override { box.setBounds (localBounds()); }
    void paint (draw::Canvas& c) override
    {
        if (look() != nullptr) look()->drawTextBoxBackground (c, box);
        c.setColour (style.text);
        c.setFont (style.message);
        float y = 5;
        for (auto& l : wrapped.lines) { c.drawText (l.text, { 5, y, (float) getWidth() - 10, l.height }, draw::Justify::centredLeft, false); y += l.height; }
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
    Question::Field::Kind kind;
    String name, label;
    std::unique_ptr<View> owned;            // a text box, a list, a tick, words, lines, ticks
    std::shared_ptr<View> held;             // a panel of Kalibre's own
    std::unique_ptr<View> inside;           // what a scrolled list shows
    std::vector<std::unique_ptr<TickBox>> ticks;
    View& view() const { return owned != nullptr ? *owned : *held; }
};

QuestionView::QuestionView (const Question& q, float parentWidth, float parentHeight)
    : asked (q), style (styleNow()), parentW (parentWidth), parentH (parentHeight)
{
    describe (Role::dialog, q.title, q.title + ". " + q.message);
    build();
    layOut (parentWidth, parentHeight);
    auto gone = alive;
    asked.setCloser ([this, gone] (int r) { if (*gone) answer (r); });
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
    using Kind = Question::Field::Kind;
    for (auto& f : asked.fields())
    {
        auto part = std::make_unique<Part>();
        part->kind = f.kind;
        part->name = f.name;
        switch (f.kind)
        {
            case Kind::text:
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
                part->label = f.label;
                part->owned = std::move (box);
                break;
            }
            case Kind::choice:
            {
                auto list = std::make_unique<ComboBox> (f.name);
                for (size_t i = 0; i < f.items.size(); ++i) list->addItem (f.items[i], (int) i + 1);
                list->setSelectedItemIndex (f.chosen, ComboBox::Notify::none);
                part->label = f.label;
                part->owned = std::move (list);
                break;
            }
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
                seen->lines = f.items;
                seen->style = style;
                auto port = std::make_unique<Viewport>();
                seen->setSize (f.width - port->getScrollBarThickness(), std::max (1, (int) f.items.size()) * LinesSeen::rowHeight);
                port->setViewedComponent (seen.get());
                port->setScrollBarsShown (true, false);
                port->setSize (f.width, f.rows * LinesSeen::rowHeight);
                port->describe (Role::list, f.name);
                part->inside = std::move (seen);
                part->owned = std::move (port);
                break;
            }
            case Kind::ticks:
            {
                constexpr int rowHeight = 26;
                auto list = std::make_unique<View>();
                int y = 0;
                for (size_t i = 0; i < f.items.size(); ++i)
                {
                    auto t = std::make_unique<TickBox> (f.items[i]);
                    t->setToggleState (i < f.ons.size() && f.ons[i], false);
                    t->setBounds (draw::Rect { 4, (float) y, (float) f.width - 24, (float) rowHeight });
                    list->add (*t);
                    part->ticks.push_back (std::move (t));
                    y += rowHeight;
                }
                auto port = std::make_unique<Viewport>();
                list->setSize (f.width - port->getScrollBarThickness(), std::max (rowHeight, y));
                port->setViewedComponent (list.get());
                port->setScrollBarsShown (true, false);
                port->setSize (f.width, f.rows * rowHeight);
                port->describe (Role::list, f.name);
                part->inside = std::move (list);
                part->owned = std::move (port);
                break;
            }
        }
        add (part->view());
        parts.push_back (std::move (part));
    }
    // The buttons: each as wide as its words need at the look's height (JUCE's getWidthsForTextButtons).
    for (auto& b : asked.buttons())
    {
        auto button = std::make_unique<Button> (b.text);
        button->setWantsKeyboardFocus (true);
        button->setMouseClickGrabsKeyboardFocus (false);
        button->setEnabled (b.enabled);
        const auto h = style.buttonHeight;
        button->setSize ((int) (look() != nullptr ? look()->buttonWidth (*button, h) : h), (int) h);
        const int result = b.result;
        auto gone = alive;
        button->onClick = [this, gone, result] { if (*gone) answer (result); };
        add (*button);
        buttons.push_back (std::move (button));
    }
}

// JUCE's AlertWindow::updateLayout (false), with no icon.
void QuestionView::layOut (float parentWidth, float parentHeight)
{
    parentW = parentWidth;
    parentH = parentHeight;
    using Kind = Question::Field::Kind;
    const int titleH = 24, edgeGap = 10, labelHeight = 18;
    const auto& message = asked.message;
    const auto wid = std::max (widthOf (message, style.message), widthOf (asked.title, style.message));
    const auto sw = (int) std::sqrt (style.messageHeight * wid);
    auto w = std::min (300 + sw * 2, (int) (parentW * 0.7f));

    std::vector<WrappedText::Piece> pieces { { asked.title, style.title, style.titleHeight } };
    int expected = 1;
    if (message.isNotEmpty()) { pieces.push_back ({ "\n\n" + message, style.message, style.messageHeight }); expected += 2; }
    auto layout = wrapText (pieces, (float) w, false);
    if ((int) layout.lines.size() > expected) layout = wrapText (pieces, (float) w, true);
    textLines = layout.lines;
    textHeight = layout.height;

    w = std::max (350, (int) layout.width + edgeGap * 4);
    w = std::min (w, (int) (parentW * 0.7f));
    const int textBottom = 16 + titleH + (int) layout.height;
    int h = textBottom;
    int buttonW = 40;
    for (auto& b : buttons) buttonW += 16 + b->getWidth();
    w = std::max (buttonW, w);
    for (auto& p : parts)
        if (p->kind == Kind::text || p->kind == Kind::choice) h += 50;
    if (! buttons.empty()) h += 20 + buttons.front()->getHeight();
    for (auto& p : parts)
        if (p->kind == Kind::tick || p->kind == Kind::view || p->kind == Kind::lines || p->kind == Kind::ticks)
        {
            w = std::max (w, (p->view().getWidth() * 100) / 80);
            h += 10 + p->view().getHeight();
        }
    for (auto& p : parts)
        if (p->kind == Kind::words) w = std::max (w, static_cast<Words&> (*p->owned).bestWidth);
    w = std::min (w, (int) (parentW * 0.7f));
    for (auto& p : parts)
        if (p->kind == Kind::words)
        {
            auto& words = static_cast<Words&> (*p->owned);
            words.layOut ((int) ((float) w * 0.8f));
            h += words.getHeight() + 10;
        }
    h = std::min ((int) parentH - 50, h);

    const auto at = bounds();
    setBounds (draw::Rect { at.x, at.y, (float) w, (float) h });
    textArea = { (float) edgeGap, (float) edgeGap, (float) (w - edgeGap * 2), (float) (h - edgeGap) };

    const int spacer = 16;
    int totalWidth = -spacer;
    for (auto& b : buttons) totalWidth += b->getWidth() + spacer;
    int x = (w - totalWidth) / 2;
    for (auto& b : buttons)
    {
        const int ny = (int) std::nearbyint ((float) h * 0.95f) - b->getHeight();
        b->setBounds (draw::Rect { (float) x, (float) ny, (float) b->getWidth(), (float) b->getHeight() });
        x += b->getWidth() + spacer;
    }

    // JUCE's proportionOfWidth and proportionOfHeight round halves to even (roundToInt), as nearbyint does.
    int y = textBottom;
    const auto tenth = (float) std::nearbyint ((float) w * 0.1f), eightTenths = (float) std::nearbyint ((float) w * 0.8f);
    for (auto& p : parts)
    {
        int hh = 22;
        auto& v = p->view();
        if ((p->kind == Kind::text || p->kind == Kind::choice) && p->label.isNotEmpty()) y += labelHeight;
        if (p->kind == Kind::tick || p->kind == Kind::view || p->kind == Kind::lines || p->kind == Kind::ticks)
        {
            v.setBounds (draw::Rect { tenth, (float) y, (float) v.getWidth(), (float) v.getHeight() });
            hh = v.getHeight();
        }
        else if (p->kind == Kind::words)
        {
            v.setBounds (draw::Rect { (float) ((w - v.getWidth()) / 2), (float) y, (float) v.getWidth(), (float) v.getHeight() });
            hh = v.getHeight();
        }
        else
            v.setBounds (draw::Rect { tenth, (float) y, eightTenths, 22 });
        y += hh + 10;
    }
    repaint();
}

// LookAndFeel_V4::drawAlertBox, then the fields' labels (AlertWindow::paint).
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
    // The title and words: one block, each line centred, from 30 points down.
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
    using Kind = Question::Field::Kind;
    for (auto& p : parts)
        if ((p->kind == Kind::text || p->kind == Kind::choice) && p->label.isNotEmpty())
        {
            const auto vb = p->view().bounds();
            c.drawFittedText (p->label, { vb.x, vb.y - 14, vb.w, 14 }, draw::Justify::centredLeft, 1, 0);
        }
}

// AlertWindow::keyPressed: a button's key clicks it; Escape cancels; Return clicks the only button.
bool QuestionView::keyPressed (const Key& k)
{
    const auto& asks = asked.buttons();
    for (size_t i = 0; i < asks.size() && i < buttons.size(); ++i)
    {
        const bool match = (asks[i].key == Question::Key::returnKey && k.code() == Key::enter && k.modifiers().flags == 0)
                        || (asks[i].key == Question::Key::escapeKey && k.code() == Key::escape && k.modifiers().flags == 0);
        if (match) { buttons[i]->triggerClick(); return true; }
    }
    if (k.code() == Key::escape) { answer (0); return true; }
    if (k.code() == Key::enter && buttons.size() == 1) { buttons.front()->triggerClick(); return true; }
    return false;
}

// Dragged by its background (JUCE's ComponentDragger), kept inside its parent.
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

void QuestionView::answer (int result)
{
    if (done) return;
    done = true;
    if (onAnswer) onAnswer (result);
}

Question QuestionView::answered() const
{
    Question q = asked;
    using Kind = Question::Field::Kind;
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

TextBox* QuestionView::textBox (const String& name) const
{
    for (auto& p : parts) if (p->kind == Question::Field::Kind::text && p->name == name) return static_cast<TextBox*> (p->owned.get());
    return nullptr;
}

ComboBox* QuestionView::choice (const String& name) const
{
    for (auto& p : parts) if (p->kind == Question::Field::Kind::choice && p->name == name) return static_cast<ComboBox*> (p->owned.get());
    return nullptr;
}

TickBox* QuestionView::tick (const String& name) const
{
    for (auto& p : parts) if (p->kind == Question::Field::Kind::tick && p->name == name) return static_cast<TickBox*> (p->owned.get());
    return nullptr;
}

Button* QuestionView::button (int index) const
{
    return index >= 0 && index < (int) buttons.size() ? buttons[(size_t) index].get() : nullptr;
}

TextBox* QuestionView::firstTextBox() const
{
    for (auto& p : parts) if (p->kind == Question::Field::Kind::text) return static_cast<TextBox*> (p->owned.get());
    return nullptr;
}

} // namespace kf::ui
