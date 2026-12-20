#include "Library.h"

namespace gl
{
using juce::String;

static LibraryEntry generic (const char* title, const char* order, juce::StringArray labels)
{
    LibraryEntry e;
    e.generic = true;
    e.maker = String::fromUTF8 ("Genérico");
    e.model = String::fromUTF8 (title);
    e.type = String::fromUTF8 ("Genérico");
    Profile::Mode m;
    m.name = String::fromUTF8 ("Estándar");
    m.order = order;
    m.channels = labels;
    m.defaults.assign ((size_t) labels.size(), 0);
    e.modes.push_back (m);
    return e;
}

void Library::load (const void* data, size_t size)
{
    entries.clear();
    entries.push_back (generic ("Dimmer (1 canal)", "D", { "Dimmer" }));
    entries.push_back (generic ("PAR RGB (3 canales)", "RGB", { "Rojo", "Verde", "Azul" }));
    entries.push_back (generic ("PAR RGBW (4 canales)", "RGBW", { "Rojo", "Verde", "Azul", "Blanco" }));
    entries.push_back (generic ("PAR DRGB (4 canales)", "DRGB", { "Dimmer", "Rojo", "Verde", "Azul" }));
    entries.push_back (generic ("PAR DRGBW (5 canales)", "DRGBW", { "Dimmer", "Rojo", "Verde", "Azul", "Blanco" }));
    entries.push_back (generic ("PAR DRGBW + estrobo, modo y velocidad (8 canales)", "DRGBWXXX", { "Dimmer", "Rojo", "Verde", "Azul", "Blanco", "Estrobo", "Modo", "Velocidad" }));
    entries.push_back (generic ("COB blanco (6 canales)", "DXXXXX", { "Dimmer", "Aux 2", "Aux 3", "Aux 4", "Aux 5", "Aux 6" }));
    generics = (int) entries.size();
    users = 0;
    if (data == nullptr || size == 0) return;

    juce::MemoryInputStream raw (data, size, false);
    juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
    auto json = juce::JSON::parse (gz.readEntireStreamAsString());
    auto* list = json["fixtures"].getArray();
    if (list == nullptr) return;
    entries.reserve (entries.size() + (size_t) list->size());
    for (auto& f : *list)
    {
        auto* a = f.getArray();
        if (a == nullptr || a->size() < 4) continue;
        LibraryEntry e;
        e.maker = (*a)[0].toString(); e.model = (*a)[1].toString(); e.type = (*a)[2].toString();
        if (auto* modes = (*a)[3].getArray())
            for (auto& mv : *modes)
            {
                auto* m = mv.getArray();
                if (m == nullptr || m->size() < 4) continue;
                Profile::Mode mode;
                mode.name = (*m)[0].toString();
                mode.order = (*m)[1].toString();
                if (auto* names = (*m)[2].getArray()) for (auto& n : *names) mode.channels.add (n.toString());
                if (auto* defs = (*m)[3].getArray()) for (auto& d : *defs) mode.defaults.push_back ((int) d);
                mode.defaults.resize ((size_t) mode.order.length(), 0);
                mode.order = refineLetters (mode.order, mode.channels);
                if (mode.order.length() > 0 && mode.order.length() == mode.channels.size()) e.modes.push_back (mode);
            }
        if (! e.modes.empty()) entries.push_back (std::move (e));
    }
}

std::vector<int> Library::search (const String& text, int limit) const
{
    std::vector<int> out;
    auto words = juce::StringArray::fromTokens (text.toLowerCase(), " ", "");
    words.removeEmptyStrings();
    for (int i = 0; i < (int) entries.size() && (int) out.size() < limit; ++i)
    {
        auto hay = (entries[(size_t) i].maker + " " + entries[(size_t) i].model + " " + entries[(size_t) i].type).toLowerCase();
        bool ok = true;
        for (auto& w : words) ok = ok && hay.contains (w);
        if (ok) out.push_back (i);
    }
    return out;
}

void Library::addUser (LibraryEntry e, const String& replaceMaker, const String& replaceModel)
{
    e.generic = false;
    e.user = true;
    for (int i = generics; i < generics + users; ++i)
    {
        auto& x = entries[(size_t) i];
        if ((x.maker == e.maker && x.model == e.model) || (replaceModel.isNotEmpty() && x.maker == replaceMaker && x.model == replaceModel))
        { x = e; return; }
    }
    entries.insert (entries.begin() + generics + users, e);
    ++users;
}

juce::var Library::userToVar() const
{
    juce::Array<juce::var> out;
    for (int i = generics; i < generics + users; ++i)
    {
        auto& e = entries[(size_t) i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("maker", e.maker); o->setProperty ("model", e.model); o->setProperty ("type", e.type);
        juce::Array<juce::var> modes;
        for (auto& m : e.modes)
        {
            auto* x = new juce::DynamicObject();
            x->setProperty ("name", m.name); x->setProperty ("order", m.order);
            juce::Array<juce::var> ch, def;
            for (auto& c : m.channels) ch.add (c);
            for (auto d : m.defaults) def.add (d);
            x->setProperty ("channels", ch); x->setProperty ("defaults", def);
            modes.add (juce::var (x));
        }
        o->setProperty ("modes", modes);
        out.add (juce::var (o));
    }
    return out;
}

void Library::userFromVar (const juce::var& v)
{
    if (auto* list = v.getArray())
        for (auto& x : *list)
        {
            LibraryEntry e;
            e.maker = x["maker"].toString(); e.model = x["model"].toString(); e.type = x["type"].toString();
            if (auto* modes = x["modes"].getArray())
                for (auto& mv : *modes)
                {
                    Profile::Mode m;
                    m.name = mv["name"].toString(); m.order = mv["order"].toString().toUpperCase();
                    if (auto* ch = mv["channels"].getArray()) for (auto& c : *ch) m.channels.add (c.toString());
                    if (auto* d = mv["defaults"].getArray()) for (auto& c : *d) m.defaults.push_back ((int) c);
                    m.defaults.resize ((size_t) m.order.length(), 0);
                    while (m.channels.size() < m.order.length()) m.channels.add ("Canal " + String (m.channels.size() + 1));
                    if (m.order.isNotEmpty() && m.order.containsOnly ("DRGBWXPT")) e.modes.push_back (m);
                }
            if (! e.modes.empty() && e.model.isNotEmpty()) addUser (e);
        }
}

int Library::makers() const
{
    std::set<String> m;
    for (auto& e : entries) if (! e.generic) m.insert (e.maker);
    return (int) m.size();
}
}
