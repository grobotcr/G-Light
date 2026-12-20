// Formatos abiertos de intercambio: GDTF (perfiles), MVR (patch completo) y USITT ASCII (escenas).
#include "Core.h"
#include <cmath>

namespace gl
{
using juce::String;

static String u8 (const char* s) { return String::fromUTF8 (s); }

static std::unique_ptr<juce::ZipFile> openZip (const juce::MemoryBlock& data)
{
    auto zip = std::make_unique<juce::ZipFile> (new juce::MemoryInputStream (data, false), true);
    if (zip->getNumEntries() == 0) throw Error (u8 ("El archivo no es un ZIP válido"));
    return zip;
}

static String readEntry (juce::ZipFile& zip, const String& name)
{
    int i = zip.getIndexOfFileName (name, true);
    if (i < 0)
        for (int k = 0; k < zip.getNumEntries(); ++k)   // también dentro de subcarpetas
            if (zip.getEntry (k)->filename.fromLastOccurrenceOf ("/", false, false).equalsIgnoreCase (name)) { i = k; break; }
    if (i < 0) return {};
    std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
    return in ? in->readEntireStreamAsString() : String();
}

static void descendants (juce::XmlElement* e, const String& tag, std::vector<juce::XmlElement*>& out)
{
    for (auto* c : e->getChildIterator())
    {
        if (c->hasTagName (tag)) out.push_back (c);
        descendants (c, tag, out);
    }
}

static String letterFor (const String& attr)
{
    auto a = attr.toLowerCase();
    if (a == "dimmer") return "D";
    if (a == "coloradd_r" || a == "colorrgb_red") return "R";
    if (a == "coloradd_g" || a == "colorrgb_green") return "G";
    if (a == "coloradd_b" || a == "colorrgb_blue") return "B";
    if (a == "coloradd_w" || a == "colorrgb_white") return "W";
    if (a == "pan") return "P";
    if (a == "tilt") return "T";
    return "X";
}

Profile parseGdtfXml (const String& xml)
{
    if (xml.containsIgnoreCase ("<!ENTITY")) throw Error ("Entidades XML no admitidas");
    auto root = juce::parseXML (xml);
    auto* type = root ? root->getChildByName ("FixtureType") : nullptr;
    if (type == nullptr) throw Error (u8 ("GDTF sin FixtureType"));
    Profile p;
    p.name = (type->getStringAttribute ("Manufacturer") + " " + type->getStringAttribute ("Name")).trim();
    auto* modes = type->getChildByName ("DMXModes");
    if (modes != nullptr)
        for (auto* m : modes->getChildWithTagNameIterator ("DMXMode"))
        {
            std::map<int, String> letters;
            std::map<int, String> names;
            int count = 0;
            if (auto* chans = m->getChildByName ("DMXChannels"))
                for (auto* c : chans->getChildWithTagNameIterator ("DMXChannel"))
                {
                    if (c->getIntAttribute ("DMXBreak", 1) != 1) continue;
                    auto offsets = juce::StringArray::fromTokens (c->getStringAttribute ("Offset"), ",", "");
                    offsets.removeEmptyStrings();
                    if (offsets.isEmpty() || offsets[0].equalsIgnoreCase ("None")) continue;
                    auto* logical = c->getChildByName ("LogicalChannel");
                    auto attr = logical ? logical->getStringAttribute ("Attribute") : String();
                    for (int k = 0; k < offsets.size(); ++k)
                    {
                        int off = offsets[k].trim().getIntValue();
                        if (off < 1 || off > 512) throw Error (u8 ("Canal GDTF fuera de rango"));
                        letters[off] = k == 0 ? letterFor (attr) : String ("X");
                        names[off] = attr + (k ? " fino" : "");
                        count = juce::jmax (count, off);
                    }
                }
            if (count == 0) continue;
            Profile::Mode mode;
            mode.name = m->getStringAttribute ("Name");
            for (int i = 1; i <= count; ++i)
            {
                mode.order << (letters.count (i) ? letters[i] : String ("X"));
                mode.channels.add (names.count (i) ? names[i] : String ("(libre)"));
            }
            p.modes.push_back (mode);
        }
    if (p.modes.empty()) throw Error (u8 ("GDTF sin modos DMX"));
    return p;
}

Profile parseGdtf (const juce::MemoryBlock& data)
{
    auto zip = openZip (data);
    auto xml = readEntry (*zip, "description.xml");
    if (xml.isEmpty()) throw Error (u8 ("GDTF sin description.xml"));
    return parseGdtfXml (xml);
}

Project fromMvr (const juce::MemoryBlock& data)
{
    auto zip = openZip (data);
    auto xml = readEntry (*zip, "GeneralSceneDescription.xml");
    if (xml.isEmpty()) throw Error (u8 ("MVR sin GeneralSceneDescription.xml"));
    if (xml.containsIgnoreCase ("<!ENTITY")) throw Error ("Entidades XML no admitidas");
    auto root = juce::parseXML (xml);
    if (root == nullptr) throw Error (u8 ("MVR inválido"));
    std::vector<juce::XmlElement*> fixtures;
    descendants (root.get(), "Fixture", fixtures);
    std::map<String, std::optional<Profile>> cache;
    Project p;
    juce::StringArray skipped;
    std::vector<std::pair<float, float>> pos;
    for (auto* f : fixtures)
    {
        auto text = [f] (const char* k) { auto* c = f->getChildByName (k); return c ? c->getAllSubText().trim() : String(); };
        auto name = f->getStringAttribute ("name");
        if (name.isEmpty()) name = "Luminaria " + text ("FixtureID");
        auto spec = text ("GDTFSpec");
        if (spec.isNotEmpty() && ! spec.endsWithIgnoreCase (".gdtf")) spec << ".gdtf";
        std::optional<Profile> prof;
        if (auto it = cache.find (spec); it != cache.end()) prof = it->second;
        else
        {
            int i = spec.isEmpty() ? -1 : zip->getIndexOfFileName (spec, true);
            if (i >= 0)
            {
                std::unique_ptr<juce::InputStream> in (zip->createStreamForEntry (i));
                juce::MemoryBlock inner;
                if (in) in->readIntoMemoryBlock (inner);
                try { prof = parseGdtf (inner); } catch (const Error&) {}
            }
            cache[spec] = prof;
        }
        if (! prof.has_value()) { skipped.add (name); continue; }
        auto modeName = text ("GDTFMode");
        const Profile::Mode* mode = &prof->modes[0];
        for (auto& m : prof->modes) if (m.name == modeName) mode = &m;
        auto* addrs = f->getChildByName ("Addresses");
        auto* addr = addrs ? addrs->getChildByName ("Address") : nullptr;
        if (addr == nullptr) { skipped.add (name); continue; }
        auto a = addr->getAllSubText().trim();
        Fixture fx;
        fx.name = name; fx.ch = mode->order;
        if (a.containsChar ('.'))
        {
            fx.u = a.upToFirstOccurrenceOf (".", false, false).getIntValue() - 1;
            fx.a = a.fromFirstOccurrenceOf (".", false, false).getIntValue();
        }
        else
        {
            int n = a.getIntValue();
            fx.u = (n - 1) / 512; fx.a = (n - 1) % 512 + 1;
        }
        if (fx.u < 0 || fx.a < 1) { skipped.add (name); continue; }
        auto matrix = text ("Matrix");
        float x = 0, y = 0;
        auto groups = juce::StringArray::fromTokens (matrix.removeCharacters ("}"), "{", "");
        groups.removeEmptyStrings();
        if (groups.size() >= 4)
        {
            auto v = juce::StringArray::fromTokens (groups[3], ",", "");
            x = v[0].getFloatValue(); y = v[1].getFloatValue();
        }
        pos.push_back ({ x, y });
        p.rig.push_back (fx);
    }
    if (p.rig.empty()) throw Error (u8 ("El MVR no trae luminarias con perfil GDTF y dirección DMX"));
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (auto& [x, y] : pos) { minX = juce::jmin (minX, x); maxX = juce::jmax (maxX, x); minY = juce::jmin (minY, y); maxY = juce::jmax (maxY, y); }
    for (size_t i = 0; i < p.rig.size(); ++i)
    {
        float nx = maxX > minX ? (pos[i].first - minX) / (maxX - minX) : 0.5f;
        float ny = maxY > minY ? (pos[i].second - minY) / (maxY - minY) : 0.5f;
        p.rig[i].x = 80 + nx * 940;
        p.rig[i].y = 560 - ny * 480;   // en planta, el fondo del escenario queda arriba
    }
    validate (p.rig);
    p.report = String ((int) p.rig.size()) + u8 (" luminarias del MVR") + (skipped.isEmpty() ? String() : u8 (" · omitidas sin GDTF o dirección: ") + skipped.joinIntoString (", "))
             + u8 (". Revisá direcciones y modos antes de emitir.");
    return p;
}

// ---------------------------------------------------------------- USITT ASCII
static int asciiLevel (String v)
{
    v = v.trim().toUpperCase();
    if (v == "FL" || v == "FF") return 255;
    if (v.startsWith ("H")) return juce::jlimit (0, 255, v.substring (1).getHexValue32());
    return juce::jlimit (0, 255, (int) std::lround (v.getDoubleValue() * 255.0 / 100.0));
}

Project fromAscii (const String& text)
{
    auto lines = juce::StringArray::fromLines (text);
    if (! text.toUpperCase().contains ("CUE") && ! text.toUpperCase().contains ("PATCH")) throw Error (u8 ("No parece un archivo USITT ASCII"));
    std::map<int, std::vector<int>> patch;               // canal de consola → direcciones DMX absolutas
    struct RawCue { String number, label; double up = 0; std::map<int, int> levels; };
    std::vector<RawCue> cues;
    RawCue* cur = nullptr;
    bool manufacturerBlock = false;
    for (auto raw : lines)
    {
        auto line = raw.trim();
        if (line.isEmpty() || line.startsWith ("!")) continue;
        auto word = line.upToFirstOccurrenceOf (" ", false, false).toUpperCase();
        auto rest = line.fromFirstOccurrenceOf (" ", false, false).trim();
        if (word == "ENDDATA") break;
        if (word.startsWith ("$")) { manufacturerBlock = true; continue; }
        if (word == "CUE") { cues.push_back ({}); cur = &cues.back(); cur->number = rest.upToFirstOccurrenceOf (" ", false, false); manufacturerBlock = false; continue; }
        if (word == "PATCH")
        {
            auto tokens = juce::StringArray::fromTokens (rest, " ", "");
            tokens.removeEmptyStrings();
            for (int i = 1; i < tokens.size(); ++i)
            {
                auto t = tokens[i];
                if (! t.containsChar ('<')) continue;
                int ch = t.upToFirstOccurrenceOf ("<", false, false).getIntValue();
                int dim = t.fromFirstOccurrenceOf ("<", false, false).upToFirstOccurrenceOf ("@", false, false).getIntValue();
                if (ch > 0 && dim > 0) patch[ch].push_back (dim);
            }
            continue;
        }
        if (cur == nullptr || manufacturerBlock) continue;
        if (word == "LABEL" || word == "TEXT") { if (cur->label.isEmpty()) cur->label = rest; }
        else if (word == "UP") cur->up = rest.upToFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf ("/", false, false).getDoubleValue();
        else if (word == "CHAN")
        {
            auto tokens = juce::StringArray::fromTokens (rest, " ", "");
            for (auto& t : tokens)
                if (t.containsChar ('/'))
                {
                    int ch = t.upToFirstOccurrenceOf ("/", false, false).getIntValue();
                    if (ch > 0) cur->levels[ch] = asciiLevel (t.fromFirstOccurrenceOf ("/", false, false));
                }
        }
    }
    if (cues.empty()) throw Error (u8 ("El archivo ASCII no trae escenas (CUE)"));
    // Canales usados → luminarias de un canal
    std::set<int> channels;
    for (auto& [c, d] : patch) channels.insert (c);
    for (auto& q : cues) for (auto& [c, v] : q.levels) channels.insert (c);
    Project p;
    std::map<int, std::vector<int>> fixturesOf;
    for (int ch : channels)
    {
        auto dims = patch.count (ch) ? patch[ch] : std::vector<int> { ch };
        for (int dim : dims)
        {
            if (dim < 1 || dim > 16 * 512) continue;
            Fixture f;
            f.name = "Canal " + String (ch) + (dims.size() > 1 ? " · " + String (dim) : String());
            f.ch = "D"; f.u = (dim - 1) / 512; f.a = (dim - 1) % 512 + 1;
            auto i = (int) p.rig.size();
            f.x = (float) (60 + (i % 20) * 50); f.y = (float) (70 + (i / 20) % 10 * 52);
            fixturesOf[ch].push_back (i);
            p.rig.push_back (f);
        }
    }
    validate (p.rig);
    if (p.rig.empty()) throw Error ("Sin luminarias");
    Frame state = zeros (p.rig);
    for (auto& q : cues)
    {
        for (auto& [ch, v] : q.levels)
            for (int i : fixturesOf[ch]) state[(size_t) i][0] = (juce::uint8) v;   // seguimiento (tracking)
        Cue c;
        c.name = q.label.isNotEmpty() ? q.label : "Cue " + q.number;
        c.color = "#e3b04b";
        c.frames = { state };
        c.fadeMs = juce::jlimit (0.0, 3600.0, q.up) * 1000.0;
        p.cues.push_back (c);
    }
    p.report = String ((int) cues.size()) + u8 (" cues · ") + String ((int) p.rig.size())
             + u8 (" canales de intensidad. ASCII no describe colores ni tipos: cada canal entra como dimmer (D). Se aplicó seguimiento entre cues.");
    checkProject (p);
    return p;
}

String toAscii (const Project& p)
{
    String out;
    out << "! G-Light · USITT ASCII\r\nIDENT 3:0\r\nMANUFACTURER G-Light\r\nCONSOLE G-Light\r\nCLEAR ALL\r\n";
    // Canal de consola = dirección DMX absoluta
    juce::StringArray pairs;
    for (auto& f : p.rig)
        for (int k = 0; k < f.ch.length(); ++k)
        {
            int abs = f.u * 512 + f.a + k;
            pairs.add (String (abs) + "<" + String (abs) + "@FL");
        }
    for (int i = 0; i < pairs.size(); i += 8)
    {
        juce::StringArray chunk;
        for (int k = i; k < juce::jmin (pairs.size(), i + 8); ++k) chunk.add (pairs[k]);
        out << "PATCH 1 " << chunk.joinIntoString (" ") << "\r\n";
    }
    std::map<int, int> prev;
    for (size_t c = 0; c < p.cues.size(); ++c)
    {
        auto& q = p.cues[c];
        if (q.frames.empty()) continue;
        auto& fr = q.frames[0];
        double up = q.fadeMs ? *q.fadeMs / 1000.0 : q.fade * 2;
        out << "\r\nCUE " << String ((int) c + 1) << "\r\nLABEL " << q.name.replaceCharacters ("\r\n", "  ") << "\r\nUP " << String (up, 1) << "\r\nDOWN " << String (up, 1) << "\r\n";
        juce::StringArray levels;
        for (size_t i = 0; i < p.rig.size() && i < fr.size(); ++i)
            for (size_t k = 0; k < fr[i].size(); ++k)
            {
                int abs = p.rig[i].u * 512 + p.rig[i].a + (int) k;
                int v = fr[i][k];
                if ((prev.count (abs) ? prev[abs] : 0) == v) continue;
                prev[abs] = v;
                levels.add (String (abs) + "/H" + String::toHexString (v).paddedLeft ('0', 2).toUpperCase());
            }
        for (int i = 0; i < levels.size(); i += 8)
        {
            juce::StringArray chunk;
            for (int k = i; k < juce::jmin (levels.size(), i + 8); ++k) chunk.add (levels[k]);
            out << "CHAN " << chunk.joinIntoString (" ") << "\r\n";
        }
    }
    out << "\r\nENDDATA\r\n";
    return out;
}
}
