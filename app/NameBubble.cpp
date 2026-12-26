#include "NameBubble.h"

static constexpr int margin = 16;

void NameBubble::show (juce::Component& parent, juce::Rectangle<int> onScreen, const juce::String& title, const juce::String& name,
                       const juce::String& button, std::function<void (const juce::String&)> onDone)
{
    juce::CallOutBox::launchAsynchronously (std::make_unique<NameBubble> (title, name, button, std::move (onDone)), parent.getLocalArea (nullptr, onScreen), &parent);
}

NameBubble::NameBubble (const juce::String& t, const juce::String& name, const juce::String& b, std::function<void (const juce::String&)> done)
    : title (t), button (b), onDone (std::move (done))
{
    field.setTitle (title);
    field.setExplicitFocusOrder (1);
    field.setFont (look::font (16.0f, true));
    field.setIndents (12, 8);
    field.setInputRestrictions (40);
    field.setSelectAllWhenFocused (true);
    field.setText (name, false);
    field.onReturnKey = [this] { finish(); };
    field.onEscapeKey = [this]
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    };
    addAndMakeVisible (field);
    button.setPaintingIsUnclipped (true);
    button.setColour (juce::TextButton::buttonColourId, look::mint);
    button.setColour (juce::TextButton::textColourOffId, look::ink);
    button.onClick = [this] { finish(); };
    addAndMakeVisible (button);
    setTitle (title);
    setSize (300, 2 * margin + 24 + 8 + 40);
}

void NameBubble::parentHierarchyChanged()
{
    // Typing goes straight into the field.
    juce::MessageManager::callAsync ([safe = SafePointer<NameBubble> (this)]
    {
        if (safe != nullptr && safe->isShowing() && ! std::exchange (safe->shown, true))
        {
            safe->field.grabKeyboardFocus();
            safe->field.selectAll();
        }
    });
}

NameBubble::~NameBubble()
{
    // The window itself has it now, where keys do nothing.
    juce::MessageManager::callAsync ([before = hadKeyboard]
    {
        const auto* now = getCurrentlyFocusedComponent();
        if (before != nullptr && before->isShowing() && (now == nullptr || now->isParentOf (before)))
            before->grabKeyboardFocus();
    });
}

void NameBubble::finish()
{
    if (onDone == nullptr || field.getText().trim().isEmpty())
        return;
    // Afterwards, because what is named may be drawn anew.
    juce::MessageManager::callAsync ([done = std::exchange (onDone, nullptr), name = field.getText().trim()] { done (name); });
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

void NameBubble::lookAndFeelChanged()   { field.applyColourToAllText (look::theme().text); }

void NameBubble::paint (juce::Graphics& g)
{
    g.setFont (look::font (15.0f, true));
    g.setColour (look::theme().text);
    g.drawText (title, getLocalBounds().reduced (margin + 4, margin).removeFromTop (24), juce::Justification::centredLeft);
}

void NameBubble::resized()
{
    auto row = getLocalBounds().reduced (margin).removeFromBottom (40);
    button.setBounds (row.removeFromRight (92).expanded (6, 4).withTrimmedBottom (-2));
    field.setBounds (row.withTrimmedRight (10));
}
