// Patch y universos: biblioteca de luminarias, grilla de 512 canales con arrastre de direcciones y detalle.
#pragma once
#include "Dialogs.h"
#include "Library.h"
#include "Show.h"

namespace gl
{
class PatchGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    PatchGrid (Show& s, const Levels& l) : show (s), live (l) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    int universe = 0;
    std::function<void (int fixture)> onSelect;
    std::function<void (int cell)> onEmpty;
    std::function<void (int fixture, int address)> onMove;
private:
    juce::Rectangle<float> cell (int i) const;
    int cellAt (juce::Point<float>) const;
    int ownerOf (int u, int ch) const;
    bool fits (int fixture, int address) const;
    void outline (juce::Graphics&, int start, int length, juce::Colour, float thickness, bool fill);
    Show& show;
    const Levels& live;
    int dragging = -1, grabOffset = 0, target = -1;
    bool moved = false;
};

class PatchPage : public juce::Component, private juce::ListBoxModel
{
public:
    PatchPage (Show&, const Levels&, Library&);
    bool keyPressed (const juce::KeyPress&) override;
    void focusEntry (const juce::String& text);   // busca y selecciona una entrada
    std::function<void()> onDelete, onLibraryChanged;
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (int universes);     // cada cuadro (valores en vivo)
    void patchChanged();              // cuando cambia el patch o la selección
    std::function<void()> onChanged;
private:
    int getNumRows() override { return (int) results.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int row) override;
    void runSearch();
    void entryChanged();
    void suggestAddress();
    void addFixtures();
    void showSelection();
    void applySelection();
    const LibraryEntry* entry() const;
    const Profile::Mode* mode() const;

    Show& show;
    Library& library;
    std::vector<int> results;
    PatchGrid grid;
    juce::ListBox list;
    juce::TextEditor search, preview, customOrder, customNames, name, count, address, selName, selAddress, channels;
    juce::ComboBox modeBox, addUniverse, universe, selUniverse;
    juce::Label hLib, hAdd, hSel, legend, lMode, lName, lCount, lU, lA, lOrder, lNames, lSelName, lSelU, lSelA, libInfo;
    juce::TextButton bAdd { juce::String::fromUTF8 ("＋ Añadir al patch") }, bApply { "Aplicar cambios" },
        bRemove { "Retirar luminaria" }, bSaveCustom { "Guardar en Mis luminarias" },
        bCreate { juce::String::fromUTF8 ("＋ Crear luminaria") }, bEdit { "Editar" };
    void saveCustom();
    juce::StringArray customLabels() const;
    int universes = 0, selected = -1;
    juce::String editMaker, editModel;
    size_t lastRig = 999999;
};
}
