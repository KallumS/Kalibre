/*
    kf::ui::QuestionView - a question's window, Kalibre's own (stage 5b,
    layer 6, decision 0197): what JUCE's AlertWindow showed for a
    kf::ui::Question, laid out by its rules (AlertWindow::updateLayout) and
    drawn as LookAndFeel_V4's drawAlertBox drew it, in the look's colours:
    the title and words at the top, the fields in their order (words typed,
    a list to choose from, a tick, a panel of Kalibre's own, more words,
    lines read through, a list of ticks), each with its label above it, and
    the buttons along the bottom. Return and Escape answer through the
    buttons that take them; Escape cancels (0) with none; Return clicks the
    only button. Dragged by its background, kept inside its parent.

    It's a view: whoever shows it (Source/App/UiJuce.cpp, uikf::ask) puts it
    over the main window and keeps the rest from the mouse and keys until
    it's answered. docs/framework/ui.md explains it.

    No JUCE. The message thread only.
*/

#pragma once

#include "Controls.h"
#include "Question.h"
#include "TextBox.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{

class QuestionView : public View
{
public:
    // Laid out for a parent this big (its width and height bound the window's).
    QuestionView (const Question&, float parentWidth, float parentHeight);
    ~QuestionView() override;

    // The question as it's left: what was typed, chosen and ticked.
    Question answered() const;
    const Question& question() const { return asked; }
    // A button clicked, or Escape, or the question's closer: told once.
    std::function<void (int result)> onAnswer;
    void answer (int result);
    bool isAnswered() const { return done; }

    // Its parts, as a test finds them.
    TextBox* textBox (const String& name) const;
    ComboBox* choice (const String& name) const;
    TickBox* tick (const String& name) const;
    Button* button (int index) const;
    int buttonCount() const { return (int) buttons.size(); }
    // The first box to type in (given the keys, its words chosen, when shown).
    TextBox* firstTextBox() const;
    // The title and words as laid out: one line each, and the area they're drawn in.
    struct Line { String text; bool title = false; float width = 0, height = 0; };
    const std::vector<Line>& lines() const { return textLines; }

    // Laid out again for a parent this big (JUCE's updateLayout).
    void layOut (float parentWidth, float parentHeight);

    void paint (draw::Canvas&) override;
    bool keyPressed (const Key&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;

    struct Part;

private:
    Question asked;
    QuestionStyle style;
    std::vector<std::unique_ptr<Part>> parts;              // the fields, in JUCE's order
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<Line> textLines;
    draw::Rect textArea;
    float textHeight = 0;
    float parentW = 0, parentH = 0;
    draw::Point grabbedAt;
    bool done = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    void build();
};

// Lines laid out in a width, broken between words (JUCE's TextLayout::createLayout,
// by word), each line's own width and height; `balanced`: as narrow as keeps the
// lines nearly even (createLayoutWithBalancedLineLengths).
struct WrappedText
{
    // Its words, their font, and the height of each of its lines: JUCE's font's own (its
    // ascent and descent, as JUCE's TextLayout stacks lines), or 0 to measure "Ag".
    struct Piece { String text; draw::Font font; float lineHeight = 0; };
    std::vector<QuestionView::Line> lines;
    float width = 0, height = 0;
};
WrappedText wrapText (const std::vector<WrappedText::Piece>&, float maxWidth, bool balanced);

} // namespace kf::ui
