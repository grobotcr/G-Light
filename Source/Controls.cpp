#include "Controls.h"

namespace gl
{
using namespace juce;
static String u8 (const char* s) { return String::fromUTF8 (s); }

static const char* letters[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* solfeo[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };

String ControlWindow::noteName (int n)
{
    if (n < 0 || n > 127) return {};
    int oct = n / 12 - 2;   // convención C3 = 60 (Yamaha, Ableton, FL)
    return String (letters[n % 12]) + String (oct) + " / " + solfeo[n % 12] + String (oct);
}

int ControlWindow::parseNote (const String& text)
{
    auto t = text.trim().replace (" ", "");
    if (t.isEmpty()) return -1;
    if (t.containsOnly ("0123456789")) { int v = t.getIntValue(); return v >= 0 && v <= 127 ? v : -1; }
    // Nombre: letra o solfeo, alteración y octava
    int semi = -1, len = 0;
    static const std::pair<const char*, int> names[] = { { "sol", 7 }, { "do", 0 }, { "re", 2 }, { "mi", 4 }, { "fa", 5 }, { "la", 9 }, { "si", 11 },
                                                         { "c", 0 }, { "d", 2 }, { "e", 4 }, { "f", 5 }, { "g", 7 }, { "a", 9 }, { "b", 11 } };
    auto low = t.toLowerCase();
    for (auto& [n, v] : names) if (low.startsWith (n)) { semi = v; len = (int) strlen (n); break; }
    if (semi < 0) return -1;
    auto rest = t.substring (len);
    if (rest.startsWith ("#") || rest.startsWith (String::fromUTF8 ("♯"))) { ++semi; rest = rest.substring (rest.startsWith ("#") ? 1 : 1); }
    else if (rest.startsWithIgnoreCase ("b") || rest.startsWith (String::fromUTF8 ("♭"))) { --semi; rest = rest.substring (1); }
    if (rest.isEmpty() || ! rest.trimCharactersAtStart ("-").containsOnly ("0123456789")) return -1;
    int n = (rest.getIntValue() + 2) * 12 + semi;
    return n >= 0 && n <= 127 ? n : -1;
}

String ControlWindow::pretty (const String& id)
{
    auto ch = id.fromFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("N") && id.contains ("/"))
        return u8 ("Nota ") + ch + " (" + noteName (ch.getIntValue()) + u8 (") · canal ") + id.substring (1).upToFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("CC")) return "CC " + ch + u8 (" · canal ") + id.substring (2).upToFirstOccurrenceOf ("/", false, false);
    if (id.startsWith ("PC")) return "Programa " + ch + u8 (" · canal ") + id.substring (2).upToFirstOccurrenceOf ("/", false, false);
    return id;
}

class ControlRow : public Component
{
public:
    explicit ControlRow (ControlWindow& w) : win (w)
    {
        for (auto* b : { &assign, &choose, &clear }) addAndMakeVisible (b);
        assign.onClick = [this] { if (! entry.header) win.startWaiting (entry.target); };
        choose.onClick = [this] { if (! entry.header) win.chooseManual (entry.target); };
        assign.setTooltip (u8 ("Tocá la nota, el botón o la perilla en tu controlador y se asigna sola"));
        choose.setTooltip (u8 ("Escribí vos la nota, el CC, el canal, la tecla o la dirección OSC"));
        clear.onClick = [this] { if (! entry.header) win.remove (entry.target); };
    }
    void set (const ControlWindow::Entry& e)
    {
        entry = e;
        assign.setVisible (! e.header);
        choose.setVisible (! e.header);
        bool waiting = ! e.header && win.waiting && *win.waiting == e.target;
        ids = e.header ? StringArray() : win.idsFor (e.target);
        clear.setVisible (! e.header && ! ids.isEmpty());
        assign.setButtonText (waiting ? u8 ("Esperando…") : String ("Detectar"));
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
        t.removeFromRight (330);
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
        choose.setBounds (r.removeFromRight (100));
        r.removeFromRight (6);
        assign.setBounds (r.removeFromRight (120));
    }
private:
    ControlWindow& win;
    ControlWindow::Entry entry;
    StringArray ids;
    bool waiting = false;
    TextButton assign { "Detectar" }, choose { String::fromUTF8 ("Elegir…") }, clear { "Quitar" };
};

ControlWindow::ControlWindow (Show& s, MidiMapper& m, std::vector<Entry> entries, std::function<String()> sig)
    : show (s), mapper (m), all (std::move (entries)), lastSignal (std::move (sig))
{
    title.setText (u8 ("MIDI, teclas y OSC"), dontSendNotification);
    title.setFont (ui::font (18, true));
    help.setText (u8 ("Dos formas de asignar: «Detectar» espera a que toques la nota o el control (o una tecla, o un mensaje OSC); "
                      "«Elegir…» te deja escribir vos el tipo, el canal y la nota (por ejemplo 60, C3 o Do3) o el número de CC. "
                      "Una fila puede tener varias asignaciones. Master y los faders de grupo necesitan un CC. La lista crece sola con tus escenas, efectos, grupos y shows."),
                  dontSendNotification);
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
    setSize (980, 660);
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

String ControlWindow::nameOf (const Target& t) const
{
    for (auto& e : all) if (! e.header && e.target == t) return e.text;
    return {};
}

void ControlWindow::chooseManual (const Target& t)
{
    waiting.reset(); mapper.learn.reset();
    bool fader = MidiMapper::continuous (t.action);
    StringArray types { "Nota", "CC (perilla, fader o pedal)", "Program Change", "Tecla del teclado", "OSC" };
    StringArray channels;
    for (int c = 1; c <= 16; ++c) channels.add (String (c));
    // Propuesta: lo que ya tiene asignado, o la siguiente nota libre en canal 1
    String type = fader ? types[1] : types[0], ch = "1", value;
    auto ids = idsFor (t);
    if (! ids.isEmpty())
    {
        auto id = ids[0];
        if (id.startsWith ("Tecla ")) { type = types[3]; value = id.substring (6); }
        else if (id.startsWith ("OSC ")) { type = types[4]; value = id.substring (4); }
        else
        {
            type = id.startsWith ("CC") ? types[1] : id.startsWith ("PC") ? types[2] : types[0];
            ch = id.trimCharactersAtStart ("NCP").upToFirstOccurrenceOf ("/", false, false);
            value = id.fromFirstOccurrenceOf ("/", false, false);
        }
    }
    else
    {
        int n = 36;
        while (n < 127 && show.bindings.count ("N1/" + String (n))) ++n;
        value = fader ? "1" : String (n);
    }
    auto self = Component::SafePointer<ControlWindow> (this);
    form (u8 ("Elegir asignación"), u8 ("Para: ") + nameOf (t) + "\n\n"
              + u8 ("Nota: escribí el número (0–127) o el nombre, por ejemplo 60, C3, Do3 o F#2 (C3 = 60).\n"
                    "CC y Program Change: el número (0–127). Tecla: por ejemplo F1, Q o 5. OSC: por ejemplo /escena/1.")
              + (fader ? u8 ("\nEste destino es un fader: usá CC u OSC.") : String()),
          { { "type", "Tipo", type, types }, { "ch", "Canal MIDI", ch, channels }, { "value", u8 ("Nota, número, tecla o dirección"), value, {} } },
          { "Asignar", "Cancelar" },
          [self, t, types, fader] (int r, const Values& v) {
              if (r != 1 || self == nullptr) return;
              auto type = v.at ("type");
              auto val = v.at ("value").trim();
              String id;
              int kind = types.indexOf (type);
              if (fader && kind != 1 && kind != 4) return info (u8 ("Elegir asignación"), u8 ("Master y los faders de grupo necesitan un CC (o una dirección OSC)."));
              if (kind == 0)
              {
                  int n = parseNote (val);
                  if (n < 0) return info (u8 ("Elegir asignación"), u8 ("No entendí la nota «") + val + u8 ("». Probá con 60, C3 o Do3."));
                  id = "N" + v.at ("ch") + "/" + String (n);
              }
              else if (kind == 1 || kind == 2)
              {
                  if (! val.containsOnly ("0123456789") || val.isEmpty() || val.getIntValue() > 127)
                      return info (u8 ("Elegir asignación"), u8 ("El número tiene que ir de 0 a 127."));
                  id = String (kind == 1 ? "CC" : "PC") + v.at ("ch") + "/" + String (val.getIntValue());
              }
              else if (kind == 3)
              {
                  if (val.isEmpty()) return;
                  auto key = KeyPress::createFromDescription (val);
                  id = "Tecla " + (key.isValid() ? key.getTextDescription() : val);
              }
              else
              {
                  if (val.isEmpty()) return;
                  id = "OSC " + (val.startsWith ("/") ? val : "/" + val);
              }
              auto& s = *self;
              String previous;
              if (auto it = s.show.bindings.find (id); it != s.show.bindings.end() && ! (it->second == t)) previous = s.nameOf (it->second);
              s.show.bindings[id] = t;
              s.mapper.held.clear();
              s.list.updateContent(); s.list.repaint();
              if (s.onChanged) s.onChanged();
              if (previous.isNotEmpty())
                  info (u8 ("Elegir asignación"), pretty (id) + u8 (" estaba en «") + previous + u8 ("»; ahora es de «") + s.nameOf (t) + u8 ("»."));
          });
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
