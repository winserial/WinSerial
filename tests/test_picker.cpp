// SPDX-License-Identifier: MIT
#include "picker/PickerModel.h"
#include "picker/PickerView.h"
#include "picker/ProfileForm.h"

#include <catch2/catch_test_macros.hpp>

using namespace winserial;
using namespace winserial::picker;

namespace
{
const std::string UP = "\x1b[A", DOWN = "\x1b[B", ENTER = "\r", ESC = "\x1b", DEL = "\x1b[3~";

std::vector<config::Profile> Profiles()
{
    std::vector<config::Profile> ps(2);
    ps[0].id = "pi4";
    ps[0].name = "Pi4 console";
    ps[0].port = "COM3";
    ps[0].highlight = {"default", "kernel"};
    ps[1].id = "modem";
    ps[1].name = "modem";
    ps[1].port = "COM9"; // not plugged in
    ps[1].settings.baud = 9600;
    return ps;
}

std::vector<serial::PortInfo> Ports()
{
    serial::PortInfo a;
    a.name = "COM3";
    a.number = 3;
    a.description = "USB Serial Port";
    a.usbId = "0403:6015";
    a.serial = "FT12AB34";
    serial::PortInfo b;
    b.name = "COM6";
    b.number = 6;
    b.description = "Prolific USB-to-Serial Comm Port";
    b.usbId = "067B:2303";
    return {a, b};
}

std::vector<config::RecentEntry> Recent()
{
    config::RecentEntry plain;
    plain.port = "COM6";
    plain.settings.baud = 57600;
    plain.lastConnected = "2026-12-01T10:00:00Z";
    config::RecentEntry viaProfile;
    viaProfile.port = "COM3";
    viaProfile.profileId = "pi4";
    viaProfile.lastConnected = "2026-12-01T09:00:00Z";
    return {plain, viaProfile};
}

PickerModel Make()
{
    PickerModel m;
    m.SetData(Profiles(), Ports(), Recent());
    return m;
}
} // namespace

TEST_CASE("SplitKeys separates characters and escape sequences", "[picker]")
{
    auto k = SplitKeys("a\x1b[A\xE1\xBA\xBF\x1b[3~\x1bOB\x1b");
    REQUIRE(k.size() == 6);
    CHECK(k[0] == "a");
    CHECK(k[1] == "\x1b[A");
    CHECK(k[2] == "\xE1\xBA\xBF");
    CHECK(k[3] == "\x1b[3~");
    CHECK(k[4] == "\x1bOB");
    CHECK(k[5] == "\x1b"); // lone ESC at the end
}

TEST_CASE("Picker lists profiles, ports, then recent, first item selected", "[picker]")
{
    auto m = Make();
    const auto &v = m.Visible();
    REQUIRE(v.size() == 6);
    CHECK(v[0]->kind == Item::Kind::Profile);
    CHECK(v[0]->title == "Pi4 console");
    CHECK(v[0]->detail == "COM3  115200 8N1");
    CHECK(v[0]->tags == "[default,kernel]");
    CHECK(v[0]->present);
    CHECK_FALSE(v[1]->present); // COM9 is not plugged in
    CHECK(v[1]->tags == "not plugged in");
    CHECK(v[2]->kind == Item::Kind::Port);
    CHECK(v[2]->title == "COM3");
    CHECK(v[2]->detail == "USB Serial Port");
    CHECK(v[2]->tags == "USB 0403:6015 FT12AB34");
    CHECK(v[4]->kind == Item::Kind::Recent);
    CHECK(v[4]->title == "COM6");
    CHECK(v[4]->detail == "57600 8N1  2026-12-01T10:00:00Z");
    CHECK(v[5]->title == "pi4");
    CHECK(m.Selected() == 0);
}

TEST_CASE("Picker navigation is clamped", "[picker]")
{
    auto m = Make();
    m.Feed(UP);
    CHECK(m.Selected() == 0);
    for (int i = 0; i < 10; ++i)
        m.Feed(DOWN);
    CHECK(m.Selected() == 5);
    m.Feed("\x1b[H"); // Home
    CHECK(m.Selected() == 0);
}

TEST_CASE("Picker filter matches words in any field", "[picker]")
{
    auto m = Make();
    m.Feed("prolific");
    REQUIRE(m.Visible().size() == 1);
    CHECK(m.Visible()[0]->title == "COM6");
    m.Feed("\x15"); // Ctrl+U clears
    m.Feed("0403");
    REQUIRE(m.Visible().size() == 1); // the USB id
    CHECK(m.Visible()[0]->kind == Item::Kind::Port);
    m.Feed("\x15");
    m.Feed("com3 kernel");
    REQUIRE(m.Visible().size() == 1);
    CHECK(m.Visible()[0]->profileId == "pi4");
}

TEST_CASE("Picker Enter opens the selection", "[picker]")
{
    auto m = Make();
    m.Feed(DOWN + DOWN); // COM3 port
    auto a = m.Feed(ENTER);
    REQUIRE(a.kind == ActionKind::Open);
    REQUIRE(a.item);
    CHECK(a.item->kind == Item::Kind::Port);
    CHECK(a.item->port == "COM3");
}

TEST_CASE("Picker quick open from COM5:115200", "[picker]")
{
    auto m = Make();
    m.Feed("com7:9600:7E1");
    CHECK(m.FilterIsQuickTarget());
    auto a = m.Feed(ENTER);
    REQUIRE(a.kind == ActionKind::QuickOpen);
    CHECK(a.text == "com7:9600:7E1");

    // "COM6" alone selects the matching items; Enter opens the first one
    PickerModel m2 = Make();
    m2.Feed("com6");
    CHECK_FALSE(m2.FilterIsQuickTarget());
    CHECK(m2.Feed(ENTER).kind == ActionKind::Open);

    // A port with no match: quick open
    PickerModel m3 = Make();
    m3.Feed("COM12");
    CHECK(m3.Visible().empty());
    CHECK(m3.FilterIsQuickTarget());
    CHECK(m3.Feed(ENTER).kind == ActionKind::QuickOpen);

    // Invalid settings are not a quick target
    PickerModel m4 = Make();
    m4.Feed("COM12:9600:8N1.5");
    CHECK_FALSE(m4.FilterIsQuickTarget());
}

TEST_CASE("Picker Esc clears the filter first, then quits", "[picker]")
{
    auto m = Make();
    m.Feed("pi4");
    CHECK(m.Feed(ESC).kind == ActionKind::None);
    CHECK(m.Filter().empty());
    CHECK(m.Feed(ESC).kind == ActionKind::Quit);
}

TEST_CASE("Picker profile commands", "[picker]")
{
    auto m = Make();
    CHECK(m.Feed("\x05").kind == ActionKind::EditProfile); // Ctrl+E on a profile
    CHECK(m.Feed("\x13").kind == ActionKind::None);        // Ctrl+S needs a port or recent entry
    CHECK(m.Status().find("Select a port or a recent connection") != std::string::npos);
    m.Feed(DOWN + DOWN); // a port
    auto s = m.Feed("\x13");
    REQUIRE(s.kind == ActionKind::SaveAsProfile);
    CHECK(s.item->port == "COM3");
    CHECK(m.Feed("\x05").kind == ActionKind::None); // Ctrl+E needs a profile
    auto n = m.Feed("\x0e");                         // Ctrl+N: new, pre-filled from the selection
    REQUIRE(n.kind == ActionKind::NewProfile);
    CHECK(n.item->port == "COM3");
}

TEST_CASE("Picker delete asks for confirmation", "[picker]")
{
    auto m = Make();
    CHECK(m.Feed(DEL).kind == ActionKind::None);
    CHECK(m.ConfirmingDelete());
    CHECK(m.Status() == "Delete profile 'pi4'? (y/N)");
    CHECK(m.Feed("n").kind == ActionKind::None);
    CHECK(m.Status() == "Delete cancelled.");
    m.Feed(DEL);
    auto a = m.Feed("y");
    REQUIRE(a.kind == ActionKind::DeleteProfile);
    CHECK(a.item->profileId == "pi4");

    m.Feed(DOWN + DOWN);
    m.Feed(DEL);
    CHECK(m.Status() == "Only profiles can be deleted.");
}

TEST_CASE("Picker keeps the selection when the port list changes", "[picker]")
{
    auto m = Make();
    m.Feed(DOWN + DOWN + DOWN); // COM6 port
    REQUIRE(m.SelectedItem()->port == "COM6");
    auto ports = Ports();
    CHECK_FALSE(m.SetPorts(ports)); // same list: nothing to redraw

    serial::PortInfo nine;
    nine.name = "COM9";
    nine.number = 9;
    ports.insert(ports.begin(), nine); // COM9 plugged in
    CHECK(m.SetPorts(ports));
    CHECK(m.SelectedItem()->port == "COM6");
    CHECK(m.Visible()[1]->present); // the modem profile on COM9 is present now
}

TEST_CASE("Picker returns keys typed after the action", "[picker]")
{
    auto m = Make();
    auto a = m.Feed("\rversion\r");
    REQUIRE(a.kind == ActionKind::Open);
    CHECK(a.rest == "version\r");
}

TEST_CASE("PickerView draws header, sections, selection and footer", "[picker]")
{
    auto m = Make();
    PickerView v;
    const std::string frame = v.Render(m, 110, 22);
    CHECK(frame.rfind("\x1b[H", 0) == 0);
    CHECK(frame.find("select a port") != std::string::npos);
    CHECK(frame.find("PROFILES") != std::string::npos);
    CHECK(frame.find("PORTS") != std::string::npos);
    CHECK(frame.find("RECENT") != std::string::npos);
    CHECK(frame.find("\x1b[7m  > Pi4 console") != std::string::npos); // selected, reverse video
    CHECK(frame.find("\x1b[2m    modem") != std::string::npos);       // not plugged in: dimmed
    CHECK(frame.find("Ctrl+S save as profile") != std::string::npos);
}

TEST_CASE("PickerView shows the quick-open hint and the empty state", "[picker]")
{
    PickerModel m;
    m.SetData({}, {}, {});
    PickerView v;
    CHECK(v.Render(m, 100, 15).find("No serial ports found") != std::string::npos);
    m.Feed("COM5:115200");
    CHECK(v.Render(m, 100, 15).find("Enter: open COM5:115200") != std::string::npos);
}

TEST_CASE("ProfileForm round trip and validation", "[picker]")
{
    const auto ps = Profiles();
    auto f = FormFromProfile(ps[0]);
    CHECK(f.originalId == "pi4");
    CHECK(f.highlight == "default,kernel");
    CHECK_FALSE(ValidateForm(f, ps, true).has_value()); // editing itself: its own id is fine

    f.port = "USB Serial Port (COM3)"; // a list entry
    auto p = ProfileFromForm(f, &ps[0]);
    CHECK(p.port == "COM3");
    CHECK(p.highlight == std::vector<std::string>{"default", "kernel"});

    f.highlight = "default";
    CHECK(ProfileFromForm(f, nullptr).highlight.empty()); // "default" is the default

    auto err = [&](ProfileForm g, bool forSave = true) { return ValidateForm(g, ps, forSave); };
    ProfileForm g = f;
    g.originalId.clear();
    REQUIRE(err(g)); // new profile with an existing id
    CHECK(err(g)->field == kFieldId);
    CHECK_FALSE(err(g, false)); // Connect without saving: the id does not matter
    g.id = "COM4";
    CHECK(err(g)->field == kFieldId);
    g.id = "new-one";
    g.port = "serial";
    CHECK(err(g)->field == kFieldPort);
    g.port = "COM4";
    g.baud = "fast";
    CHECK(err(g)->field == kFieldBaud);
    g.baud = "921600";
    g.stopBits = serial::StopBits::OnePointFive;
    REQUIRE(err(g));
    CHECK(err(g)->field == kFieldStopBits);
    CHECK(err(g)->message == "1.5 stop bits only work with 5 data bits.");
    g.stopBits = serial::StopBits::One;
    g.highlight = "default, my set";
    CHECK(err(g)->field == kFieldHighlight);
    g.highlight = "default, kernel";
    CHECK_FALSE(err(g));
}

TEST_CASE("ProfileForm from a port or a recent entry", "[picker]")
{
    const auto ps = Profiles();
    serial::LineSettings s;
    s.baud = 9600;
    auto f = FormFromPort("COM6", s, ps);
    CHECK(f.port == "COM6");
    CHECK(f.baud == "9600");
    CHECK(f.id == "port-com6");
    CHECK(f.originalId.empty());

    auto r = FormFromRecent(Recent()[0], ps);
    CHECK(r.baud == "57600");
    CHECK(r.port == "COM6");
}

TEST_CASE("PortFromText and SuggestId", "[picker]")
{
    CHECK(PortFromText("COM5") == "COM5");
    CHECK(PortFromText(" com12 ") == "COM12");
    CHECK(PortFromText("Prolific USB-to-Serial Comm Port (COM6)") == "COM6");
    CHECK(PortFromText("Prolific").empty());

    const auto ps = Profiles();
    CHECK(SuggestId("Pi4 - lab unit", ps) == "pi4-lab-unit");
    CHECK(SuggestId("pi4", ps) == "pi4-2");
    CHECK(SuggestId("Pi4", ps) == "pi4-2");
    CHECK(SuggestId("COM5", ps) == "port-com5");
    CHECK(config::IsValidProfileId(SuggestId("--odd name!", ps)));
}

TEST_CASE("FitWidth cuts by characters and adds an ellipsis", "[picker]")
{
    CHECK(FitWidth("abc", 5) == "abc");
    CHECK(FitWidth("abcdef", 4) == "abc\xE2\x80\xA6");
}
