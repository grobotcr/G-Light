#include "MainComponent.h"

class GLightApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override { window = std::make_unique<Window>(); }
    void shutdown() override { window.reset(); }

    void systemRequestedQuit() override
    {
        auto* main = window ? dynamic_cast<gl::MainComponent*> (window->getContentComponent()) : nullptr;
        if (main != nullptr && main->emitting())
        {
            gl::confirm ("Cerrar G-Light", juce::String::fromUTF8 ("La salida DMX está activa. Usá STOP y verificá el estado de las luces antes de cerrar. ¿Cerrar igual?"),
                         "Cerrar", [] { juce::JUCEApplication::quit(); });
            return;
        }
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override
    {
        if (window) window->toFront (true);
    }

private:
    struct Window : public juce::DocumentWindow
    {
        Window() : DocumentWindow ("G-Light", juce::Colour (0xff101114), allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new gl::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (980, 640, 10000, 10000);
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            if (area != nullptr && (area->userArea.getWidth() < 1320 || area->userArea.getHeight() < 800))
                setBounds (area->userArea.reduced (8));
            else
                centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (GLightApplication)
