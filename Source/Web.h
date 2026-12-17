// Control web: una página para celular o tablet en la misma red, sin instalar nada.
#pragma once
#include "Show.h"

namespace gl
{
class WebServer : private juce::Thread
{
public:
    explicit WebServer (Show&);
    ~WebServer() override;
    bool start (int port, const juce::String& pin);
    void stop();
    bool running() const { return server != nullptr; }
    int port() const { return listenPort; }
    juce::StringArray urls() const;
    std::function<void()> onAction;          // se llama desde el hilo web tras cada acción
    juce::String handle (const juce::String& method, const juce::String& target, const juce::String& pinHeader, int& status, juce::String& type);

private:
    void run() override;
    void serve (juce::StreamingSocket&);
    Show& show;
    std::unique_ptr<juce::StreamingSocket> server;
    int listenPort = 8080;
    juce::String pin;
};

juce::String webState (Show&);
}
