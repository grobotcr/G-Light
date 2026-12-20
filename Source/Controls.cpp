#include "Controls.h"

namespace gl
{
using namespace juce;
static String u8 (const char* s) { return String::fromUTF8 (s); }

String ControlWindow::pretty (const String& id)
{
    auto ch = id.fromFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("N") && id.contains ("/")) return u8 ("Nota ") + ch + u8 (" · canal ") + id.substring (1).upToFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("CC")) return "CC " + ch + u8 (" · canal ") + id.substring (2).upToFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("PC")) return "Programa " + ch + u8 (" · canal ") + id.substring (2).upToFirstOccurrenceOf ("/", false, false);
    return id;
}

class ControlRow : public Component
{
public:
    explicit ControlRow (ControlWindow& w) : win (w)
    {
        for (auto* b : { &assign, &clear }) addAndMakeVisible (b);
        assign.onClick = [this] { if (! entry.header) win.startWaiting (entry.target); };
        clear.onClick = [this] { if (! entry.header) win.remove (entry.target); };
    }
    void set (const ControlWindow::Entry& e)
    {
        entry = e;
        assign.setVisible (! e.header);
        bool waiting = ! e.header && win.waiting && *win.waiting == e.target;
        ids = e.header ? StringArray() : win.idsFor (e.target);
        clear.setVisible (! e.header && ! ids.isEmpty());
        assign.setButtonText (waiting ? u8 ("Esperando…") : ids.isEmpty() ? String ("Asignar") : String ("Agregar"));
        assign.setColour (TextButton::buttonColourId, waiting ? ui::amber.darker (0.5f) : Colour (0xff2a2d33));
        this->waiting = waiting;
        repaint();
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds();
        if (entry.header)
        {
            g.setColour (ui::dim);
            g.setFont (ui::font (11, true));
            g.drawText (entry.text, r.withTrimmedLeft (6).withTrimmedTop (10), Justification::centredLeft);
            return;
        }
        g.setColour (waiting ? ui::amber.withAlpha (0.12f) : Colour (0xff1b1d22));
        g.fillRoundedRectangle (r.toFloat().reduced (0, 2), 6);
        auto t = r.reduced (12, 0);
        t.removeFromRight (230);
        g.setColour (ui::text);
        g.setFont (ui::font (13));
        g.drawText (entry.text, t.removeFromLeft (t.getWidth() * 45 / 100), Justification::centredLeft, true);
        StringArray nice;
        for (auto& id : ids) nice.add (ControlWindow::pretty (id));
        g.setColour (waiting ? ui::amber : ids.isEmpty() ? ui::dim.withAlpha (0.6f) : ui::lime);
        g.setFont (ui::font (12.5f, ! ids.isEmpty()));
        g.drawText (waiting ? u8 ("Tocá una nota, mové un control, apretá una tecla o mandá OSC…")
                            : ids.isEmpty() ? u8 ("— sin asignar —") : nice.joinIntoString ("   ·   "),
                    t, Justification::centredLeft, true);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 7);
        clear.setBounds (r.removeFromRight (80));
        r.removeFromRight (6);
        assign.setBounds (r.removeFromRight (120));
    }
private:
    ControlWindow& win;
    ControlWindow::Entry entry;
    StringArray ids;
    bool waiting = false;
    TextButton assign { "Asignar" }, clear { "Quitar" };
};

ControlWindow::ControlWindow (Show& s, MidiMapper& m, std::vector<Entry> entries, std::function<String()> sig)
    : show (s), mapper (m), all (std::move (entries)), lastSignal (std::move (sig))
{
    title.setText (u8 ("MIDI, teclas y OSC"), dontSendNotification);
    title.setFont (ui::font (18, true));
    help.setText (u8 ("Tocá «Asignar» en una fila y después tocá la nota o el botón del controlador, apretá una tecla o mandá un mensaje OSC. "
                      "Una fila puede tener varias asignaciones. Los faders (Master y grupos) necesitan un control CC (perilla o fader). "
                      "La lista crece sola cuando agregás escenas, efectos, grupos o shows."), dontSendNotification);
    help.setFont (ui::font (12.5f));
    help.setColour (Label::textColourId, ui::dim);
    help.setJustificationType (Justification::topLeft);
    signal.setFont (ui::font (12, true));
    signal.setColour (Label::textColourId, ui::lime);
    search.setTextToShowWhenEmpty (u8 ("Buscar…"), ui::dim);
    search.onTextChange = [this] { filter(); };
    list.setModel (this);
    list.setRowHeight (44);
    list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    bClear.onClick = [this] {
        confirm (u8 ("Borrar asignaciones"), u8 ("¿Borrar todas las asignaciones de MIDI, teclas y OSC?"), "Borrar", [this] {
            show.bindings.clear(); mapper.held.clear(); list.updateContent(); list.repaint(); if (onChanged) onChanged();
        });
    };
    bClose.onClick = [this] {
        mapper.learn.reset();
        if (auto* dw = findParentComponentOfClass<DialogWindow>()) dw->exitModalState (0);
    };
    for (auto* c : std::initializer_list<Component*> { &title, &help, &signal, &search, &list, &bClear, &bClose }) addAndMakeVisible (c);
    setWantsKeyboardFocus (true);
    filter();
    setSize (820, 640);
    startTimer (120);
}

ControlWindow::~ControlWindow() { mapper.learn.reset(); }

void ControlWindow::filter()
{
    auto q = search.getText().trim();
    shown.clear();
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (all[i].header)
        {
            // el título se muestra si alguna fila de su sección coincide
            for (size_t k = i + 1; k < all.size() && ! all[k].header; ++k)
                if (q.isEmpty() || all[k].text.containsIgnoreCase (q)) { shown.push_back (all[i]); break; }
            continue;
        }
        if (q.isEmpty() || all[i].text.containsIgnoreCase (q)) shown.push_back (all[i]);
    }
    list.updateContent();
    list.repaint();
}

StringArray ControlWindow::idsFor (const Target& t) const
{
    StringArray out;
    for (auto& [k, v] : show.bindings) if (v == t) out.add (k);
    return out;
}

void ControlWindow::remove (const Target& t)
{
    for (auto it = show.bindings.begin(); it != show.bindings.end();)
        it = it->second == t ? show.bindings.erase (it) : std::next (it);
    mapper.held.clear();
    list.updateContent(); list.repaint();
    if (onChanged) onChanged();
}

void ControlWindow::startWaiting (const Target& t)
{
    waiting = t;
    mapper.learn = t;
    grabKeyboardFocus();
    for (int i = 0; i < (int) shown.size(); ++i)
        if (! shown[(size_t) i].header && shown[(size_t) i].target == t) list.scrollToEnsureRowIsOnscreen (i);
    list.updateContent(); list.repaint();
}

void ControlWindow::timerCallback()
{
    if (lastSignal) signal.setText (u8 ("Última señal: ") + lastSignal(), dontSendNotification);
    if (waiting && ! mapper.learn)
    {
        waiting.reset();
        list.updateContent(); list.repaint();
        if (onChanged) onChanged();
    }
}

bool ControlWindow::keyPressed (const KeyPress& k)
{
    if (! waiting) return false;
    if (k == KeyPress::escapeKey) { waiting.reset(); mapper.learn.reset(); list.updateContent(); list.repaint(); return true; }
    if (MidiMapper::continuous (waiting->action)) return true;
    show.bindings["Tecla " + k.getTextDescription()] = *waiting;
    waiting.reset(); mapper.learn.reset();
    list.updateContent(); list.repaint();
    if (onChanged) onChanged();
    return true;
}

Component* ControlWindow::refreshComponentForRow (int row, bool, Component* existing)
{
    auto* r = dynamic_cast<ControlRow*> (existing);
    if (row < 0 || row >= (int) shown.size()) { delete existing; return nullptr; }
    if (r == nullptr) { delete existing; r = new ControlRow (*this); }
    r->set (shown[(size_t) row]);
    return r;
}

void ControlWindow::paint (Graphics& g) { g.fillAll (ui::panel); }

void ControlWindow::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    auto top = r.removeFromTop (30);
    search.setBounds (top.removeFromRight (220));
    title.setBounds (top);
    help.setBounds (r.removeFromTop (52));
    signal.setBounds (r.removeFromTop (22));
    auto bottom = r.removeFromBottom (36);
    bClose.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (8);
    bClear.setBounds (bottom.removeFromRight (140));
    r.removeFromBottom (8);
    list.setBounds (r);
}
}
