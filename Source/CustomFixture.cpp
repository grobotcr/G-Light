#include "CustomFixture.h"

namespace gl
{
using namespace juce;

static String u8 (const char* s) { return String::fromUTF8 (s); }
static const char* letters = "DRGBWXPT";
static StringArray typeNames()
{
    return { u8 ("Intensidad / dimmer (D)"), "Rojo (R)", "Verde (G)", "Azul (B)", "Blanco (W)", u8 ("Otro: estrobo, modo, macro, motor… (X)"), u8 ("Pan, movimiento horizontal (P)"), u8 ("Tilt, movimiento vertical (T)") };
}
static String defaultName (int type, int k)
{
    switch (type)
    {
        case 0: return "Dimmer";
        case 1: return "Rojo";
        case 2: return "Verde";
        case 3: return "Azul";
        case 4: return "Blanco";
        case 6: return "Pan";
        case 7: return "Tilt";
        default: return "Canal " + String (k + 1);
    }
}

CustomFixtureEditor::CustomFixtureEditor (const LibraryEntry* e, std::function<void (LibraryEntry)> save) : onSave (std::move (save))
{
    auto label = [this] (Label& l, const String& t, float size = 13.0f, Colour c = ui::dim, bool bold = false) {
        l.setText (t, dontSendNotification);
        l.setFont (ui::font (size, bold));
        l.setColour (Label::textColourId, c);
        addAndMakeVisible (l);
    };
    label (lMaker, "Marca");
    label (lModel, "Modelo");
    label (lCount, "Cantidad de canales");
    label (help, u8 ("Copiá la tabla de canales DMX del manual. Elegí el tipo de cada canal: Intensidad y colores los maneja la rueda de color; "
                     "«Otro» queda como fader manual. Reposo es el valor con el que arranca (por ejemplo 255 si la luz necesita ese canal arriba para encender)."), 12.5f);
    label (colType, "Tipo", 11.5f, ui::dim, true);
    label (colName, "Nombre del canal", 11.5f, ui::dim, true);
    label (colRest, "Reposo", 11.5f, ui::dim, true);
    for (auto* t : { &maker, &model, &count }) { addAndMakeVisible (t); t->setJustification (Justification::centredLeft); t->setIndents (8, 0); }
    count.setInputRestrictions (3, "0123456789");
    for (auto* b : { &bCount, &bSave, &bCancel }) addAndMakeVisible (b);
    bSave.setColour (TextButton::textColourOffId, ui::lime);
    view.setViewedComponent (&rowsBox, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);

    bCount.onClick = [this] { setCount (count.getText().getIntValue()); };
    count.onReturnKey = [this] { setCount (count.getText().getIntValue()); };
    bCancel.onClick = [this] { close(); };
    bSave.onClick = [this] {
        if (model.getText().trim().isEmpty()) return info ("Luminaria", u8 ("Escribí el modelo."));
        if (rows.isEmpty()) return info ("Luminaria", u8 ("Indicá la cantidad de canales y tocá Aplicar."));
        LibraryEntry out;
        out.maker = maker.getText().trim().isNotEmpty() ? maker.getText().trim() : u8 ("Mis luminarias");
        out.model = model.getText().trim();
        out.type = "Personalizada";
        Profile::Mode m;
        m.name = String (rows.size()) + " canales";
        for (int k = 0; k < rows.size(); ++k)
        {
            int t = jlimit (0, 5, rows[k]->type.getSelectedItemIndex());
            m.order << String::charToString ((juce_wchar) letters[t]);
            m.channels.add (rows[k]->name.getText().trim().isNotEmpty() ? rows[k]->name.getText().trim() : defaultName (t, k));
            m.defaults.push_back (jlimit (0, 255, rows[k]->rest.getText().getIntValue()));
        }
        out.modes.push_back (m);
        if (onSave) onSave (out);
        close();
    };

    if (e != nullptr && ! e->modes.empty())
    {
        maker.setText (e->maker, false);
        model.setText (e->model, false);
        auto& m = e->modes[0];
        count.setText (String (m.order.length()), false);
        setCount (m.order.length());
        for (int k = 0; k < rows.size(); ++k)
        {
            rows[k]->type.setSelectedItemIndex (jmax (0, String (letters).indexOfChar (m.order[k])), dontSendNotification);
            rows[k]->name.setText (m.channels[k], false);
            rows[k]->rest.setText (k < (int) m.defaults.size() && m.defaults[(size_t) k] ? String (m.defaults[(size_t) k]) : String(), false);
        }
    }
    else
    {
        count.setText ("8", false);
        setCount (8);
    }
    setSize (640, 640);
}

void CustomFixtureEditor::setCount (int n)
{
    n = jlimit (1, 512, n);
    count.setText (String (n), false);
    while (rows.size() > n) rows.removeLast();
    while (rows.size() < n)
    {
        int k = rows.size();
        auto* r = rows.add (new Row());
        r->number.setText (String (k + 1), dontSendNotification);
        r->number.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::plain)));
        r->number.setColour (Label::textColourId, ui::dim);
        r->type.addItemList (typeNames(), 1);
        // Sugerencia típica: canal 1 dimmer, luego R G B W, el resto "otro"
        int guess = k == 0 ? 0 : k <= 4 ? k : 5;
        r->type.setSelectedItemIndex (guess, dontSendNotification);
        r->name.setText (defaultName (guess, k), false);
        r->rest.setInputRestrictions (3, "0123456789");
        r->rest.setTextToShowWhenEmpty ("0", ui::dim);
        for (auto* t : { &r->name, &r->rest }) { t->setJustification (Justification::centredLeft); t->setIndents (6, 0); }
        r->type.onChange = [r, k] {
            auto current = r->name.getText().trim();
            bool isDefault = current.isEmpty();
            for (int t = 0; t < 6; ++t) isDefault = isDefault || current == defaultName (t, k);
            if (isDefault) r->name.setText (defaultName (r->type.getSelectedItemIndex(), k), false);
        };
        for (auto* c : std::initializer_list<Component*> { &r->number, &r->type, &r->name, &r->rest }) rowsBox.addAndMakeVisible (c);
    }
    resized();
}

void CustomFixtureEditor::close()
{
    if (auto* dw = findParentComponentOfClass<DialogWindow>()) dw->exitModalState (0);
}

void CustomFixtureEditor::paint (Graphics& g) { g.fillAll (ui::bar); }

void CustomFixtureEditor::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    auto line = [&r] (Label& l, Component& c, Component* extra = nullptr) {
        auto x = r.removeFromTop (32);
        l.setBounds (x.removeFromLeft (150));
        if (extra) { extra->setBounds (x.removeFromRight (90)); x.removeFromRight (8); }
        c.setBounds (x);
        r.removeFromTop (8);
    };
    line (lMaker, maker);
    line (lModel, model);
    line (lCount, count, &bCount);
    help.setBounds (r.removeFromTop (54));
    r.removeFromTop (6);
    auto buttons = r.removeFromBottom (36);
    bCancel.setBounds (buttons.removeFromRight (110));
    buttons.removeFromRight (8);
    bSave.setBounds (buttons.removeFromRight (230));
    r.removeFromBottom (10);
    auto head = r.removeFromTop (20);
    head.removeFromLeft (40);
    colType.setBounds (head.removeFromLeft (250));
    colRest.setBounds (head.removeFromRight (80));
    colName.setBounds (head);
    view.setBounds (r);
    int w = jmax (300, view.getWidth() - view.getScrollBarThickness() - 4);
    int y = 0;
    for (auto* row : rows)
    {
        row->number.setBounds (0, y, 36, 30);
        row->type.setBounds (40, y, 246, 30);
        row->rest.setBounds (w - 70, y, 70, 30);
        row->name.setBounds (294, y, w - 70 - 8 - 294, 30);
        y += 36;
    }
    rowsBox.setSize (w, jmax (1, y));
}

void openCustomFixtureEditor (const LibraryEntry* existing, std::function<void (LibraryEntry)> onSave)
{
    DialogWindow::LaunchOptions o;
    o.content.setOwned (new CustomFixtureEditor (existing, std::move (onSave)));
    o.dialogTitle = existing ? u8 ("Editar luminaria") : u8 ("Nueva luminaria personalizada");
    o.dialogBackgroundColour = ui::bar;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}
}
