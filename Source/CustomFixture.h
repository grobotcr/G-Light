// Ventana para crear o editar una luminaria propia: cantidad de canales y, por canal, tipo, nombre y valor de reposo.
#pragma once
#include "Dialogs.h"
#include "Library.h"

namespace gl
{
class CustomFixtureEditor : public juce::Component
{
public:
    CustomFixtureEditor (const LibraryEntry* existing, std::function<void (LibraryEntry)> onSave);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Row
    {
        juce::Label number;
        juce::ComboBox type;
        juce::TextEditor name, rest;
    };
    void setCount (int n);
    void close();
    juce::TextEditor maker, model, count;
    juce::Label lMaker, lModel, lCount, help, colType, colName, colRest;
    juce::TextButton bCount { "Aplicar" }, bSave { "Guardar en Mis luminarias" }, bCancel { "Cancelar" };
    juce::Viewport view;
    juce::Component rowsBox;
    juce::OwnedArray<Row> rows;
    std::function<void (LibraryEntry)> onSave;
};

void openCustomFixtureEditor (const LibraryEntry* existing, std::function<void (LibraryEntry)> onSave);
}
