// Biblioteca de luminarias: genéricas + perfiles de la biblioteca abierta de QLC+ (Apache 2.0).
#pragma once
#include "Core.h"

namespace gl
{
struct LibraryEntry
{
    juce::String maker, model, type;
    std::vector<Profile::Mode> modes;
    bool generic = false, user = false;
    juce::String title() const { return generic ? model : maker + u8sep() + model; }
    static juce::String u8sep() { return juce::String::fromUTF8 (" · "); }
};

class Library
{
public:
    void load (const void* gzData, size_t size);   // índice comprimido (Assets/library.json.gz)
    const std::vector<LibraryEntry>& all() const { return entries; }
    std::vector<int> search (const juce::String& text, int limit = 400) const;
    int makers() const;
    // Mis luminarias: perfiles creados o importados por el usuario (se guardan aparte)
    void addUser (LibraryEntry, const juce::String& replaceMaker = {}, const juce::String& replaceModel = {});
    juce::var userToVar() const;
    void userFromVar (const juce::var&);
    int userCount() const { return users; }
private:
    std::vector<LibraryEntry> entries;
    int generics = 0, users = 0;
};
}
