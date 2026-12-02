// SPDX-License-Identifier: MIT
// Picker state: Profiles + Ports + Recent, filter, selection, key handling (from WinSSH, with a
// Ports section). Pure logic (no console I/O) so it can be unit tested; PickerView draws it.
#pragma once

#include "config/Profiles.h"
#include "serial/PortList.h"

#include <string>
#include <string_view>
#include <vector>

namespace winserial::picker
{

struct Item
{
    enum class Kind
    {
        Profile,
        Port,
        Recent,
    } kind = Kind::Profile;

    std::string title;     // profile name, port name, or the recent entry's profile id / port
    std::string detail;    // "COM3  115200 8N1", the port's description, or settings + time
    std::string tags;      // "[default,kernel]", "USB 0403:6015", "not plugged in"
    std::string profileId; // profile, or recent entry made with a profile
    std::string port;      // "COM3"
    config::RecentEntry recent; // for Kind::Recent
    bool present = true;        // the port is plugged in now
};

enum class ActionKind
{
    None,          // keep running (redraw)
    Open,          // selected item
    QuickOpen,     // filter text is COM5[:baud[:frame]]
    NewProfile,    // Ctrl+N (pre-filled from the selected port or recent entry, or the filter)
    EditProfile,   // Ctrl+E / F2 on a profile
    SaveAsProfile, // Ctrl+S on a port or a recent entry: new profile pre-filled from it
    DeleteProfile, // Delete then y
    Quit,          // Esc / Ctrl+C
};

struct Action
{
    ActionKind kind = ActionKind::None;
    const Item *item = nullptr; // Open / EditProfile / SaveAsProfile / DeleteProfile (and NewProfile: selection)
    std::string text;           // QuickOpen target
    std::string rest;           // keys typed after the one that triggered the action (type-ahead)
};

class PickerModel
{
public:
    void SetData(const std::vector<config::Profile> &profiles, const std::vector<serial::PortInfo> &ports,
                 const std::vector<config::RecentEntry> &recent);
    // New port list (hot plug), keeping the rest and the selection. Returns true when it changed.
    bool SetPorts(const std::vector<serial::PortInfo> &ports);

    // Feeds keys as they come from the console in VT input mode (UTF-8; arrows as ESC [ A ...).
    // Returns the first action that leaves the picker loop; keys after it are in Action::rest.
    Action Feed(std::string_view keys);

    const std::string &Filter() const { return filter_; }
    const std::vector<const Item *> &Visible() const { return visible_; }
    int Selected() const { return selected_; } // index into Visible(), -1 when empty
    const Item *SelectedItem() const;
    bool ConfirmingDelete() const { return confirmDelete_; }
    const std::string &Status() const { return status_; }
    void SetStatus(std::string s) { status_ = std::move(s); }
    // True when Enter would open the filter text as a port: "COM5:115200", or "COM5" with no match.
    bool FilterIsQuickTarget() const;
    void SetPageSize(int rows) { pageSize_ = rows > 1 ? rows : 1; }

private:
    void Rebuild();
    void Refilter();
    void Move(int delta);
    Action Key(std::string_view key);
    std::string SelectionKey() const;

    std::vector<config::Profile> profiles_;
    std::vector<serial::PortInfo> ports_;
    std::vector<config::RecentEntry> recent_;
    std::vector<Item> items_;
    std::vector<const Item *> visible_;
    std::string filter_;
    int selected_ = -1;
    int pageSize_ = 10;
    bool confirmDelete_ = false;
    std::string status_;
};

// Splits a key buffer into keys: one UTF-8 character, or one escape sequence (CSI / SS3).
// A lone ESC at the end of the buffer is the Esc key.
std::vector<std::string> SplitKeys(std::string_view keys);

// Case-insensitive "all words appear" match of the filter against the item's text.
bool Matches(const Item &item, std::string_view filter);

} // namespace winserial::picker
