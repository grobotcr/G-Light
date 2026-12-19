#include "PatchPage.h"
#include "CustomFixture.h"

namespace gl
{
using namespace juce;

static String u8 (const char* s) { return String::fromUTF8 (s); }
static Colour hueOf (int i) { return Colour::fromHSV (std::fmod (i * 0.137f, 1.0f), 0.55f, 0.95f, 1.0f); }
static Font mono (float size) { return Font (FontOptions (Font::getDefaultMonospacedFontName(), size, Font::plain)); }

// ================================================================ Grilla
Rectangle<float> PatchGrid::cell (int i) const
{
    float w = getWidth() / 32.0f, h = getHeight() / 16.0f;
    return { (i % 32) * w, (i / 32) * h, w, h };
}

int PatchGrid::cellAt (Point<float> p) const
{
    int col = jlimit (0, 31, (int) (p.x / (getWidth() / 32.0f)));
    int row = jlimit (0, 15, (int) (p.y / (getHeight() / 16.0f)));
    return row * 32 + col;
}

int PatchGrid::ownerOf (int u, int ch) const
{
    for (int i = 0; i < (int) show.rig.size(); ++i)
    {
        auto& f = show.rig[(size_t) i];
        if (f.u == u && ch >= f.a - 1 && ch < f.a - 1 + f.ch.length()) return i;
    }
    return -1;
}

bool PatchGrid::fits (int fx, int a) const
{
    auto& f = show.rig[(size_t) fx];
    if (a < 1 || a + f.ch.length() - 1 > 512) return false;
    for (int k = 0; k < f.ch.length(); ++k)
    {
        int o = ownerOf (universe, a - 1 + k);
        if (o >= 0 && o != fx) return false;
    }
    return true;
}

void PatchGrid::outline (Graphics& g, int start, int length, Colour c, float thick, bool fill)
{
    int end = start + length - 1;
    for (int row = start / 32; row <= end / 32 && row < 16; ++row)
    {
        int s = jmax (start, row * 32), e = jmin (end, row * 32 + 31);
        auto r = cell (s).getUnion (cell (e)).reduced (1.5f);
        if (fill) { g.setColour (c.withAlpha (0.20f)); g.fillRoundedRectangle (r, 5); }
        g.setColour (c);
        g.drawRoundedRectangle (r, 5, thick);
    }
}

void PatchGrid::paint (Graphics& g)
{
    g.fillAll (Colour (0xff121418));
    auto lv = live.find (universe);
    bool big = getWidth() > 900;
    for (int i = 0; i < 512; ++i)
    {
        auto r = cell (i).reduced (1);
        int v = lv != live.end() ? lv->second[(size_t) i] : 0;
        g.setColour (Colour (0xff181a1f));
        g.fillRect (r);
        if (v > 0)
        {
            g.setColour (ui::lime.withAlpha (0.10f + 0.45f * v / 255.0f));
            g.fillRect (r.withTop (r.getBottom() - r.getHeight() * v / 255.0f));
        }
    }
    // Bloques de luminarias
    for (int i = 0; i < (int) show.rig.size(); ++i)
    {
        auto& f = show.rig[(size_t) i];
        if (f.u != universe) continue;
        bool sel = show.sel.count (i) > 0;
        outline (g, f.a - 1, f.ch.length(), sel ? ui::lime : hueOf (i), sel ? 2.5f : 1.2f, true);
        auto first = cell (f.a - 1);
        int span = jmin (f.ch.length(), 32 - (f.a - 1) % 32);
        if (span >= 2)
        {
            g.setColour (sel ? ui::lime : hueOf (i).brighter (0.3f));
            g.setFont (ui::font (big ? 11.5f : 10.0f, true));
            g.drawText (f.name, first.withWidth (first.getWidth() * span).reduced (6, 3).toNearestInt().withHeight ((int) (first.getHeight() * 0.45f)),
                        Justification::topLeft, true);
        }
    }
    float cw = getWidth() / 32.0f;
    float small = jlimit (7.0f, 10.5f, cw * 0.30f), value = jlimit (8.0f, 13.0f, cw * 0.38f);
    for (int i = 0; i < 512; ++i)
    {
        auto r = cell (i).reduced (jmin (4.0f, cw * 0.1f), 3);
        int owner = ownerOf (universe, i);
        int v = lv != live.end() ? lv->second[(size_t) i] : 0;
        bool covered = false;
        if (owner >= 0)
        {
            auto& f = show.rig[(size_t) owner];
            int span = jmin (f.ch.length(), 32 - (f.a - 1) % 32);
            covered = span >= 2 && i - (f.a - 1) < span;   // primera fila del bloque: ahí va el nombre
        }
        if (! covered)
        {
            g.setColour (ui::dim.withAlpha (0.75f));
            g.setFont (mono (small));
            g.drawText (String (i + 1), r.toNearestInt(), Justification::topLeft, false);
        }
        if (owner >= 0 && big)
        {
            auto& f = show.rig[(size_t) owner];
            g.setColour (ui::dim);
            g.setFont (mono (9.5f));
            g.drawText (String::charToString (f.ch[i - (f.a - 1)]), r.toNearestInt(), Justification::bottomLeft);
        }
        g.setColour (v > 0 ? Colours::white : ui::dim.withAlpha (0.3f));
        g.setFont (mono (value));
        g.drawText (String (v), r.toNearestInt(), Justification::bottomRight, false);
    }
    if (dragging >= 0 && moved && target >= 1 && dragging < (int) show.rig.size())
    {
        auto& f = show.rig[(size_t) dragging];
        bool ok = fits (dragging, target);
        outline (g, jlimit (0, 511, target - 1), jmin (f.ch.length(), 512 - (target - 1)), ok ? ui::lime : ui::red, 3.0f, true);
        g.setColour (ok ? ui::lime : ui::red);
        g.setFont (ui::font (13, true));
        g.drawText (ok ? u8 ("→ dirección ") + String (target) : u8 ("No cabe ahí"), cell (jlimit (0, 511, target - 1)).translated (0, -18).withWidth (220).toNearestInt(),
                    Justification::left);
    }
}

void PatchGrid::mouseDown (const MouseEvent& e)
{
    int c = cellAt (e.position);
    int o = ownerOf (universe, c);
    moved = false; target = -1;
    if (o >= 0)
    {
        dragging = o;
        grabOffset = c - (show.rig[(size_t) o].a - 1);
        if (onSelect) onSelect (o);
    }
    else
    {
        dragging = -1;
        if (onEmpty) onEmpty (c);
    }
    repaint();
}

void PatchGrid::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    if (e.getDistanceFromDragStart() > 4) moved = true;
    target = cellAt (e.position) - grabOffset + 1;
    repaint();
}

void PatchGrid::mouseUp (const MouseEvent&)
{
    if (dragging >= 0 && moved && target >= 1 && fits (dragging, target) && target != show.rig[(size_t) dragging].a && onMove)
        onMove (dragging, target);
    dragging = -1; moved = false; target = -1;
    repaint();
}

void PatchGrid::mouseMove (const MouseEvent& e)
{
    int c = cellAt (e.position);
    int o = ownerOf (universe, c);
    auto lv = live.find (universe);
    int v = lv != live.end() ? lv->second[(size_t) c] : 0;
    String t = "Canal " + String (c + 1) + " = " + String (v);
    if (o >= 0)
    {
        auto& f = show.rig[(size_t) o];
        int k = c - (f.a - 1);
        t << u8 (" · ") << f.name << u8 (" · ") << f.label (k) << " (" << String::charToString (f.ch[k]) << u8 (") · arrastrá para mover");
    }
    else t << u8 (" · libre · tocá para añadir aquí");
    setTooltip (t);
}

// ================================================================ Página
PatchPage::PatchPage (Show& s, const Levels& l, Library& lib) : show (s), library (lib), grid (s, l)
{
    auto label = [this] (Label& x, const char* t, float size = 12.0f, Colour c = ui::dim, bool bold = false) {
        x.setText (u8 (t), dontSendNotification);
        x.setFont (ui::font (size, bold));
        x.setColour (Label::textColourId, c);
        addAndMakeVisible (x);
    };
    label (hLib, "BIBLIOTECA DE LUMINARIAS", 11.5f, ui::dim, true);
    label (hAdd, "AÑADIR", 11.5f, ui::dim, true);
    label (hSel, "LUMINARIA SELECCIONADA", 11.5f, ui::dim, true);
    label (legend, "Arrastrá una luminaria para cambiar su dirección. Tocá un canal libre para añadir ahí.", 12.5f);
    label (lMode, "Modo");
    label (lName, "Nombre");
    label (lCount, "Cantidad");
    label (lU, "Universo");
    label (lA, u8 ("Dirección").toRawUTF8());
    label (lOrder, "Orden (D R G B W X)");
    label (lNames, "Nombres (opcional)");
    customNames.setTextToShowWhenEmpty (u8 ("Dimmer, Rojo, Verde, Azul, Estrobo…"), ui::dim);
    customNames.onTextChange = [this] { entryChanged(); };
    bSaveCustom.onClick = [this] { saveCustom(); };
    addAndMakeVisible (bCreate);
    addAndMakeVisible (bEdit);
    bCreate.setColour (TextButton::textColourOffId, ui::lime);
    auto saved = [this] (LibraryEntry e) {
        library.addUser (e, editMaker, editModel);
        editMaker = {}; editModel = {};
        if (onLibraryChanged) onLibraryChanged();
        focusEntry (e.model);
    };
    bCreate.onClick = [this, saved] { editMaker = {}; editModel = {}; openCustomFixtureEditor (nullptr, saved); };
    bEdit.onClick = [this, saved] {
        auto* e = entry();
        if (e == nullptr || ! e->user) return;
        editMaker = e->maker; editModel = e->model;
        openCustomFixtureEditor (e, saved);
    };
    setWantsKeyboardFocus (true);
    label (lSelName, "Nombre");
    label (lSelU, "Universo");
    label (lSelA, u8 ("Dirección").toRawUTF8());
    label (libInfo, "", 11.0f);
    libInfo.setText (String ((int) library.all().size()) + u8 (" perfiles · ") + String (library.makers())
                     + u8 (" marcas · biblioteca abierta de QLC+"), dontSendNotification);

    for (auto* c : std::initializer_list<Component*> { &grid, &list, &search, &preview, &customOrder, &customNames, &bSaveCustom, &name, &count, &address, &selName, &selAddress,
                                                        &channels, &modeBox, &addUniverse, &universe, &selUniverse, &bAdd, &bApply, &bRemove })
        addAndMakeVisible (c);
    list.setModel (this);
    list.setRowHeight (34);
    list.setColour (ListBox::backgroundColourId, Colour (0xff17191e));
    search.setTextToShowWhenEmpty (u8 ("Buscar marca o modelo (ej. par rgbw, chauvet, cob)…"), ui::dim);
    search.onTextChange = [this] { runSearch(); };
    for (auto* t : { &preview, &channels })
    {
        t->setMultiLine (true);
        t->setReadOnly (true);
        t->setScrollbarsShown (true);
        t->setFont (mono (12.5f));
        t->setColour (TextEditor::backgroundColourId, Colour (0xff17191e));
    }
    for (auto* t : { &customOrder, &customNames, &name, &count, &address, &selName, &selAddress }) { t->setJustification (Justification::centredLeft); t->setIndents (8, 0); }
    count.setInputRestrictions (3, "0123456789");
    address.setInputRestrictions (3, "0123456789");
    selAddress.setInputRestrictions (3, "0123456789");
    customOrder.setInputRestrictions (64, "DRGBWXdrgbwx");
    count.setText ("1");
    bAdd.setColour (TextButton::textColourOffId, ui::lime);
    bRemove.setColour (TextButton::buttonColourId, Colour (0xff4a2424));
    modeBox.onChange = [this] { entryChanged(); };
    customOrder.onTextChange = [this] { entryChanged(); };
    addUniverse.onChange = [this] { suggestAddress(); };
    universe.onChange = [this] { grid.universe = jmax (0, universe.getSelectedItemIndex()); addUniverse.setSelectedItemIndex (grid.universe); grid.repaint(); };
    bAdd.onClick = [this] { addFixtures(); };
    bApply.onClick = [this] { applySelection(); };
    selName.onReturnKey = selAddress.onReturnKey = [this] { applySelection(); };
    bRemove.onClick = [this] {
        if (selected < 0 || selected >= (int) show.rig.size()) return;
        show.sel = { selected };
        if (onDelete) onDelete();
    };
    grid.onSelect = [this] (int i) { show.sel = { i }; selected = i; showSelection(); grabKeyboardFocus(); if (onChanged) onChanged(); };
    grid.onEmpty = [this] (int c) {
        show.sel.clear(); selected = -1; showSelection();
        addUniverse.setSelectedItemIndex (grid.universe, dontSendNotification);
        address.setText (String (c + 1));
        if (onChanged) onChanged();
    };
    grid.onMove = [this] (int i, int a) {
        try { show.moveFixture (i, grid.universe, a); }
        catch (const Error& e) { return info ("Patch", e.text()); }
        showSelection();
        if (onChanged) onChanged();
    };
    runSearch();
    patchChanged();
}

const LibraryEntry* PatchPage::entry() const
{
    int r = list.getSelectedRow();
    return r >= 0 && r < (int) results.size() ? &library.all()[(size_t) results[(size_t) r]] : nullptr;
}

const Profile::Mode* PatchPage::mode() const
{
    auto* e = entry();
    int m = modeBox.getSelectedItemIndex();
    return e != nullptr && m >= 0 && m < (int) e->modes.size() ? &e->modes[(size_t) m] : nullptr;
}

void PatchPage::runSearch()
{
    results = library.search (search.getText());
    list.updateContent();
    list.repaint();
    list.deselectAllRows();
    if (! results.empty()) list.selectRow (0);
    selectedRowsChanged (list.getSelectedRow());
}

void PatchPage::paintListBoxItem (int row, Graphics& g, int w, int h, bool selectedRow)
{
    if (row < 0 || row >= (int) results.size()) return;
    auto& e = library.all()[(size_t) results[(size_t) row]];
    if (selectedRow) { g.setColour (Colour (0xff2f3a22)); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 5); }
    g.setColour (selectedRow ? ui::lime : ui::text);
    g.setFont (ui::font (13, true));
    g.drawText (e.model, 10, 2, w - 14, h / 2, Justification::bottomLeft, true);
    g.setColour (ui::dim);
    g.setFont (ui::font (11));
    if (e.user) { g.setColour (ui::lime.withAlpha (0.8f)); g.fillEllipse ((float) w - 14, (float) h / 2 - 3, 6, 6); g.setColour (ui::dim); }
    g.drawText (e.maker + (e.type.isNotEmpty() && ! e.generic ? u8 (" · ") + e.type : String()) + u8 (" · ") + String ((int) e.modes.size())
                    + (e.modes.size() == 1 ? " modo" : " modos"), 10, h / 2, w - 14, h / 2 - 2, Justification::topLeft, true);
}

void PatchPage::selectedRowsChanged (int)
{
    modeBox.clear (dontSendNotification);
    if (auto* e = entry())
    {
        for (int i = 0; i < (int) e->modes.size(); ++i) modeBox.addItem (e->modes[(size_t) i].name + u8 (" · ") + String (e->modes[(size_t) i].order.length()) + " ch", i + 1);
        modeBox.setSelectedItemIndex (0, dontSendNotification);
        name.setText (e->generic ? (e->model.startsWith ("Dimmer") ? String ("Dimmer") : e->model.upToFirstOccurrenceOf (" (", false, false)) : e->model);
    }
    entryChanged();
}

void PatchPage::entryChanged()
{
    auto* e = entry();
    bEdit.setEnabled (e != nullptr && e->user);
    auto* m = mode();
    bool custom = e != nullptr && e->generic && e->model.startsWith ("Personalizado");
    bool wasCustom = customOrder.isVisible();
    for (auto* c : std::initializer_list<Component*> { &customOrder, &lOrder, &customNames, &lNames, &bSaveCustom }) c->setVisible (custom);
    if (wasCustom != custom) resized();
    auto names = customLabels();
    String text;
    if (m != nullptr)
    {
        auto order = custom ? customOrder.getText().toUpperCase() : m->order;
        for (int k = 0; k < order.length(); ++k)
        {
            auto label = custom ? names[k] : m->channels[k];
            int def = custom || k >= (int) m->defaults.size() ? 0 : m->defaults[(size_t) k];
            text << String (k + 1).paddedLeft (' ', 3) << "  " << String::charToString (order[k]) << "  " << label
                 << (def ? u8 ("  (reposo ") + String (def) + ")" : String()) << "\n";
        }
        text << u8 ("\nD intensidad · R G B W color · X manual (estrobo, movimiento, macros…)");
    }
    preview.setText (text, false);
    suggestAddress();
}

void PatchPage::suggestAddress()
{
    auto* e = entry();
    auto* m = mode();
    if (m == nullptr) return;
    bool custom = e->generic && e->model.startsWith ("Personalizado");
    int len = custom ? jmax (1, customOrder.getText().length()) : m->order.length();
    int n = jmax (1, count.getText().getIntValue());
    int a = show.nextFree (jmax (0, addUniverse.getSelectedItemIndex()), len * n);
    address.setText (a > 0 ? String (a) : String());
}

void PatchPage::addFixtures()
{
    auto* e = entry();
    auto* m = mode();
    if (e == nullptr || m == nullptr) return info ("Patch", u8 ("Elegí una luminaria de la biblioteca."));
    bool custom = e->generic && e->model.startsWith ("Personalizado");
    auto order = custom ? customOrder.getText().toUpperCase() : m->order;
    if (order.isEmpty()) return info ("Patch", u8 ("Escribí el orden de canales, por ejemplo DRGBWX."));
    int n = count.getText().getIntValue(), a = address.getText().getIntValue(), u = jmax (0, addUniverse.getSelectedItemIndex());
    if (n < 1 || n > 128 || a < 1 || a > 512) return info ("Patch", u8 ("Revisá cantidad (1–128) y dirección (1–512)."));
    StringArray labels;
    std::vector<int> defaults;
    if (! custom) { labels = m->channels; defaults = m->defaults; }
    else labels = customLabels();
    try { show.add (name.getText().trim().isNotEmpty() ? name.getText().trim() : e->model, order, u, a, n, labels, defaults); }
    catch (const Error& err) { return info ("Patch", err.text() + u8 ("\nProbá otra dirección o tocá un canal libre en la grilla.")); }
    universe.setSelectedItemIndex (u);
    selected = show.sel.empty() ? -1 : *show.sel.begin();
    patchChanged();
    if (onChanged) onChanged();
}

StringArray PatchPage::customLabels() const
{
    auto order = customOrder.getText().toUpperCase();
    auto names = StringArray::fromTokens (customNames.getText(), ",", "");
    StringArray out;
    for (int k = 0; k < order.length(); ++k)
        out.add (k < names.size() && names[k].trim().isNotEmpty() ? names[k].trim() : "Canal " + String (k + 1));
    return out;
}

void PatchPage::saveCustom()
{
    auto order = customOrder.getText().toUpperCase();
    if (order.isEmpty()) return info ("Mis luminarias", u8 ("Escribí primero el orden de canales, por ejemplo DRGBWXX."));
    form ("Guardar en Mis luminarias", u8 ("Queda guardada en esta PC y aparece en la biblioteca para usarla las veces que quieras."),
          { { "maker", "Marca", "", {} }, { "model", "Modelo", name.getText().trim(), {} } }, { "Guardar", "Cancelar" },
          [this, order] (int r, const Values& v) {
              if (r != 1 || v.at ("model").isEmpty()) return;
              LibraryEntry e;
              e.maker = v.at ("maker").isNotEmpty() ? v.at ("maker") : u8 ("Mis luminarias");
              e.model = v.at ("model");
              e.type = u8 ("Personalizada");
              Profile::Mode m;
              m.name = String (order.length()) + " canales";
              m.order = order;
              m.channels = customLabels();
              m.defaults.assign ((size_t) order.length(), 0);
              e.modes.push_back (m);
              library.addUser (e);
              if (onLibraryChanged) onLibraryChanged();
              focusEntry (e.model);
          });
}

void PatchPage::focusEntry (const String& text)
{
    search.setText (text, false);
    runSearch();
    libInfo.setText (String ((int) library.all().size()) + u8 (" perfiles · ") + String (library.userCount()) + u8 (" mías · biblioteca abierta de QLC+"), dontSendNotification);
}

bool PatchPage::keyPressed (const KeyPress& k)
{
    if ((k == KeyPress::deleteKey || k == KeyPress::backspaceKey) && ! show.sel.empty())
    {
        if (onDelete) onDelete();
        return true;
    }
    return false;
}

void PatchPage::showSelection()
{
    bool one = selected >= 0 && selected < (int) show.rig.size();
    for (auto* c : std::initializer_list<Component*> { &selName, &selUniverse, &selAddress, &bApply, &bRemove, &channels }) c->setEnabled (one);
    if (! one)
    {
        selName.clear(); selAddress.clear();
        channels.setText (show.sel.size() > 1 ? String ((int) show.sel.size()) + u8 (" luces seleccionadas en el Escenario.\nTocá una en la grilla para ver su detalle.")
                                              : u8 ("Tocá una luminaria en la grilla para ver y cambiar su nombre, universo y dirección."), false);
        grid.repaint();
        return;
    }
    auto& f = show.rig[(size_t) selected];
    if (! selName.hasKeyboardFocus (false)) selName.setText (f.name, false);
    if (! selAddress.hasKeyboardFocus (false)) selAddress.setText (String (f.a), false);
    selUniverse.setSelectedItemIndex (f.u, dontSendNotification);
    String t;
    for (int k = 0; k < f.ch.length(); ++k)
        t << String (f.a + k).paddedLeft ('0', 3) << "  " << String::charToString (f.ch[k]) << "  " << f.label (k)
          << (f.def (k) ? u8 ("  (reposo ") + String (f.def (k)) + ")" : String()) << "\n";
    t << u8 ("\nOcupa ") << f.ch.length() << u8 (" canales: ") << f.a << u8 ("–") << f.a + f.ch.length() - 1 << " del universo " << f.u + 1;
    channels.setText (t, false);
    if (f.u != grid.universe) { universe.setSelectedItemIndex (f.u); }
    grid.repaint();
}

void PatchPage::applySelection()
{
    if (selected < 0 || selected >= (int) show.rig.size()) return;
    int a = selAddress.getText().getIntValue(), u = jmax (0, selUniverse.getSelectedItemIndex());
    try
    {
        show.renameFixture (selected, selName.getText());
        if (a != show.rig[(size_t) selected].a || u != show.rig[(size_t) selected].u) show.moveFixture (selected, u, a);
    }
    catch (const Error& e) { info ("Patch", e.text()); }
    showSelection();
    if (onChanged) onChanged();
}

void PatchPage::patchChanged()
{
    lastRig = show.rig.size();
    if (selected >= (int) show.rig.size()) selected = -1;
    if (selected < 0 && show.sel.size() == 1) selected = *show.sel.begin();
    showSelection();
    suggestAddress();
    grid.repaint();
}

void PatchPage::refresh (int count)
{
    StringArray names;
    for (int u = 0; u < jmax (count, 16); ++u)
    {
        int n = 0;
        for (auto& f : show.rig) if (f.u == u) ++n;
        names.add ("Universo " + String (u + 1) + (n ? u8 (" · ") + String (n) + " luces" : String()));
    }
    if (names.size() != universes)
    {
        universes = names.size();
        for (auto* c : { &universe, &addUniverse, &selUniverse })
        {
            int keep = jmax (0, c->getSelectedItemIndex());
            c->clear (dontSendNotification);
            for (int i = 0; i < names.size(); ++i) c->addItem (c == &universe ? names[i] : "Universo " + String (i + 1), i + 1);
            c->setSelectedItemIndex (keep, dontSendNotification);
        }
    }
    else
        for (int i = 0; i < names.size(); ++i) universe.changeItemText (i + 1, names[i]);
    if (show.rig.size() != lastRig) patchChanged();
    if (show.sel.size() == 1 && *show.sel.begin() != selected) { selected = *show.sel.begin(); showSelection(); }
    grid.repaint();
}

void PatchPage::paint (Graphics& g)
{
    g.fillAll (ui::bg);
    g.setColour (ui::panel);
    g.fillRect (hLib.getBounds().getUnion (bAdd.getBounds()).expanded (10, 8));
    g.fillRect (hSel.getBounds().getUnion (bRemove.getBounds()).expanded (10, 8));
}

void PatchPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    int side = getWidth() < 1300 ? 280 : 320;
    auto left = r.removeFromLeft (side);
    r.removeFromLeft (20);
    auto right = r.removeFromRight (side - 30);
    r.removeFromRight (20);

    hLib.setBounds (left.removeFromTop (20));
    search.setBounds (left.removeFromTop (32));
    left.removeFromTop (6);
    libInfo.setBounds (left.removeFromBottom (16));
    bAdd.setBounds (left.removeFromBottom (36));
    left.removeFromBottom (8);
    auto row = [&left] (Label& l, Component& c, int h = 30) {
        auto x = left.removeFromBottom (h);
        l.setBounds (x.removeFromLeft (92));
        c.setBounds (x);
        left.removeFromBottom (5);
    };
    row (lA, address);
    row (lU, addUniverse);
    row (lCount, count);
    row (lName, name);
    if (customOrder.isVisible()) { auto x = left.removeFromBottom (30); bSaveCustom.setBounds (x); left.removeFromBottom (5); row (lNames, customNames); row (lOrder, customOrder); }
    row (lMode, modeBox);
    hAdd.setBounds (left.removeFromBottom (18));
    left.removeFromBottom (4);
    auto prevArea = left.removeFromBottom (jmin (170, left.getHeight() / 3));
    preview.setBounds (prevArea);
    left.removeFromBottom (6);
    auto actions = left.removeFromBottom (32);
    bEdit.setBounds (actions.removeFromRight (90));
    actions.removeFromRight (6);
    bCreate.setBounds (actions);
    left.removeFromBottom (6);
    list.setBounds (left);

    auto top = r.removeFromTop (32);
    universe.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (14);
    legend.setBounds (top);
    r.removeFromTop (8);
    grid.setBounds (r);

    hSel.setBounds (right.removeFromTop (20));
    auto srow = [&right] (Label& l, Component& c) {
        auto x = right.removeFromTop (30);
        l.setBounds (x.removeFromLeft (80));
        c.setBounds (x);
        right.removeFromTop (6);
    };
    srow (lSelName, selName);
    srow (lSelU, selUniverse);
    srow (lSelA, selAddress);
    bApply.setBounds (right.removeFromTop (32));
    right.removeFromTop (10);
    bRemove.setBounds (right.removeFromBottom (32));
    right.removeFromBottom (8);
    channels.setBounds (right);
}
}
