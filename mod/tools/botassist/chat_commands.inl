// ---------------------------------------------------------------- the lobby's chat commands typed in a match
// The server's chat commands (/addpoints, /additem, /addallitems, /redeem, /help...) are read from the lobby's chat
// (CChannelManager::OnCommandHandler). In a match the chat is the game's own (say / say_team to mp.dll), which never
// reaches the server: typed there they went out as plain chat, "the commands don't work" (reports 2026-11-27..29).
// botassist sends a "/..." line the player says to the server, POST /api/chatcommand {"text":"..."}; the server runs it
// for this PC's account and answers {"handled":bool,"lines":[...]}, the notices it gave, shown here in the game's chat.
// A command isn't said to everyone; anything the server doesn't know stays plain chat. Only the hosting player's lines
// (client 1, this PC): someone else's in an online match would run on this PC's account.

static std::string JsonUnescape(const std::string& s, size_t& i)
{
    // s[i] is the opening quote; leaves i on the closing one
    std::string out;
    for (i++; i < s.size() && s[i] != '"'; i++)
    {
        if (s[i] != '\\' || i + 1 >= s.size())
        {
            out += s[i];
            continue;
        }
        char e = s[++i];
        if (e == 'n')
            out += ' ';
        else if (e == 't')
            out += ' ';
        else if (e == 'u' && i + 4 < s.size())
        {
            int code = (int)strtol(s.substr(i + 1, 4).c_str(), nullptr, 16);
            out += code < 0x80 ? (char)code : '?';
            i += 4;
        }
        else if (e != 'r')
            out += e;
    }
    return out;
}

static std::vector<std::string> JsonStrings(const std::string& obj, const char* key)
{
    std::vector<std::string> out;
    std::string k = std::string("\"") + key + "\":[";
    size_t i = obj.find(k);
    if (i == std::string::npos)
        return out;
    for (i += k.size(); i < obj.size() && obj[i] != ']'; i++)
        if (obj[i] == '"')
            out.push_back(JsonUnescape(obj, i));
    return out;
}

static std::vector<std::string> TrPieces(const std::string& text, size_t room, int letters); // translation.inl

static void ChatTell(void* player, const std::string& line)
{
    // the game's chat holds 127 bytes a message: longer lines go in pieces, joined again where they're seen (translation.inl)
    auto pieces = TrPieces(line, 110, 0);
    for (size_t i = 0; i < pieces.size(); i++)
        ShPrintAs(player, 3 /* HUD_PRINTTALK */, (pieces[i] + (i + 1 < pieces.size() ? "\x1f\n" : "\n")).c_str());
}

static bool VcChat(void* player, const std::string& text); // view_options.inl

// true: the line was a server command (done here, not said to everyone)
static bool ChatCommandInMatch(void* player, const char* said)
{
    std::string text = said ? said : "";
    while (!text.empty() && (text[0] == ' ' || text[0] == '"'))
        text.erase(0, 1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '"'))
        text.pop_back();
    if (text.size() < 2 || text[0] != '/' || text.size() > 400)
        return false;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    if (!entOf || entOf(1) != player)
        return false;
    if (VcChat(player, text)) // view_options.inl: this PC's own
        return true;
    std::string body = "{\"text\":\"";
    for (char ch : text)
    {
        if (ch == '"' || ch == '\\')
            body += '\\';
        if ((unsigned char)ch >= 0x20)
            body += ch;
    }
    body += "\"}";
    std::string reply;
    if (!HttpPost(L"/api/chatcommand", body.c_str(), &reply))
    {
        Log("chat command '%s': the server didn't answer", text.c_str());
        return false;
    }
    bool handled = reply.find("\"handled\":true") != std::string::npos;
    std::vector<std::string> lines = JsonStrings(reply, "lines");
    Log("chat command '%s': %s, %d lines", text.c_str(), handled ? "done by the server" : "not a command", (int)lines.size());
    if (!handled)
        return false;
    if (lines.empty())
        ChatTell(player, "Done: " + text);
    for (auto& l : lines)
        ChatTell(player, l);
    return true;
}
