// Pruebas del núcleo: las mismas que tenía la versión HTML, más las nuevas salidas.
#include "../Source/Net.h"
#include "../Source/Web.h"
#include "../Source/Library.h"
#include "../Source/Song.h"
#include <iostream>

using namespace gl;
static int failed = 0, passed = 0;
#define CHECK(cond) do { if (cond) ++passed; else { ++failed; std::cerr << "FALLA " << __LINE__ << ": " #cond "\n"; } } while (0)
template <typename F> static bool throws (F f) { try { f(); } catch (const Error&) { return true; } return false; }

static void midiTests()
{
    Bindings b { { "CC1/7", { -1, "master" } }, { "CC1/8", { -1, "bo" } }, { "N1/60", { 0, {} } }, { "PC2/4", { 1, {} } } };
    std::vector<juce::String> events;
    int master = -1;
    auto setup = [&] {
        MidiMapper m;
        m.bindings = &b;
        m.fire = [&] (const Target& t) { events.push_back (t.cue >= 0 ? juce::String (t.cue) : t.action); };
        m.master = [&] (int v) { master = v; };
        events.clear();
        return m;
    };
    auto send = [] (MidiMapper& m, std::initializer_list<int> bytes, juce::String src = {}) {
        std::vector<juce::uint8> d (bytes.begin(), bytes.end());
        m.handle (d.data(), (int) d.size(), src, 0);
    };
    {   // Note On, velocidad cero y Program Change por canal
        auto m = setup();
        send (m, { 144, 60, 90 }); send (m, { 144, 60, 0 }); send (m, { 145, 60, 90 }); send (m, { 193, 4 });
        CHECK ((events == std::vector<juce::String> { "0", "1" }));
    }
    {   // CC mantenido no dispara blackout dos veces
        auto m = setup();
        for (int v : { 0, 65, 80, 127, 0, 127 }) send (m, { 176, 8, v });
        CHECK ((events == std::vector<juce::String> { "bo", "bo" }));
    }
    {   // master continuo y aprendizaje
        auto m = setup();
        for (int v : { 0, 64, 97, 127 }) { send (m, { 176, 7, v }); CHECK (master == (int) std::lround (v * 100.0 / 127)); }
        m.learn = Target { 3, {} };
        send (m, { 144, 72, 120 }); send (m, { 144, 72, 80 });
        CHECK ((events == std::vector<juce::String> { "3" }));
    }
    {   // dos puertos pueden mantener el mismo CC
        auto m = setup();
        for (auto p : { "a", "a", "b", "b" }) send (m, { 176, 8, 127 }, p);
        CHECK ((events == std::vector<juce::String> { "bo", "bo" }));
    }
    {   // el reloj sigue solo el origen elegido
        auto m = setup();
        m.clockPort = "b";
        send (m, { 248 }, "a"); send (m, { 248 }, "b");
        CHECK (m.clock.size() == 1);
    }
}

static void protocolTests()
{
    Universe lv {};
    lv[511] = 222;
    auto b = artnetPacket (257, lv, 1);
    auto* p = (const juce::uint8*) b.getData();
    CHECK (b.getSize() == 530);
    CHECK ((p[8] | (p[9] << 8)) == 0x5000);
    CHECK ((p[14] | (p[15] << 8)) == 257);
    CHECK (((p[16] << 8) | p[17]) == 512);
    CHECK (p[529] == 222);
    CHECK (throws ([&] { artnetPacket (32768, lv, 1); }));
    int u; std::vector<juce::uint8> v;
    CHECK (artnetDecode (b.getData(), b.getSize(), u, v) && u == 257 && v[511] == 222);
    CHECK (! artnetDecode (b.getData(), 511, u, v));

    juce::uint8 cid[16] {};
    auto s = sacnPacket (1, lv, 7, cid, "G-Light");
    auto* q = (const juce::uint8*) s.getData();
    CHECK (s.getSize() == 638 && memcmp (q + 4, "ASC-E1.17", 9) == 0 && q[111] == 7 && q[114] == 1 && q[125] == 0 && q[637] == 222);
    auto od = openDmxFrame (lv);
    CHECK (od.getSize() == 513 && ((const juce::uint8*) od.getData())[0] == 0 && ((const juce::uint8*) od.getData())[512] == 222);
    auto e = enttecProPacket (lv);
    CHECK (e.getSize() == 518 && ((const juce::uint8*) e.getData())[0] == 0x7e && ((const juce::uint8*) e.getData())[517] == 0xe7);

    CHECK (validTarget ("192.168.1.20") && validTarget ("2.0.0.10") && validTarget ("10.0.0.255"));
    CHECK (! validTarget ("8.8.8.8") && ! validTarget ("192.168.1.0") && ! validTarget ("192.168.01.2") && ! validTarget ("192.168.1"));
}

static void showTests()
{
    Cue q;
    q.frames = { { { 100 } }, { { 200 } } };
    q.times = { 0, 200 }; q.fades = { 0, 100 }; q.end = 400;
    CHECK (timeline (q, 250, { { 0 } })[0][0] == 150);
    CHECK (timeline (q, 400, { { 0 } })[0][0] == 200);
    q.loop = true;
    CHECK (timeline (q, 410, { { 0 } })[0][0] == 100);

    Project bad;
    bad.rig = { Fixture { "A", "D", 0, 1 } };
    Cue c; c.name = "A"; c.color = "#ffffff"; c.frames = { { { 1, 2 } } };
    bad.cues = { c };
    CHECK (throws ([&] { checkProject (bad); }));

    Show show;
    show.demo();
    CHECK (show.rig.size() == 18 && show.cues.size() == 7);
    auto json = juce::JSON::toString (toJson (show.project()));
    auto back = fromJson (juce::JSON::parse (json));
    CHECK (back.rig.size() == 18 && back.cues.size() == 7 && back.cues[0].frames == show.cues[0].frames);

    // Retirar luces conserva las escenas
    show.sel = { 0, 1 };
    show.removeSelected();
    CHECK (show.rig.size() == 16 && show.cues.size() == 7 && show.cues[0].frames[0].size() == 16);
    CHECK (throws ([&] { show.add ("X", "D", 0, 41, 1); }));   // superpuesta con Front

    // Master atenúa D y RGB sin D; blackout envía cero
    Rig rig { Fixture { "P", "RGB", 0, 1 }, Fixture { "W", "DRGBW", 1, 10 } };
    Frame now { { 200, 100, 50 }, { 200, 255, 0, 0, 0 } };
    auto lv = levels (rig, now, false, 50);
    CHECK (lv[0][0] == 100 && lv[1][9] == 100 && lv[1][10] == 255);
    CHECK (levels (rig, now, true, 100)[1][10] == 0);
}

static void importTests()
{
    juce::String qxw = R"(<?xml version="1.0"?><Workspace><Engine>
<Fixture><Manufacturer>G</Manufacturer><Model>LPC010N</Model><ID>0</ID><Name>Par 1</Name><Universe>0</Universe><Address>0</Address><Channels>8</Channels></Fixture>
<Function ID="1" Type="Scene" Name="Rojo"><Speed FadeIn="500"/><FixtureVal ID="0">0,255,1,255</FixtureVal></Function>
<Function ID="2" Type="Scene" Name="Azul"><FixtureVal ID="0">0,255,3,255</FixtureVal></Function>
<Function ID="3" Type="Chaser" Name="Paso"><Direction>Forward</Direction><RunOrder>Loop</RunOrder><Step Number="0" FadeIn="0" Hold="1000">1</Step><Step Number="1" FadeIn="200" Hold="1000">2</Step></Function>
</Engine><VirtualConsole><Frame><Button Caption="60 Paso"><Function ID="3"/><Input Universe="0" Channel="188"/></Button></Frame></VirtualConsole></Workspace>)";
    auto p = fromQLC (qxw);
    CHECK (p.rig.size() == 1 && p.rig[0].ch == "DRGBWXXX");
    CHECK (p.cues.size() == 1 && p.cues[0].name == "Paso" && p.cues[0].loop && p.cues[0].end == 2000);
    CHECK (p.bindings.count ("N1/60") && p.bindings["N1/60"].cue == 0);
    CHECK (throws ([&] { fromQLC ("<!ENTITY x>"); }));

    juce::String qxf = R"(<FixtureDefinition><Manufacturer>Acme</Manufacturer><Model>Par</Model>
<Channel Name="Dimmer" Preset="IntensityMasterDimmer"/><Channel Name="Red"><Colour>Red</Colour></Channel><Channel Name="Green" Preset="IntensityGreen"/><Channel Name="Strobe"/>
<Mode Name="4ch"><Channel Number="0">Dimmer</Channel><Channel Number="1">Red</Channel><Channel Number="2">Green</Channel><Channel Number="3">Strobe</Channel></Mode></FixtureDefinition>)";
    auto f = parseQxf (qxf);
    CHECK (f.name == "Acme Par" && f.modes.size() == 1 && f.modes[0].order == "DRGX");

    juce::var vc = juce::JSON::parse (R"({"pages":[{"children":[{"id":32,"functionId":5,"actionType":0,"caption":"Intro","state":255},{"id":33,"actionType":1}]}]})");
    auto w = parseVc (vc);
    CHECK (w.size() == 1 && w[0].key == "qlc:[32,5,0,\"Intro\"]" && qlcCommand (w[0]) == "32|0");
}

static void captureTest()
{
    std::map<int, int> required { { 0, 512 }, { 4, 5 } };
    Capture result;
    juce::Thread::launch ([&] {
        juce::Thread::sleep (200);
        juce::DatagramSocket s;
        s.bindToPort (0);
        for (int u : { 0, 4 })
        {
            Universe lv;
            lv.fill ((juce::uint8) u);
            auto b = artnetPacket (u, lv, 1);
            s.write ("127.0.0.1", 6454, b.getData(), (int) b.getSize());
        }
    });
    result = capture (required, 3000);
    CHECK (result.error.isEmpty() && result.frames[4][4] == 4);
}

static void engineTest()
{
    // El motor calcula y emite solo, sin interfaz: la captura local recibe el universo 0.
    Show show;
    show.add ("P", "DRGB", 0, 1, 1);
    show.edit (0xff0000, 200);
    Engine engine (show);
    UniverseIO io;
    io.u = 0; io.mode = Out::artnet; io.ip = "127.0.0.1";
    engine.setRouting ({ io });
    auto r = capture ({ { 0, 4 } }, 3000);
    engine.setRouting ({});
    CHECK (r.error.isEmpty() && r.frames[0][0] == 200 && r.frames[0][1] == 255 && r.frames[0][2] == 0);
    CHECK (engine.sentFrames > 0);

    UniverseIO usbA, usbB;
    usbA.mode = Out::opendmx; usbA.port = "ftdi:ABA2N6N6"; usbB = usbA; usbB.u = 1;
    CHECK (routingCheck ({ usbA }).isEmpty() && routingCheck ({ usbA, usbB }).isNotEmpty());
    CHECK (routingFromVar (routingToVar ({ usbA }))[0].mode == Out::opendmx);
    UniverseIO bad;
    bad.mode = Out::artnet; bad.ip = "8.8.8.8";
    CHECK (routingCheck ({ bad }).isNotEmpty());
    auto back = routingFromVar (juce::JSON::parse (juce::JSON::toString (routingToVar ({ io }))));
    CHECK (back.size() == 1 && back[0].mode == Out::artnet && back[0].ip == "127.0.0.1" && back[0].netUniverse() == 0);
}

static void deskShowTests()
{
    Show show;
    show.add ("P", "D", 0, 1, 2);
    show.setDesk (0, 1, 77);
    auto lv = show.output();
    CHECK (lv[0][1] == 77 && lv[0][0] == 0);
    CHECK (show.deskFrame()[1][0] == 77);
    show.releaseDesk();
    CHECK (show.output()[0][1] == 0);

    show.record ("A", "#ffffff");
    show.record ("B", "#000000");
    Timeline tl;
    tl.blocks = { { 0, 0, 1000 }, { 1, 1000, 1000 } };
    show.shows = { tl };
    CHECK (tl.blockAt (500) == 0 && tl.blockAt (1500) == 1 && tl.blockAt (2500) == -1 && tl.length() == 2000);
    show.play (0);
    CHECK (show.playing == 0 && show.active == 0);
    show.record ("C", "#111111");
    show.bindings["N1/1"] = Target { 2, {} };
    show.moveCue (2, 0);
    CHECK (show.cues[0].name == "C" && show.bindings["N1/1"].cue == 0 && show.shows[0].blocks[0].cue == 1);
    show.duplicateCue (0);
    CHECK (show.cues[1].name.startsWith ("C") && show.shows[0].blocks[1].cue == 3);
    show.renameCue (1, "Nueva");
    show.deleteCue (1); show.deleteCue (0);
    CHECK (show.cues.size() == 2 && show.cues[0].name == "A" && show.shows[0].blocks[0].cue == 0);
    show.active = 1; show.deleteActive();
    CHECK (show.shows[0].blocks.size() == 1 && show.playing == -1);
    auto json = fromJson (juce::JSON::parse (juce::JSON::toString (toJson (show.project()))));
    CHECK (json.shows.size() == 1 && json.shows[0].blocks[0].cue == 0);

    WebServer web (show);
    int status; juce::String type;
    web.handle ("POST", "/api/master?v=40", {}, status, type);
    CHECK (status == 200 && show.master == 40);
    auto st = juce::JSON::parse (web.handle ("GET", "/api/state", {}, status, type));
    CHECK (st["cues"].size() == 1 && (int) st["master"] == 40);
    web.handle ("GET", "/", {}, status, type);
    CHECK (type.startsWith ("text/html"));
    CHECK (web.start (18080, "1234"));
    auto denied = httpGet ("127.0.0.1", 18080, "/api/state", 2000);
    auto okBody = httpGet ("127.0.0.1", 18080, "/api/state?pin=1234", 2000);
    web.stop();
    CHECK (denied.isEmpty() && juce::JSON::parse (okBody)["cues"].size() == 1);
}

static void formatTests()
{
    juce::String gdtf = R"(<GDTF DataVersion="1.1"><FixtureType Name="Par" Manufacturer="Acme"><DMXModes>
<DMXMode Name="Std"><DMXChannels>
<DMXChannel DMXBreak="1" Offset="1,2"><LogicalChannel Attribute="Dimmer"/></DMXChannel>
<DMXChannel DMXBreak="1" Offset="3"><LogicalChannel Attribute="ColorAdd_R"/></DMXChannel>
<DMXChannel DMXBreak="1" Offset="4"><LogicalChannel Attribute="ColorAdd_G"/></DMXChannel>
<DMXChannel DMXBreak="1" Offset="5"><LogicalChannel Attribute="ColorAdd_B"/></DMXChannel>
<DMXChannel DMXBreak="1" Offset="6"><LogicalChannel Attribute="Shutter1"/></DMXChannel>
</DMXChannels></DMXMode></DMXModes></FixtureType></GDTF>)";
    auto prof = parseGdtfXml (gdtf);
    CHECK (prof.name == "Acme Par" && prof.modes.size() == 1 && prof.modes[0].order == "DXRGBX");

    auto zipOf = [] (std::vector<std::pair<juce::String, juce::MemoryBlock>> entries) {
        juce::ZipFile::Builder b;
        for (auto& [name, data] : entries) b.addEntry (new juce::MemoryInputStream (data, true), 5, name, juce::Time::getCurrentTime());
        juce::MemoryOutputStream out;
        b.writeToStream (out, nullptr);
        return out.getMemoryBlock();
    };
    auto text = [] (const juce::String& s) { return juce::MemoryBlock (s.toRawUTF8(), s.getNumBytesAsUTF8()); };
    auto gdtfZip = zipOf ({ { "description.xml", text (gdtf) } });
    CHECK (parseGdtf (gdtfZip).modes[0].order == "DXRGBX");
    juce::String scene = R"(<GeneralSceneDescription verMajor="1" verMinor="6"><Scene><Layers><Layer name="L"><ChildList>
<Fixture name="Par A" uuid="1"><Matrix>{1,0,0}{0,1,0}{0,0,1}{0,0,0}</Matrix><GDTFSpec>Acme@Par</GDTFSpec><GDTFMode>Std</GDTFMode><Addresses><Address break="0">513</Address></Addresses></Fixture>
<Fixture name="Par B" uuid="2"><Matrix>{1,0,0}{0,1,0}{0,0,1}{4000,2000,0}</Matrix><GDTFSpec>Acme@Par.gdtf</GDTFSpec><GDTFMode>Std</GDTFMode><Addresses><Address break="0">1.7</Address></Addresses></Fixture>
<Fixture name="Sin perfil" uuid="3"><GDTFSpec>Otro.gdtf</GDTFSpec><Addresses><Address>20</Address></Addresses></Fixture>
</ChildList></Layer></Layers></Scene></GeneralSceneDescription>)";
    auto mvr = fromMvr (zipOf ({ { "GeneralSceneDescription.xml", text (scene) }, { "Acme@Par.gdtf", gdtfZip } }));
    CHECK (mvr.rig.size() == 2 && mvr.rig[0].u == 1 && mvr.rig[0].a == 1 && mvr.rig[1].u == 0 && mvr.rig[1].a == 7 && mvr.rig[0].ch == "DXRGBX");
    CHECK (mvr.report.contains ("Sin perfil"));

    juce::String asc = "IDENT 3:0\nPATCH 1 1<10@FL 2<11@FL\nCUE 1\nLABEL Inicio\nUP 2\nCHAN 1/50 2/FL\nCUE 2\nUP 0\nCHAN 2/H40\nENDDATA\n";
    auto a = fromAscii (asc);
    CHECK (a.rig.size() == 2 && a.rig[0].a == 10 && a.cues.size() == 2 && a.cues[0].name == "Inicio" && *a.cues[0].fadeMs == 2000);
    CHECK (a.cues[0].frames[0][0][0] == 128 && a.cues[0].frames[0][1][0] == 255 && a.cues[1].frames[0][0][0] == 128 && a.cues[1].frames[0][1][0] == 64);
    auto round = fromAscii (toAscii (a));
    CHECK (round.cues.size() == 2 && round.cues[1].frames[0][1][0] == 64 && round.rig[0].a == 10);
    CHECK (throws ([] { fromAscii ("hola"); }));
}

static void libraryTests()
{
    juce::MemoryBlock gz;
    juce::File (juce::String (GLIGHT_SOURCE_DIR) + "/Assets/library.json.gz").loadFileAsData (gz);
    Library lib;
    lib.load (gz.getData(), gz.getSize());
    CHECK (lib.all().size() > 1500 && lib.makers() > 100);
    auto hits = lib.search ("betopper lpc-120");
    CHECK (hits.size() == 1 && lib.all()[(size_t) hits[0]].modes[1].order == "DRGBWXXX");
    Show show;
    auto& m = lib.all()[(size_t) hits[0]].modes[1];
    show.add ("LPC", m.order, 0, 1, 2, m.channels, m.defaults);
    CHECK (show.rig[1].a == 9 && show.rig[0].label (1) == m.channels[1] && show.nextFree (0, 8) == 17);
    show.moveFixture (1, 0, 100);
    CHECK (show.rig[1].a == 100 && throws ([&] { show.moveFixture (1, 0, 5); }));
    // Obturador abierto por defecto
    Fixture f { "A", "DX", 0, 1 };
    f.defaults = { 0, 32 };
    CHECK (look (f, 0xffffff, 255)[1] == 32 && rest ({ f })[0][1] == 32);
}

static void songTests()
{
    // 90 s a 120 BPM: bombo en cada pulso, primero suave y desde el segundo 48 fuerte
    double sr = 22050;
    int n = (int) (sr * 90);
    std::vector<float> x ((size_t) n, 0.0f);
    juce::Random r (1);
    for (int i = 0; i < n; ++i)
    {
        double t = i / sr, beat = std::fmod (t - 0.25, 0.5);
        float amp = t < 48 ? 0.15f : 0.8f;
        float hit = beat >= 0 && beat < 0.04 ? (float) std::sin (2 * 3.14159 * 70 * beat) * (1 - (float) beat / 0.04f) : 0.0f;
        x[(size_t) i] = amp * (hit + 0.05f * (r.nextFloat() - 0.5f));
    }
    auto a = analyzeSamples (x.data(), n, sr);
    std::cout << "  tempo detectado " << a.bpm << " BPM, primer pulso " << a.firstBeat << " s, " << a.sections.size() << " secciones\n";
    CHECK (a.error.isEmpty() && std::abs (a.bpm - 120) < 2);
    CHECK (! a.sections.empty() && a.sections.front().level < a.sections.back().level);
    Rig rig { Fixture { "P", "DRGB", 0, 1 }, Fixture { "Q", "DRGB", 0, 5 } };
    auto g = buildSongShow (a, rig, "Prueba", 1);
    CHECK (g.cues.size() == a.sections.size() + 1 && g.timeline.blocks.size() == g.cues.size() && g.timeline.bpm == a.bpm && g.cues[0].page == 1);
    CHECK (std::abs (g.timeline.blocks[g.timeline.blocks.size() - 2].end() - 90000) < 5);

    // Páginas y pasos
    Show show;
    show.add ("P", "D", 0, 1, 1);
    show.addPage ("Navidad");
    show.newPage = 1;
    show.record ("A", "#ffffff");
    CHECK (show.cues[0].page == 1);
    show.edit (0xffffff, 100);
    show.addStep (0);
    CHECK (show.cues[0].frames.size() == 2 && show.cues[0].frames[1][0][0] == 100);
    show.deletePage (1);
    CHECK (show.pages.size() == 1 && show.cues[0].page == 0);
    auto back = fromJson (juce::JSON::parse (juce::JSON::toString (toJson (show.project()))));
    CHECK (back.pages.size() == 1 && back.cues[0].frames.size() == 2);
}

static void layerTests()
{
    // Capas: la escena principal queda y la capa se suma solo en sus luces
    Show show;
    show.add ("P", "DRGB", 0, 1, 2);
    show.sel = { 0, 1 };
    show.edit (0x0000ff, 200);          // las dos en azul
    show.record ("Base", "#0000ff");
    show.sel = { 1 };
    show.edit (0xff0000, 255);          // la segunda en rojo
    show.record ("Roja", "#ff0000");
    show.setLayer (1, true, {});
    CHECK (show.cues[1].layer && usedFixtures (show.cues[1], show.rig).size() == 2);   // las dos están encendidas
    show.setLayer (1, true, { 1 });
    CHECK (usedFixtures (show.cues[1], show.rig) == std::vector<int> { 1 });
    show.setLayerOptions (1, 5, 0, 0);
    show.setCueTiming (0, 2, 0);
    show.go (0);
    show.tick (Show::clockMs() + 10);
    show.go (1);                        // capa: no reemplaza a la principal
    CHECK (show.active == 0 && show.layerOn (1));
    show.tick (Show::clockMs() + 10);
    auto f = show.snapshot();
    CHECK (f[0][3] == 255 && f[0][1] == 0 && f[1][1] == 255 && f[1][3] == 0);
    show.go (1);                        // otra vez: se apaga
    show.tick (Show::clockMs() + 10);
    f = show.snapshot();
    CHECK (! show.layerOn (1) && show.layers.empty() && f[1][3] == 255);

    // Efectos
    Effect e;
    e.kind = "Pulso"; e.beats = 1; e.size = 100; e.spread = 0; e.fixtures = { 0, 1 };
    Frame fr = show.snapshot();
    applyEffect (e, show.rig, fr, 0.5);                 // a medio ciclo: intensidad en 0
    CHECK (fr[0][0] == 0 && fr[1][0] == 0);
    fr = show.snapshot();
    applyEffect (e, show.rig, fr, 1.0);                 // ciclo completo: intacto
    CHECK (fr[0][0] == 200);
    e.kind = juce::String::fromUTF8 ("Persecución"); e.spread = 100;
    fr = show.snapshot();
    applyEffect (e, show.rig, fr, 0.1);
    CHECK (fr[0][0] == 200 && fr[1][0] == 0);           // una luz por vez
    e.kind = juce::String::fromUTF8 ("Arcoíris"); e.spread = 0;
    fr = show.snapshot();
    applyEffect (e, show.rig, fr, 0);
    CHECK (fr[0][1] == 255 && fr[0][3] == 0 && fr[0][0] == 200);   // rojo, intensidad igual
    e.kind = "Colores"; e.palette = { "#00ff00", "#0000ff" };
    fr = show.snapshot();
    applyEffect (e, show.rig, fr, 0.1);
    CHECK (fr[1][2] == 255 && fr[1][1] == 0);
    show.addEffect (e);
    show.toggleEffect (0);
    CHECK (show.effectOn (0));
    show.releaseAll();
    CHECK (! show.effectOn (0));
    auto back = fromJson (juce::JSON::parse (juce::JSON::toString (toJson (show.project()))));
    CHECK (back.effects.size() == 1 && back.effects[0].palette.size() == 2 && back.cues[1].layer && back.cues[1].mask == std::vector<int> { 1 } && back.cues[1].priority == 5);
    show.sel = { 0 };
    show.removeSelected();
    CHECK (show.cues[1].mask == std::vector<int> { 0 } && show.effects[0].fixtures == std::vector<int> { 0 });
    CHECK (hsv (0) == 0xff0000 && hsv (1.0 / 3) == 0x00ff00);
}

static void liveTests()
{
    Show show;
    show.add ("P", "DRGB", 0, 1, 4);
    show.sel = { 0, 1, 2, 3 };
    show.edit (0xff0000, 255);
    show.record ("Roja", "#ff0000");
    show.edit (0x0000ff, 255);
    show.record ("Azul", "#0000ff");
    show.edit (0x00ff00, 255);
    show.record ("Verde", "#00ff00");
    for (int i = 0; i < 3; ++i) show.setCueTiming (i, 1, 0);
    double T = Show::clockMs();

    // Siguiente / anterior
    show.go (0); show.next(); CHECK (show.active == 1);
    show.next(); show.next(); CHECK (show.active == 0);
    show.prev(); CHECK (show.active == 2);

    // Grupos: nivel, solo, flash, estrobo
    show.go (0); show.tick (T); show.tick (T + 10);
    Group g; g.name = "Frente"; g.fixtures = { 0, 1 };
    show.addGroup (g);
    show.live (0).level = 50;
    show.tick (T + 20);
    auto f = show.snapshot();
    CHECK (f[0][0] == 128 && f[2][0] == 255);
    show.live (0).level = 100; show.live (0).solo = true;
    show.tick (T + 30); f = show.snapshot();
    CHECK (f[0][0] == 255 && f[2][0] == 0);
    show.live (0).solo = false;
    show.setCueLive (0, 40, 100);
    show.tick (T + 40); f = show.snapshot();
    CHECK (f[3][0] == 102);
    show.setCueLive (0, 100, 100);

    // Repeticiones y saltar a: 1 vuelta de Roja (1 pulso a 120 BPM = 500 ms) y luego Verde
    show.bpm = 120;
    show.setPlayback (0, 0, 0, 1, 2);
    show.go (0); show.tick (T + 100); show.tick (T + 400);
    CHECK (show.active == 0);
    show.tick (T + 700);
    CHECK (show.active == 2);
    show.setPlayback (0, 0, 0, 0, -1);

    // Fundido de entrada de 1 s
    show.setPlayback (1, 1000, 0, 0, -1);
    show.go (0); show.tick (T + 800); show.tick (T + 810);
    show.go (1);
    show.xfAt = T + 1000;
    show.tick (T + 1500); f = show.snapshot();
    CHECK (f[0][1] > 100 && f[0][1] < 160 && f[0][3] > 100 && f[0][3] < 160);
    show.tick (T + 2100); f = show.snapshot();
    CHECK (f[0][3] == 255 && f[0][1] == 0);

    // Pausa: los pasos no avanzan
    show.togglePause(); CHECK (show.paused); show.togglePause();

    // A ciegas: la salida queda fija
    auto before = show.output()[0][1];
    show.setBlind (true);
    show.sel = { 0 };
    show.edit (0xffffff, 255);
    show.tick (T + 2200);
    CHECK (show.output()[0][1] == before);
    show.setBlind (false);

    // Curva de intensidad y pistas del show
    Timeline tl; tl.name = "S";
    tl.blocks = { { 0, 0, 10000, 0 }, { 2, 0, 10000, 1 } };
    tl.curve = { { 0, 100 }, { 10000, 0 } };
    CHECK (tl.curveAt (5000) == 50 && tl.blockAt (100) == 0);
    show.shows = { tl };
    show.cues[2].mask = { 3 };
    show.play (0);
    show.tick (show.showStart + 5000);
    CHECK (show.active == 0 && show.layerOn (2));
    f = show.snapshot();
    CHECK (f[3][2] > 0 && f[0][0] <= 128);
    show.stopShow();
    show.tick (Show::clockMs() + 5000);
    CHECK (show.layers.empty());

    // Pan/Tilt
    CHECK (refineLetters ("XXXDRGB", { "Pan", "Pan fine", "Tilt", "Dimmer", "R", "G", "B" }) == "PXTDRGB");
    Show mh;
    mh.add ("Cabeza", "PTD", 0, 1, 1, { "Pan", "Tilt", "Dimmer" });
    CHECK (mh.rig[0].def (0) == 128 && mh.rig[0].def (1) == 128);
    Effect c; c.kind = juce::String::fromUTF8 ("Círculo"); c.beats = 1; c.size = 100; c.fixtures = { 0 };
    Frame fr = rest (mh.rig);
    applyEffect (c, mh.rig, fr, 0.25);
    CHECK (fr[0][0] == 188 && fr[0][1] == 128);

    // Guardado
    show.favorites.add ("#ff8800");
    auto back = fromJson (juce::JSON::parse (juce::JSON::toString (toJson (show.project()))));
    CHECK (back.groups.size() == 1 && back.groups[0].fixtures.size() == 2 && back.favorites[0] == "#ff8800");
    CHECK (back.shows[0].blocks[1].track == 1 && back.shows[0].curve.size() == 2 && back.cues[1].inMs == 1000);
}

int main()
{
    layerTests();
    liveTests();
    midiTests(); protocolTests(); showTests(); importTests(); captureTest(); engineTest(); deskShowTests(); formatTests(); libraryTests(); songTests();
    std::cout << passed << " pruebas correctas, " << failed << " fallas\n";
    return failed ? 1 : 0;
}
