// botassist: orders to the AI players in ordinary words. Included by botassist.cpp.
//
// "follow me", "cubridme", "stay here please", "Ivan, come here": what one writes in the chat anyway, in the launcher's languages.
// A whole sentence of the list, or one of two words or more with something after it that goes with an order: a chat that only mentions the words orders
// nothing. A bot's name before or after it: that one alone. The idea is Loner-Strike's (https://github.com/jamesontucker/Loner-Strike),
// the code and the lists are ours. (This file has a BOM: the compiler reads the others as the PC's own code page.)
static const wchar_t* const OW_FOLLOW =
    L"follow me|come with me|come here|come to me|on me|to me|with me|stick with me|stick together|stay with me|stay close|regroup|group up|get back here|fall back|"
    L"sígueme|seguidme|síganme|ven|venid|vengan|ven conmigo|venid conmigo|vengan conmigo|ven aquí|venid aquí|vengan aquí|conmigo|a mí|todos conmigo|reagrupaos|reagrúpense|quédate conmigo|quedaos conmigo|quédense conmigo|retirada|"
    L"за мной|все за мной|следуй за мной|следуйте за мной|иди за мной|идите за мной|ко мне|все ко мне|сюда|иди сюда|идите сюда|держись рядом|держитесь рядом|отступаем|"
    L"theo tôi|đi theo tôi|theo tao|đi theo tao|lại đây|tập hợp|rút lui|"
    L"跟我来|跟着我|跟我走|跟上|跟紧我|过来|到我这来|集合|撤退|"
    L"ついてきて|ついて来て|ついてこい|ついて来い|こっちに来て|こっち来て|こっちへ来い|集合|集まれ|集まって|"
    L"따라와|나 따라와|날 따라와|나를 따라와|따라오세요|이리 와|이리와|모여|집합|"
    L"za mano|vsi za mano|sledi mi|sledite mi|pridi sem|pridite sem|k meni|pridi z mano|pridite z mano|umik";
static const wchar_t* const OW_ESCORT =
    L"cover me|protect me|guard me|defend me|watch my back|back me up|"
    L"cúbreme|cubridme|cúbranme|protégeme|protegedme|protéjanme|defiéndeme|defendedme|defiéndanme|cúbreme la espalda|cubridme la espalda|cubridme las espaldas|"
    L"прикрой|прикройте|прикрой меня|прикройте меня|защищай меня|защищайте меня|прикрой спину|прикройте спину|"
    L"yểm trợ|yểm trợ tôi|che cho tôi|bảo vệ tôi|"
    L"掩护我|保护我|掩护|"
    L"援護して|援護しろ|援護頼む|守って|カバーして|"
    L"엄호해|엄호해줘|엄호|나를 엄호해|지켜줘|"
    L"krij me|krijte me|varuj me|varujte me|pazi mi hrbet";
static const wchar_t* const OW_HOLD =
    L"stay here|stay there|hold here|hold position|hold this position|hold the position|hold your position|hold your positions|wait here|stop here|stay put|dont move|stand still|defend here|get in position|stop|wait|"
    L"quédate aquí|quedaos aquí|quédense aquí|quédate ahí|quedaos ahí|quieto|quietos|espera aquí|esperad aquí|esperen aquí|espera|esperad|esperen|no te muevas|no os mováis|no se muevan|mantén la posición|mantened la posición|mantengan la posición|defiende aquí|defended aquí|defiendan aquí|aguanta aquí|aguantad aquí|aguanten aquí|"
    L"стой|стойте|стой здесь|стойте здесь|стой тут|стойте тут|жди|ждите|жди здесь|ждите здесь|оставайся здесь|оставайтесь здесь|держи позицию|держите позицию|не двигайся|не двигайтесь|"
    L"ở lại đây|đứng yên|đứng lại|giữ vị trí|chờ ở đây|đợi ở đây|"
    L"待在这里|待在这儿|守在这里|守住这里|守住|别动|不要动|原地待命|在这里等|等在这里|"
    L"ここで待って|ここで待て|ここにいて|待って|待て|動くな|動かないで|待機|その場で待機|"
    L"여기 있어|여기서 기다려|기다려|멈춰|움직이지 마|움직이지마|위치 사수|대기|"
    L"ostani tukaj|ostanite tukaj|čakaj|čakajte|čakaj tukaj|čakajte tukaj|stoj|stojte|ne premikaj se|ne premikajte se|drži položaj|držite položaj";
static const wchar_t* const OW_FREE =
    L"go|go go|go go go|go ahead|attack|charge|advance|move out|push|spread out|split up|take point|storm the front|do what you want|do your thing|you are free|stop following me|dont follow me|"
    L"adelante|ataca|atacad|ataquen|avanza|avanzad|avancen|a por ellos|al ataque|separaos|sepárense|dispersaos|dispérsense|haz lo que quieras|haced lo que queráis|hagan lo que quieran|deja de seguirme|dejad de seguirme|dejen de seguirme|no me sigas|no me sigáis|no me sigan|"
    L"вперед|атакуй|атакуйте|в атаку|рассредоточиться|рассредоточьтесь|делай что хочешь|делайте что хотите|не ходи за мной|не ходите за мной|"
    L"tấn công|tiến lên|xông lên|tản ra|đừng theo tôi|"
    L"进攻|冲|冲啊|冲锋|前进|散开|自由行动|别跟着我|不要跟着我|"
    L"攻撃|攻撃しろ|突撃|進め|行け|散開|自由に動いて|自由行動|ついてこないで|"
    L"공격|공격해|돌격|전진|흩어져|자유롭게|자유 행동|따라오지 마|따라오지마|"
    L"naprej|napad|napadi|napadite|v napad|razkropite se|razdelite se|delajte po svoje|ne sledi mi|ne sledite mi";
// said along with an order, before or after it
static const wchar_t* const OW_AROUND =
    L"please|pls|plz|guys|team|everyone|everybody|all|bots|bot|you|hey|ok|okay|now|por favor|porfa|chicos|equipo|todos|todo el mundo|oye|eh|ahora|vale|пожалуйста|ребята|команда|все|эй|боты|"
    L"mọi người|anh em|nhé|làm ơn|大家|所有人|请|吧|みんな|お願い|ください|모두|다들|제발|prosim|fantje|ekipa|vsi|hej|and|y|e|и|và|in";

// what may come after an order of two words or more: "hold this position until I come"
static const wchar_t* const OW_THEN = L"until|till|while|for|and|to|into|over|here|there|with|hasta|mientras|y|aquí|ahí|al|a|por|пока|до|и|туда|cho|đến|tại|dokler|do|v";

// lower case, no accents, no signs, one space between words: the lists and what is said are compared like that
static std::wstring OwPlain(const std::wstring& in)
{
    if (in.empty())
        return in;
    std::wstring low = in;
    CharLowerBuffW(&low[0], (DWORD)low.size());
    int n = FoldStringW(MAP_COMPOSITE, low.c_str(), (int)low.size(), nullptr, 0);
    if (n > 0)
    {
        std::wstring parts(n, 0);
        FoldStringW(MAP_COMPOSITE, low.c_str(), (int)low.size(), &parts[0], n);
        low.swap(parts);
    }
    std::wstring out;
    for (wchar_t ch : low)
    {
        if ((ch >= 0x300 && ch <= 0x36f) || ch == 0x3099 || ch == L'\'' || ch == 0x2019)
            continue; // (an accent; don't = dont)
        if (ch == 0x111)
            ch = L'd';
        if (IsCharAlphaNumericW(ch) || ch > 0x2e80)
        {
            if (ch >= 0x3000 && ch <= 0x303f)
                ch = L' '; // (the signs of Chinese and Japanese)
            else if (ch >= 0xff00 && ch <= 0xff0f)
                ch = L' ';
        }
        else
            ch = L' ';
        if (ch != L' ' || (!out.empty() && out.back() != L' '))
            out += ch;
    }
    while (!out.empty() && out.back() == L' ')
        out.pop_back();
    return out;
}

static std::wstring OwWide(const char* s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n > 1 ? n - 1 : 0, 0);
    if (n > 1)
        MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

static std::vector<std::wstring> OwList(const wchar_t* text)
{
    std::vector<std::wstring> out;
    for (const wchar_t* p = text; *p;)
    {
        const wchar_t* e = wcschr(p, L'|');
        std::wstring one = OwPlain(e ? std::wstring(p, e) : std::wstring(p));
        if (!one.empty())
            out.push_back(one);
        p = e ? e + 1 : p + wcslen(p);
    }
    return out;
}

// (writing without spaces: Chinese, Japanese)
static bool OwNoSpaces(const std::wstring& s) { return !s.empty() && s[0] > 0x2e80 && !(s[0] >= 0xac00 && s[0] <= 0xd7af) && !(s[0] >= 0x1100 && s[0] <= 0x11ff); }

// `word` at the start (or the end) of `text`, as whole words: taken away
static bool OwTake(std::wstring& text, const std::wstring& word, bool end)
{
    if (word.empty() || text.size() < word.size())
        return false;
    size_t at = end ? text.size() - word.size() : 0;
    if (text.compare(at, word.size(), word) != 0)
        return false;
    bool whole = text.size() == word.size() || OwNoSpaces(word) || text[end ? at - 1 : word.size()] == L' ';
    if (!whole)
        return false;
    text.erase(at, word.size());
    while (!text.empty() && text.back() == L' ')
        text.pop_back();
    while (!text.empty() && text[0] == L' ')
        text.erase(0, 1);
    return true;
}

// what a sentence orders, and the names in it (indexes of `names`): -1 for nothing
static int OwOrder(const char* said, const std::vector<std::string>& names, std::vector<int>& to)
{
    static std::vector<std::wstring> lists[4], around, then;
    if (around.empty())
    {
        around = OwList(OW_AROUND);
        then = OwList(OW_THEN);
        const wchar_t* texts[4] = { OW_FOLLOW, OW_ESCORT, OW_HOLD, OW_FREE };
        for (int i = 0; i < 4; i++)
            lists[i] = OwList(texts[i]);
    }
    static const int ORDERS[4] = { ORDER_FOLLOW, ORDER_ESCORT, ORDER_HOLD, ORDER_INDEPENDENT };
    to.clear();
    if (!said || !*said || strlen(said) > 120)
        return -1;
    std::wstring text = OwPlain(OwWide(said));
    std::vector<std::wstring> plain;
    for (auto& n : names)
        plain.push_back(OwPlain(OwWide(n.c_str())));
    auto match = [&](const std::wstring& t) {
        for (int i = 0; i < 4; i++)
            for (auto& p : lists[i])
                if (t == p)
                    return ORDERS[i];
        return -1;
    };
    for (int step = 0; step < 12; step++)
    {
        int whole = match(text);
        if (whole >= 0)
            return whole;
        bool took = false;
        for (int end = 0; end < 2 && !took; end++)
        {
            for (size_t i = 0; i < plain.size() && !took; i++)
                if ((plain[i].size() > 1 || OwNoSpaces(plain[i])) && OwTake(text, plain[i], end != 0))
                {
                    to.push_back((int)i);
                    took = true;
                }
            for (size_t i = 0; i < around.size() && !took; i++)
                took = OwTake(text, around[i], end != 0);
        }
        if (!took)
            break;
    }
    for (int i = 0; i < 4; i++)
        for (auto& p : lists[i])
            if (p.find(L' ') != std::wstring::npos && text.size() > p.size() && text[p.size()] == L' ' && text.compare(0, p.size(), p) == 0)
            {
                size_t from = p.size() + 1, to = text.find(L' ', from);
                std::wstring next = text.substr(from, to == std::wstring::npos ? to : to - from);
                if (std::find(then.begin(), then.end(), next) != then.end())
                    return ORDERS[i];
            }
    return -1;
}
