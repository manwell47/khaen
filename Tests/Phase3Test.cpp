// Phase 3 tests (docs/PLAN_V1.1.md): the user interface.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "RealtimeAudit.h"
#include "TestHelpers.h"
#include "TestSuites.h"
#include <map>
#include <set>

namespace
{
    //==========================================================================
    // Reaching the controls

    std::unique_ptr<KhaenEditor> openEditor(KhaenAudioProcessor& p)
    {
        return std::unique_ptr<KhaenEditor>(dynamic_cast<KhaenEditor*>(p.createEditor()));
    }

    void forEach(juce::Component& root, const std::function<void(juce::Component&)>& visit)
    {
        visit(root);
        for (auto* child : root.getChildren())
            forEach(*child, visit);
    }

    template <typename Type>
    std::vector<Type*> findAll(juce::Component& root)
    {
        std::vector<Type*> found;
        forEach(root, [&](juce::Component& c) { if (auto* t = dynamic_cast<Type*>(&c)) found.push_back(t); });
        return found;
    }

    template <typename Type = juce::Component>
    Type* findControl(juce::Component& root, const juce::String& id)
    {
        for (auto* c : findAll<Type>(root))
            if (c->getComponentID() == id)
                return c;
        return nullptr;
    }

    juce::TextButton* findButton(juce::Component& root, const juce::String& label)
    {
        for (auto* b : findAll<juce::TextButton>(root))
            if (b->getButtonText() == label)
                return b;
        return nullptr;
    }

    /** What a click does, without waiting for the message loop. */
    void click(juce::Button* b) { if (b != nullptr && b->onClick) b->onClick(); }

    std::vector<juce::RangedAudioParameter*> getAllParameters(KhaenAudioProcessor& p)
    {
        std::vector<juce::RangedAudioParameter*> params;
        for (auto* param : p.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
                params.push_back(ranged);
        return params;
    }

    std::vector<float> getValues(KhaenAudioProcessor& p)
    {
        std::vector<float> values;
        for (auto* param : getAllParameters(p))
            values.push_back(param->getValue());
        return values;
    }

    /** Different from the defaults and from every preset, reverb included. */
    void scrambleParameters(KhaenAudioProcessor& p, int seed)
    {
        juce::Random random(seed);
        for (auto* param : getAllParameters(p))
            param->setValueNotifyingHost(param->convertTo0to1(param->convertFrom0to1(random.nextFloat())));
    }

    /** Counts everything the host would be told about. */
    struct HostSpy : juce::AudioProcessorListener
    {
        explicit HostSpy(KhaenAudioProcessor& p) : processor(p) { processor.addListener(this); }
        ~HostSpy() override { processor.removeListener(this); }

        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override                { ++changes; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override               { ++other; }
        void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override            { ++begins; }
        void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override              { ++ends; }

        KhaenAudioProcessor& processor;
        int changes = 0, other = 0, begins = 0, ends = 0;
    };

    //==========================================================================
    // Mouse

    juce::MouseEvent mouse(juce::Component& c, juce::Point<float> pos, int modifiers = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys(modifiers), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &c, &c, now, pos, now, clicks, false };
    }

    /** Drags upwards in steps of 5 px. */
    void drag(juce::Component& c, int pixels, int extraModifiers = 0)
    {
        const int mods = juce::ModifierKeys::leftButtonModifier | extraModifiers;
        juce::Point<float> pos(20.0f, 20.0f);
        c.mouseDown(mouse(c, pos, mods));
        for (int moved = 0; moved < pixels; moved += 5)
        {
            pos.y -= 5.0f;
            c.mouseDrag(mouse(c, pos, mods));
        }
        c.mouseUp(mouse(c, pos, mods));
    }

    void doubleClick(juce::Component& c)
    {
        const juce::Point<float> pos(20.0f, 20.0f);
        c.mouseDown(mouse(c, pos));
        c.mouseUp(mouse(c, pos));
        c.mouseDown(mouse(c, pos, juce::ModifierKeys::leftButtonModifier, 2));
        c.mouseDoubleClick(mouse(c, pos, juce::ModifierKeys::leftButtonModifier, 2));
        c.mouseUp(mouse(c, pos, juce::ModifierKeys::leftButtonModifier, 2));
    }

    juce::Image paintEditor(KhaenEditor& e) { return e.createComponentSnapshot(e.getLocalBounds(), true, 1.0f); }

    //==========================================================================
    // 33. Opening and closing
    bool testLifecycle()
    {
        std::cout << "\n--- Test 33: 20 Open/Close Cycles ---" << std::endl;
        auto p = makeProcessor(false);
        p->setCurrentProgram(4);
        scrambleParameters(*p, 7);
        setParam(*p, "articulation", 0.0f); // legato: the reeds sound for as long as the keys are down
        setParam(*p, "droneMode", 2.0f);
        render(*p, { { 0.0, on(48) }, { 0.0, on(55) }, { 0.3, off(48) }, { 0.3, off(55) } }, 0.4);
        RealtimeAudit::dispatchPendingMessages();

        auto stateOf = [&] { juce::MemoryBlock m; p->getStateInformation(m); return m; };
        const auto valuesBefore = getValues(*p);
        const auto stateBefore  = stateOf();
        HostSpy spy(*p);

        // One session with the window: every page, both dialogs, learning, and a resize
        auto cycle = [&](int i)
        {
            auto editor = openEditor(*p);
            editor->addToDesktop(juce::ComponentPeer::windowIsTemporary); // a real window, never shown
            const float scale = std::array<float, 3> { 0.75f, 1.0f, 1.5f }[static_cast<size_t>(i % 3)];
            editor->setSize(juce::roundToInt(960 * scale), juce::roundToInt(560 * scale));
            for (int page : { 1, 0 })
            {
                editor->showReedPage(page);
                editor->showFxPage(page);
                editor->refresh();
                paintEditor(*editor);
            }
            editor->toggleHelpDialog();
            paintEditor(*editor);
            editor->toggleHelpDialog();
            editor->toggleMidiMappingDialog();
            paintEditor(*editor); // and it is still open when the window closes
            editor->setLearnMode(true);
            if (auto* knob = findControl<KhaenKnob>(*editor, "blowPressure"))
                knob->mouseDown(mouse(*knob, { 20.0f, 20.0f }));
            RealtimeAudit::dispatchPendingMessages();
            editor.reset();
            RealtimeAudit::dispatchPendingMessages();
        };

        for (int i = 0; i < 12; ++i)
            cycle(i); // fills the caches of JUCE and Windows (glyphs, fonts, window classes)

        const auto before = RealtimeAudit::getResources();
        for (int i = 0; i < 20; ++i)
            cycle(i);
        const auto after = RealtimeAudit::getResources();

        const bool unchangedValues = getValues(*p) == valuesBefore;
        bool pass = report("33a no parameter moves, not even by a rounding error", unchangedValues, juce::String(valuesBefore.size()) + " parameters");
        pass &= report("33b the saved project state stays identical, byte for byte", stateOf() == stateBefore, juce::String(static_cast<int>(stateBefore.getSize())) + " bytes");
        pass &= report("33c the host is not told about any change", spy.changes + spy.other + spy.begins + spy.ends == 0,
                       juce::String(spy.changes) + " changes, " + juce::String(spy.begins + spy.ends) + " gestures, " + juce::String(spy.other) + " other");
        pass &= report("33d no knob is left waiting for MIDI, and the wax stays", ! p->getMidiCCManager().isLearning() && p->isNoteWaxed(48) && p->isNoteWaxed(55));

        // The caches still breathe a little once they are full: around 50 blocks have been seen
        constexpr long long kMaxBlocks = 100, kMaxBytes = 100 * 1024;
        const auto blocks = after.heapBlocks - before.heapBlocks, bytes = after.heapBytes - before.heapBytes;
        pass &= report("33e no memory is left behind", before.heapBlocks > 0 && blocks < kMaxBlocks && bytes < kMaxBytes,
                       juce::String(blocks) + " blocks, " + juce::String(bytes) + " bytes in 20 cycles");
        pass &= report("33f no window or drawing object of Windows is left behind", after.gdiObjects - before.gdiObjects < 3 && after.userObjects - before.userObjects < 3,
                       juce::String(after.gdiObjects - before.gdiObjects) + " GDI, " + juce::String(after.userObjects - before.userObjects) + " USER");

        // The measure itself has to notice a single knob lost in each cycle
        std::vector<std::unique_ptr<KhaenKnob>> lost;
        lost.reserve(20);
        const auto clean = RealtimeAudit::getResources();
        for (int i = 0; i < 20; ++i)
            lost.push_back(std::make_unique<KhaenKnob>("Lost"));
        const auto leaked = RealtimeAudit::getResources().heapBlocks - clean.heapBlocks;
        pass &= report("33g one knob lost per cycle would not go unnoticed", leaked > 2 * kMaxBlocks, juce::String(leaked) + " blocks");
        return pass;
    }

    //==========================================================================
    // 34. Every parameter has a control
    bool testControlsExist()
    {
        std::cout << "\n--- Test 34: Every Parameter Has a Working Control ---" << std::endl;
        auto p = makeProcessor(false);
        scrambleParameters(*p, 21);
        const auto before = getValues(*p);
        auto editor = openEditor(*p);
        editor->refresh();

        // Position of a control on the scale of its parameter
        auto shown = [](juce::Component* c) -> double
        {
            if (auto* knob = dynamic_cast<juce::Slider*>(c))       return knob->getValue();
            if (auto* box = dynamic_cast<juce::ComboBox*>(c))      return box->getSelectedItemIndex();
            if (auto* toggle = dynamic_cast<juce::ToggleButton*>(c)) return toggle->getToggleState() ? 1.0 : 0.0;
            return std::numeric_limits<double>::quiet_NaN();
        };
        auto expected = [](juce::RangedAudioParameter* param) -> double
        {
            const double v = param->convertFrom0to1(param->getValue());
            const bool integer = dynamic_cast<juce::AudioParameterInt*>(param) != nullptr;
            return integer ? v - param->getNormalisableRange().start : v; // the list starts at the lowest value
        };
        auto matches = [&](juce::RangedAudioParameter* param)
        {
            const double tolerance = 1.0e-4 * (1.0 + std::abs(expected(param)));
            return std::abs(shown(findControl(*editor, param->paramID)) - expected(param)) <= tolerance;
        };

        juce::StringArray missing, wrongAtOpen, deafToHost, dead;
        for (auto* param : getAllParameters(*p))
        {
            if (findControl(*editor, param->paramID) == nullptr) missing.add(param->paramID);
            else if (! matches(param))                           wrongAtOpen.add(param->paramID);
        }
        bool pass = report("34a every parameter has a control", missing.isEmpty(), juce::String(before.size()) + " parameters " + missing.joinIntoString(" "));
        pass &= report("34b the controls open at the values of the project", wrongAtOpen.isEmpty() && getValues(*p) == before, wrongAtOpen.joinIntoString(" "));

        for (auto* param : getAllParameters(*p))
            for (float v : { 0.0f, 1.0f, 0.4f })
            {
                param->setValueNotifyingHost(param->convertTo0to1(param->convertFrom0to1(v)));
                if (! matches(param))
                    deafToHost.addIfNotAlreadyThere(param->paramID);
            }
        pass &= report("34c they follow the automation of the host", deafToHost.isEmpty(), deafToHost.joinIntoString(" "));

        for (auto* param : getAllParameters(*p))
            for (float v : { 0.0f, 1.0f })
            {
                auto* c = findControl(*editor, param->paramID);
                if (auto* knob = dynamic_cast<juce::Slider*>(c))
                    knob->setValue(v > 0.5f ? knob->getMaximum() : knob->getMinimum(), juce::sendNotificationSync);
                else if (auto* box = dynamic_cast<juce::ComboBox*>(c))
                    box->setSelectedItemIndex(v > 0.5f ? box->getNumItems() - 1 : 0, juce::sendNotificationSync);
                else if (auto* toggle = dynamic_cast<juce::ToggleButton*>(c))
                    toggle->setToggleState(v > 0.5f, juce::sendNotificationSync);
                if (std::abs(param->getValue() - v) > 1.0e-4f)
                    dead.addIfNotAlreadyThere(param->paramID);
            }
        pass &= report("34d each one covers the whole range of its parameter", dead.isEmpty(), dead.joinIntoString(" "));

        // Each control can be reached on some page
        std::set<juce::String> reachable;
        for (int reed : { 0, 1 })
            for (int fx : { 0, 1 })
                for (float mode : { 0.0f, 2.0f })
                {
                    setParam(*p, "crystalMode", mode);
                    editor->showReedPage(reed);
                    editor->showFxPage(fx);
                    editor->refresh();
                    forEach(*editor, [&](juce::Component& c)
                    {
                        bool visible = c.getComponentID().isNotEmpty();
                        for (auto* parent = &c; parent != nullptr && parent != editor.get(); parent = parent->getParentComponent())
                            visible = visible && parent->isVisible();
                        if (visible)
                            reachable.insert(c.getComponentID());
                    });
                }
        juce::StringArray hidden;
        for (auto* param : getAllParameters(*p))
            if (reachable.count(param->paramID) == 0)
                hidden.add(param->paramID);
        pass &= report("34e all of them can be seen on some page", hidden.isEmpty(), hidden.joinIntoString(" "));
        bool riff = false;
        forEach(*editor, [&](juce::Component& c) { riff = riff || (c.getComponentID() + c.getName()).containsIgnoreCase("riff"); });
        pass &= report("34f there is no Auto-Riff", ! riff);
        auto* hfDamp = findControl<KhaenKnob>(*editor, "delayHfDamp");
        pass &= report("34g HF Damp is with the tape delay, where it acts", hfDamp->getName() == "HF Damp" && hfDamp->findParentComponentOfClass<FxPanel>() != nullptr
                           && hfDamp->getY() == findControl(*editor, "delayTime")->getY());
        return pass;
    }

    //==========================================================================
    // 35. KhaenKnob
    bool testKnobs()
    {
        std::cout << "\n--- Test 35: Knob Gestures ---" << std::endl;
        auto p = makeProcessor(false);
        setParam(*p, "crystalMode", 1.0f); // its pitch knob only works in this mode
        setParam(*p, "delaySync", 0.0f);
        auto editor = openEditor(*p);
        editor->refresh();
        const auto knobs = findAll<KhaenKnob>(*editor);

        juce::StringArray notReset, noUnit;
        for (auto* knob : knobs)
        {
            auto* param = p->getAPVTS().getParameter(knob->getComponentID());
            param->setValueNotifyingHost(param->getDefaultValue() < 0.5f ? 0.9f : 0.1f);
            doubleClick(*knob);
            if (std::abs(param->getValue() - param->getDefaultValue()) > 1.0e-3f)
                notReset.add(knob->getComponentID());
        }
        bool pass = report("35a a double click brings back the default value", notReset.isEmpty(), juce::String(knobs.size()) + " knobs " + notReset.joinIntoString(" "));

        auto* breath = findControl<KhaenKnob>(*editor, "blowPressure");
        auto* param  = p->getAPVTS().getParameter("blowPressure");
        auto travel = [&](int modifiers)
        {
            param->setValueNotifyingHost(0.3f);
            drag(*breath, 50, modifiers);
            return param->getValue() - 0.3f;
        };
        const float coarse = travel(0), fine = travel(juce::ModifierKeys::shiftModifier);
        pass &= report("35b Shift turns it ten times slower", std::abs(coarse - 0.25f) < 0.011f && std::abs(fine - 0.025f) < 0.006f,
                       "50 px = " + num(100.0 * coarse) + " % / " + num(100.0 * fine) + " %");
        {
            param->setValueNotifyingHost(0.3f);
            const int left = juce::ModifierKeys::leftButtonModifier, shift = left | juce::ModifierKeys::shiftModifier;
            breath->mouseDown(mouse(*breath, { 20, 100 }, left));
            breath->mouseDrag(mouse(*breath, { 20, 60 }, left));
            const float atShift = param->getValue();
            breath->mouseDrag(mouse(*breath, { 20, 60 }, shift));
            const float held = param->getValue();
            breath->mouseDrag(mouse(*breath, { 20, 60 }, left));
            breath->mouseUp(mouse(*breath, { 20, 60 }, left));
            pass &= report("35c pressing Shift halfway does not make it jump", atShift == held && held == param->getValue() && atShift > 0.45f);
        }
        {
            HostSpy spy(*p);
            drag(*breath, 30);
            juce::MouseWheelDetails wheel { 0.0f, 0.2f, false, false, false };
            breath->mouseWheelMove(mouse(*breath, { 20, 20 }, 0), wheel);
            pass &= report("35d the host records each gesture from start to end", spy.begins == 2 && spy.ends == 2 && spy.changes > 2,
                           juce::String(spy.begins) + " begun, " + juce::String(spy.ends) + " ended, " + juce::String(spy.changes) + " changes");
        }

        // The value bubble
        auto* tip = findAll<ValueTip>(*editor).front();
        bool inside = true, shows = true, hides = true;
        for (int page : { 0, 1 })
        {
            editor->showReedPage(page);
            editor->showFxPage(page);
            editor->refresh();
            for (auto* knob : knobs)
            {
                if (! knob->isVisible())
                    continue;
                knob->mouseEnter(mouse(*knob, { 20, 20 }, 0));
                shows  = shows && tip->isVisible();
                inside = inside && tip->getParentComponent()->getLocalBounds().contains(tip->getBounds())
                                && ! tip->getBounds().intersects(tip->getParentComponent()->getLocalArea(knob, knob->getLocalBounds().withSizeKeepingCentre(20, 20)));
                knob->mouseExit(mouse(*knob, { -5, -5 }, 0));
                hides = hides && ! tip->isVisible();
                if (! knob->getValueText().containsAnyOf("%zsBmtUOPT") || ! knob->getValueText().containsAnyOf("0123456789"))
                    noUnit.add(knob->getComponentID() + "=" + knob->getValueText());
            }
        }
        pass &= report("35e the value appears on hover, inside the window and off the knob", shows && hides && inside);
        pass &= report("35f with its number and its unit", noUnit.isEmpty(), noUnit.joinIntoString(" "));

        const auto formats = KhaenKnob::format(0.256, KhaenKnob::Unit::Percent) + "|" + KhaenKnob::format(12.34, KhaenKnob::Unit::Milliseconds) + "|"
                           + KhaenKnob::format(350.4, KhaenKnob::Unit::Milliseconds) + "|" + KhaenKnob::format(-3.0, KhaenKnob::Unit::Decibels) + "|"
                           + KhaenKnob::format(1.5, KhaenKnob::Unit::Decibels);
        pass &= report("35g rounded to what matters", formats == "26 %|12.3 ms|350 ms|-3.0 dB|+1.5 dB", formats);
        return pass;
    }

    //==========================================================================
    // 36. Layout
    bool testLayout()
    {
        std::cout << "\n--- Test 36: Layout From 75 % to 150 % ---" << std::endl;
        auto p = makeProcessor(false);
        auto editor = openEditor(*p);
        juce::StringArray overlaps, outside, cramped;
        int checked = 0;

        auto describe = [](juce::Component& c)
        {
            return c.getComponentID().isNotEmpty() ? c.getComponentID() : c.getName().isNotEmpty() ? c.getName() : juce::String(typeid(c).name());
        };
        auto textWidth = [](const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth(f, s); };

        auto check = [&](juce::Component& c)
        {
            // Overlays may cover what is below them; the inside of JUCE's own controls is theirs
            auto isContainer = [](juce::Component& x)
            {
                return dynamic_cast<juce::ComboBox*>(&x) == nullptr && dynamic_cast<juce::Slider*>(&x) == nullptr && dynamic_cast<juce::Label*>(&x) == nullptr
                    && dynamic_cast<juce::Button*>(&x) == nullptr && dynamic_cast<juce::Viewport*>(&x) == nullptr && dynamic_cast<juce::TextEditor*>(&x) == nullptr;
            };
            const bool scrolls = dynamic_cast<juce::Viewport*>(c.getParentComponent()) != nullptr; // its contents are taller than it
            if (scrolls || ! isContainer(c) || &c == editor.get())
                return;
            std::vector<juce::Component*> shown;
            for (auto* child : c.getChildren())
                if (child->isVisible() && dynamic_cast<ValueTip*>(child) == nullptr && dynamic_cast<juce::TooltipWindow*>(child) == nullptr)
                    shown.push_back(child);
            for (size_t i = 0; i < shown.size(); ++i)
            {
                ++checked;
                if (! c.getLocalBounds().contains(shown[i]->getBounds()) || shown[i]->getBounds().isEmpty())
                    outside.addIfNotAlreadyThere(describe(*shown[i]));
                for (size_t k = i + 1; k < shown.size(); ++k)
                    if (shown[i]->getBounds().intersects(shown[k]->getBounds()))
                        overlaps.addIfNotAlreadyThere(describe(*shown[i]) + "/" + describe(*shown[k]));
            }
        };
        auto checkText = [&](juce::Component& c)
        {
            auto need = [&](const juce::Font& f, const juce::String& s, float available)
            {
                if (textWidth(f, s) > available)
                    cramped.addIfNotAlreadyThere(describe(c) + " '" + s + "' " + num(textWidth(f, s)) + ">" + num(available));
            };
            auto& lf = c.getLookAndFeel();
            const auto width = static_cast<float>(c.getWidth());
            if (auto* knob = dynamic_cast<KhaenKnob*>(&c))
                need(knob->getLabelFont(), knob->getName(), width);
            else if (auto* choice = dynamic_cast<SegmentedChoice*>(&c))
                for (int i = 0; i < choice->getNumItems(); ++i)
                    need(choice->getOptionFont(), choice->getItemText(i), choice->getCell(i).getWidth() - 4.0f);
            else if (auto* box = dynamic_cast<juce::ComboBox*>(&c))
                for (int i = 0; i < box->getNumItems(); ++i)
                    need(lf.getComboBoxFont(*box), box->getItemText(i), width - 28.0f);
            else if (auto* button = dynamic_cast<juce::TextButton*>(&c))
                for (const auto& s : button->getButtonText() == "MIDI Learn" ? juce::StringArray { "MIDI Learn", "Move a CC...", "Click a knob", "CC 127 linked" }
                                                                              : juce::StringArray { button->getButtonText() })
                    need(lf.getTextButtonFont(*button, button->getHeight()), s, width - 6.0f);
            else if (auto* toggle = dynamic_cast<juce::ToggleButton*>(&c))
                need(KhaenTheme::font(11.f, true), toggle->getButtonText(), width - 6.0f);
            else if (auto* label = dynamic_cast<juce::Label*>(&c); label != nullptr && dynamic_cast<juce::ComboBox*>(c.getParentComponent()) == nullptr)
                need(label->getFont(), label->getText().endsWith("BPM") ? juce::String("300.0 BPM") : label->getText(),
                     static_cast<float>(label->getBorderSize().subtractedFrom(label->getLocalBounds()).getWidth()));
        };
        auto checkVisible = [&]
        {
            std::function<void(juce::Component&)> visit = [&](juce::Component& c)
            {
                if (! c.isVisible() && &c != editor.get())
                    return;
                check(c);
                checkText(c);
                for (auto* child : c.getChildren())
                    visit(*child);
            };
            visit(*editor);
        };

        bool fills = true;
        for (float scale : { 0.75f, 0.85f, 1.0f, 1.25f, 1.5f })
        {
            editor->setSize(juce::roundToInt(960 * scale), juce::roundToInt(560 * scale));
            auto& content = *findAll<HeaderBar>(*editor).front()->getParentComponent();
            const auto corner = editor->getLocalPoint(&content, juce::Point<float>(960.0f, 560.0f));
            fills = fills && corner.getDistanceFrom({ static_cast<float>(editor->getWidth()), static_cast<float>(editor->getHeight()) }) < 0.1f;

            for (int reed : { 0, 1 })
                for (int fx : { 0, 1 })
                    for (float mode : { 0.0f, 1.0f, 2.0f })
                    {
                        setParam(*p, "crystalMode", mode);
                        editor->showReedPage(reed);
                        editor->showFxPage(fx);
                        editor->refresh();
                        checkVisible();
                    }
        }
        bool pass = report("36a the layout fills the window at every size", fills);

        // The dialogs are overlays over everything else, so only their own contents count
        for (bool help : { true, false })
        {
            help ? editor->toggleHelpDialog() : editor->toggleMidiMappingDialog();
            juce::Component* dialog = help ? static_cast<juce::Component*>(findAll<HelpDialog>(*editor).front())
                                           : static_cast<juce::Component*>(findAll<MidiMappingDialog>(*editor).front());
            forEach(*dialog, [&](juce::Component& c) { check(c); if (c.isVisible()) checkText(c); });
            help ? editor->toggleHelpDialog() : editor->toggleMidiMappingDialog();
        }
        pass &= report("36b no control overlaps another one on any page", checked > 500 && overlaps.isEmpty(), juce::String(checked) + " controls checked " + overlaps.joinIntoString(", "));
        pass &= report("36c none sticks out of its panel", outside.isEmpty(), outside.joinIntoString(", "));
        pass &= report("36d every text fits in its control", cramped.isEmpty(), cramped.joinIntoString(", "));

        // What a host may ask for
        auto* constrainer = editor->getConstrainer();
        auto constrained = [&](int w, int h)
        {
            juce::Rectangle<int> bounds(0, 0, w, h);
            constrainer->checkBounds(bounds, { 0, 0, 960, 560 }, { 0, 0, 5000, 5000 }, false, false, true, true);
            return bounds;
        };
        const auto smallest = constrained(100, 100), largest = constrained(4000, 3000), wide = constrained(1300, 600);
        pass &= report("36e the window stays between 720x420 and 1440x840, always in proportion",
                       editor->isResizable() && smallest.getWidth() == 720 && smallest.getHeight() == 420 && largest.getWidth() == 1440 && largest.getHeight() == 840
                           && std::abs(wide.getWidth() * 560 - wide.getHeight() * 960) < 960,
                       smallest.toString() + " | " + largest.toString() + " | " + wide.toString());
        return pass;
    }

    //==========================================================================
    // 37. The window and the processor stay in step
    bool testSync()
    {
        std::cout << "\n--- Test 37: Presets, Bypass, Tempo and Drone ---" << std::endl;
        auto p = makeProcessor(false);
        auto editor = openEditor(*p);
        auto* presets = findControl<juce::ComboBox>(*editor, "preset");
        bool pass = true;

        p->setCurrentProgram(6);
        editor->refresh();
        pass &= report("37a the preset list follows the host", presets->getSelectedItemIndex() == 6 && presets->getText() == p->getProgramName(6), presets->getText());

        const int count = p->getNumPrograms();
        p->setCurrentProgram(count - 1);
        click(findButton(*editor, ">"));
        const bool wrapsUp = p->getCurrentProgram() == 0 && presets->getSelectedItemIndex() == 0;
        click(findButton(*editor, "<"));
        const bool wrapsDown = p->getCurrentProgram() == count - 1 && presets->getSelectedItemIndex() == count - 1;
        presets->setSelectedItemIndex(3, juce::sendNotificationSync);
        pass &= report("37b < > and the list load presets", wrapsUp && wrapsDown && p->getCurrentProgram() == 3);

        // Reverb preset: the processor places the knobs, both ways
        auto* reverb = findControl<juce::ComboBox>(*editor, "reverbPreset");
        auto reverbKnobs = [&]
        {
            juce::String s;
            for (auto* id : { "reverbSize", "reverbDecay", "reverbMix", "reverbDamp", "reverbWidth" })
                s << num(findControl<KhaenKnob>(*editor, id)->getValue()) << " ";
            return s;
        };
        std::set<juce::String> spaces;
        bool follows = true;
        for (int i = 0; i < reverb->getNumItems(); ++i)
        {
            setParam(*p, "reverbPreset", static_cast<float>(i));
            RealtimeAudit::dispatchPendingMessages();
            follows = follows && reverb->getSelectedItemIndex() == i;
            const auto fromHost = reverbKnobs();
            spaces.insert(fromHost);
            reverb->setSelectedItemIndex((i + 1) % reverb->getNumItems(), juce::sendNotificationSync);
            RealtimeAudit::dispatchPendingMessages();
            follows = follows && juce::roundToInt(getParam(*p, "reverbPreset")) == (i + 1) % reverb->getNumItems() && reverbKnobs() != fromHost;
        }
        pass &= report("37c each reverb space moves its five knobs, from the host and from the list", follows && static_cast<int>(spaces.size()) == reverb->getNumItems(),
                       juce::String(static_cast<int>(spaces.size())) + " spaces");

        // Bypass: with the button on, the output is the same as without the effect
        struct Fx { const char* bypass; std::vector<std::pair<const char*, float>> settings; };
        const std::vector<Fx> effects {
            { "delayBypass",   { { "delayMix", 0.8f }, { "delayFeedback", 0.5f } } },
            { "crystalBypass", { { "crystalMix", 0.8f } } },
            { "harmonBypass",  { { "harmonMix", 0.8f }, { "harmonShift", 7.0f } } },
            { "reverbBypass",  { { "reverbMix", 0.8f } } } };
        juce::String levels;
        bool real = true;
        for (const auto& fx : effects)
        {
            auto play = [&](bool mixed, bool pressed)
            {
                auto q = makeProcessor(false);
                for (const auto& other : effects)
                    setParam(*q, other.bypass, 1.0f);
                if (mixed)
                    for (const auto& s : fx.settings)
                        setParam(*q, s.first, s.second);
                setParam(*q, fx.bypass, 0.0f);
                auto window = openEditor(*q);
                if (pressed || ! mixed)
                    findControl<juce::ToggleButton>(*window, fx.bypass)->setToggleState(true, juce::sendNotificationSync);
                render(*q, {}, 0.3);
                return render(*q, { { 0.0, on(60) }, { 0.5, off(60) } }, 1.5);
            };
            const auto dry = play(false, true);
            auto differenceDb = [&](juce::AudioBuffer<float> other)
            {
                for (int ch = 0; ch < 2; ++ch)
                    other.addFrom(ch, 0, dry, ch, 0, dry.getNumSamples(), -1.0f);
                return rmsDb(other, 0.0, 1.5);
            };
            const float active = differenceDb(play(true, false)), bypassed = differenceDb(play(true, true));
            levels << fx.bypass << " " << num(active) << "/" << num(bypassed) << "  ";
            real = real && active > -50.0f && bypassed < -90.0f;
        }
        pass &= report("37d Bypass gives back the dry sound (difference on/bypassed, dBFS)", real, levels);

        // Tap tempo
        {
            setParam(*p, "delaySync", 1.0f);
            auto* tap = findButton(*editor, "Tap");
            for (int i = 0; i < 4; ++i)
            {
                if (i > 0)
                    juce::Thread::sleep(400);
                click(tap);
            }
            editor->refresh();
            juce::String readout;
            for (auto* label : findAll<juce::Label>(*editor))
                if (label->getText().endsWith("BPM"))
                    readout = label->getText();
            pass &= report("37e Tap sets the tempo, shows it and turns Sync off", std::abs(readout.getDoubleValue() - 150.0) < 12.0
                               && ! findControl<juce::ToggleButton>(*editor, "delaySync")->getToggleState(), readout);
        }

        // Clear Wax
        {
            auto* clear = findControl<juce::TextButton>(*editor, "clearWax");
            findControl<juce::ComboBox>(*editor, "droneMode")->setSelectedItemIndex(2, juce::sendNotificationSync);
            editor->refresh();
            const bool offAtFirst = ! clear->isEnabled();
            render(*p, { { 0.0, on(48) }, { 0.0, on(55) }, { 0.4, off(48) }, { 0.4, off(55) } }, 0.6);
            editor->refresh();
            const bool waxed = p->isNoteWaxed(48) && p->isNoteWaxed(55) && clear->isEnabled();
            click(clear);
            render(*p, {}, 0.05);
            editor->refresh();
            pass &= report("37f Clear takes the wax off, and is only active when there is any", offAtFirst && waxed && ! p->isNoteWaxed(48) && ! p->isNoteWaxed(55) && ! clear->isEnabled());
        }
        return pass;
    }

    //==========================================================================
    // 38. MIDI Learn
    bool testMidiLearn()
    {
        std::cout << "\n--- Test 38: MIDI Learn ---" << std::endl;
        auto p = makeProcessor(false);
        auto& midi = p->getMidiCCManager();
        midi.clearAll();
        auto editor = openEditor(*p);
        editor->refresh();
        auto* button = findButton(*editor, "MIDI Learn");
        auto* knob   = findControl<KhaenKnob>(*editor, "lipDamping");
        const auto values = getValues(*p);

        const auto calm = paintEditor(*editor);
        click(button);
        editor->refresh();
        const auto asking = button->getButtonText();
        const bool lit = button->getToggleState();
        drag(*knob, 60);
        editor->refresh();
        const auto waiting = button->getButtonText();
        const auto learning = paintEditor(*editor);
        const auto area = editor->getLocalArea(knob, knob->getLocalBounds());
        int differentPixels = 0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                differentPixels += calm.getPixelAt(x, y) != learning.getPixelAt(x, y);

        bool pass = report("38a the button and the knob show what to do next", lit && asking == "Click a knob" && waiting == "Move a CC..." && differentPixels > 100,
                           asking + " > " + waiting + ", " + juce::String(differentPixels) + " pixels");
        pass &= report("38b choosing a knob does not move it", midi.isLearningParam("lipDamping") && getValues(*p) == values);

        render(*p, { { 0.0, cc(21, 127) } }, 0.02);
        editor->refresh();
        pass &= report("38c the controller gets linked and the button says so", midi.getCCForParam("lipDamping") == 21 && button->getButtonText() == "CC 21 linked" && ! midi.isLearning(),
                       button->getButtonText());

        click(button); // done
        render(*p, { { 0.0, cc(21, 0) } }, 0.02);
        editor->refresh();
        const double low = knob->getValue();
        render(*p, { { 0.0, cc(21, 127) } }, 0.02);
        editor->refresh();
        pass &= report("38d the controller then moves the knob on screen", knob->getValue() > low + 0.9 * (knob->getMaximum() - knob->getMinimum()), num(low) + " > " + num(knob->getValue()));

        // The map lists the same parameters and closes itself through its own button
        editor->toggleMidiMappingDialog();
        const bool lists = findAll<MidiMappingDialog>(*editor).size() == 1;
        click(findButton(*findAll<MidiMappingDialog>(*editor).front(), "X"));
        RealtimeAudit::dispatchPendingMessages();
        pass &= report("38e the MIDI map opens and closes", lists && findAll<MidiMappingDialog>(*editor).empty());

        click(button);
        knob->mouseDown(mouse(*knob, { 20, 20 }));
        editor.reset();
        pass &= report("38f closing the window cancels the wait", ! midi.isLearning());
        render(*p, { { 0.0, cc(30, 64) } }, 0.02);
        midi.applyPendingChanges();
        pass &= report("38g and keeps the link that was made", midi.getCCForParam("lipDamping") == 21);
        return pass;
    }

    //==========================================================================
    // 39. Meters and display data
    bool testMeters()
    {
        std::cout << "\n--- Test 39: Meters, Badge and Display Data ---" << std::endl;
        auto p = makeProcessor(true);
        auto editor = openEditor(*p);
        auto* meter = findAll<StereoMeter>(*editor).front();
        const auto leds = findAll<Led>(*editor); // MIDI, limiter
        bool pass = true;

        editor->refresh();
        pass &= report("39a silence shows nothing", meter->getLevel(0) == 0.0f && leds[0]->getLevel() == 0.0f && leds[1]->getLevel() == 0.0f);

        const auto out = render(*p, { { 0.0, on(60) }, { 0.0, on(67) } }, 0.5);
        editor->refresh();
        const float shown = p->getOutputPeak(0), real = out.getMagnitude(0, at(0.3), at(0.2));
        pass &= report("39b the meter shows the peak of the output", juce::Decibels::gainToDecibels(shown / real) < 1.0f && juce::Decibels::gainToDecibels(shown / real) > -3.0f
                           && std::abs(meter->getLevel(0) - StereoMeter::toProportion(shown)) < 0.001f && meter->getLevel(1) > 0.0f,
                       num(juce::Decibels::gainToDecibels(shown)) + " / " + num(juce::Decibels::gainToDecibels(real)) + " dBFS");
        pass &= report("39c the MIDI LED lights up; the GR LED stays off", leds[0]->getLevel() == 1.0f && leds[1]->getLevel() == 0.0f && p->getGainReductionDb() < 0.05f);

        std::array<float, KhaenAudioProcessor::kMaxRecentOutput> wave {};
        p->copyRecentOutput(wave.data(), static_cast<int>(wave.size()));
        bool same = true;
        for (int i = 0; i < static_cast<int>(wave.size()); ++i)
            same = same && wave[static_cast<size_t>(i)] == out.getSample(0, out.getNumSamples() - static_cast<int>(wave.size()) + i);
        pass &= report("39d the waveform is the real output, sample by sample", same);

        setParam(*p, "masterVolume", 1000.0f); // clamped to its maximum
        std::vector<Event> chord;
        for (int note : { 48, 52, 55, 60, 64, 67, 72, 76 })
            chord.push_back({ 0.0, on(note, 127) });
        render(*p, chord, 0.5);
        editor->refresh();
        pass &= report("39e the GR LED lights up when the limiter works", p->getGainReductionDb() > 0.5f && leds[1]->getLevel() > 0.4f, num(p->getGainReductionDb()) + " dB");
        pass &= report("39f sounding notes are published for the pipes", p->isNoteSounding(48) && p->isNoteSounding(76) && ! p->isNoteSounding(50));

        render(*p, { { 0.0, cc(120, 0) } }, 3.0);
        for (int i = 0; i < 40; ++i)
            editor->refresh();
        pass &= report("39g they all go back to rest", meter->getLevel(0) == 0.0f && leds[0]->getLevel() == 0.0f && leds[1]->getLevel() == 0.0f && ! p->isNoteSounding(48));

        auto sendAll = [&](const juce::MidiBuffer& messages)
        {
            juce::AudioBuffer<float> block(2, kBlockSize);
            auto copy = messages;
            p->processBlock(block, copy);
        };
        const bool before = p->isMpeActive();
        sendAll(juce::MPEMessages::setLowerZone(15));
        const bool during = p->isMpeActive();
        sendAll(juce::MPEMessages::clearAllZones());
        pass &= report("39h the badge knows when an MPE controller is connected", ! before && during && ! p->isMpeActive());
        return pass;
    }

    //==========================================================================
    // 40. Fonts and name
    bool testFonts()
    {
        std::cout << "\n--- Test 40: Embedded Fonts and Lao Name ---" << std::endl;
        const auto name = KhaenTheme::laoName();
        bool pass = report("40a the Lao name is U+0EC1 U+0E84 U+0E99", name.length() == 3 && name[0] == 0x0ec1 && name[1] == 0x0e84 && name[2] == 0x0e99);

        const auto lao = KhaenTheme::laoFont(18.0f);
        bool glyphs = lao.getTypefaceName().containsIgnoreCase("Lao");
        for (int i = 0; i < name.length(); ++i)
            glyphs = glyphs && lao.getTypefacePtr()->getNominalGlyphForCodepoint(name[i]).value_or(0) != 0;
        pass &= report("40b the embedded font has its three letters", glyphs, lao.getTypefaceName());

        bool latin = true;
        const auto letters = juce::String::fromUTF8("KHAENkhaen0123456789±áéíóúñ¿¡%.-+<>#");
        for (bool bold : { false, true })
            for (auto c = letters.getCharPointer(); ! c.isEmpty(); ++c)
                latin = latin && KhaenTheme::font(12.0f, bold).getTypefacePtr()->getNominalGlyphForCodepoint(*c).value_or(0) != 0;
        pass &= report("40c the text fonts cover everything the window writes", latin);

        // Fully vector: nothing but fonts and their licence is embedded
        juce::StringArray resources;
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            resources.add(BinaryData::getNamedResourceOriginalFilename(BinaryData::namedResourceList[i]));
        bool onlyFonts = resources.size() == 4;
        for (const auto& r : resources)
            onlyFonts = onlyFonts && (r.endsWith(".ttf") || r == "OFL.txt");
        pass &= report("40d no bitmap is embedded", onlyFonts, resources.joinIntoString(", "));
        return pass;
    }

    //==========================================================================
    // 41. Renders for visual review
    bool testRenders()
    {
        std::cout << "\n--- Test 41: PNG Renders ---" << std::endl;
        auto p = makeProcessor(false);
        p->setCurrentProgram(1);
        setParam(*p, "droneMode", 2.0f);

        // Two waxed reeds under a melody
        render(*p, { { 0.0, on(50, 110) }, { 0.0, on(57, 110) } }, 0.5);
        render(*p, { { 0.0, off(50) }, { 0.0, off(57) }, { 0.05, on(69, 115) }, { 0.05, on(74, 105) }, { 0.05, on(78, 105) } }, 0.8);

        bool pass = true;
        auto save = [&](KhaenEditor& editor, const juce::String& file, bool needsLacquer)
        {
            const auto image = paintEditor(editor);
            int gold = 0, lacquer = 0;
            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto c = image.getPixelAt(x, y);
                    auto near = [&](juce::Colour t) { return std::abs(c.getRed() - t.getRed()) + std::abs(c.getGreen() - t.getGreen()) + std::abs(c.getBlue() - t.getBlue()) < 30; };
                    gold    += near(KhaenTheme::gold);
                    lacquer += near(KhaenTheme::lacquer);
                }
            const auto target = getTestOutputDir().getChildFile(file);
            target.deleteFile();
            juce::FileOutputStream stream(target);
            juce::PNGImageFormat png;
            const bool written = stream.openedOk() && png.writeImageToStream(image, stream);
            pass &= report(target.getFullPathName(), written && gold > 200 && (! needsLacquer || lacquer > 100),
                           juce::String(image.getWidth()) + "x" + juce::String(image.getHeight()));
        };

        auto editor = openEditor(*p);
        for (int percent : { 75, 100, 150 })
        {
            editor->setSize(960 * percent / 100, 560 * percent / 100);
            for (int i = 0; i < 3; ++i)
                editor->refresh();
            save(*editor, "khaen_ui_" + juce::String(percent) + ".png", true);
        }

        editor->setSize(960, 560);
        editor->showReedPage(1);
        editor->showFxPage(1);
        editor->refresh();
        save(*editor, "khaen_ui_page2.png", false);
        editor->showReedPage(0);
        editor->showFxPage(0);
        setParam(*p, "crystalMode", 2.0f);
        editor->setLearnMode(true);
        if (auto* knob = findControl<KhaenKnob>(*editor, "blowPressure"))
            knob->mouseDown(mouse(*knob, { 20, 20 }));
        for (int i = 0; i < 5; ++i)
            editor->refresh();
        if (auto* knob = findControl<KhaenKnob>(*editor, "delayHfDamp"))
            knob->mouseEnter(mouse(*knob, { 20, 20 }, 0));
        save(*editor, "khaen_ui_learn.png", true);
        editor->setLearnMode(false);
        editor->toggleHelpDialog();
        save(*editor, "khaen_ui_help.png", false);
        editor->toggleHelpDialog();
        editor->toggleMidiMappingDialog();
        save(*editor, "khaen_ui_midimap.png", false);
        return pass;
    }
}

bool runPhase3Tests(const juce::String& only)
{
    struct { const char* name; bool (*run)(); } tests[] = {
        { "lifecycle", testLifecycle },
        { "controls",  testControlsExist },
        { "knobs",     testKnobs },
        { "layout",    testLayout },
        { "sync",      testSync },
        { "midilearn", testMidiLearn },
        { "meters",    testMeters },
        { "fonts",     testFonts },
        { "renders",   testRenders },
    };

    bool pass = true, found = false;
    for (const auto& t : tests)
        if (only.isEmpty() || only == t.name)
        {
            found = true;
            pass = t.run() && pass;
        }
    return pass && found;
}
