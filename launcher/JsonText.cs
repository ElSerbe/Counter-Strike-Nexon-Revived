using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;

namespace CsnzLauncher
{
    // A JSON file changed in place: only what's set, added or removed is written, and the rest of the text (its // comments,
    // its order, settings nobody here knows) stays as its author left it. For the editor of mod.json (ModEditor.cs, #286).
    // A path is the names and numbers down to a value: "weapons", 0, "gun", "damage".
    public class JsonText
    {
        public class Node
        {
            public char Kind; // { [ " or v (a number, true, false, null)
            public int Start, End;
            public List<Item> Items = new List<Item>();
        }
        public class Item
        {
            public string Key; // null in a list
            public int Start;  // of its key, or of the value in a list
            public Node Value;
        }

        public string Text { get; private set; }
        public Node Root { get; private set; }
        readonly string nl;

        public JsonText(string text)
        {
            nl = text.Contains("\r\n") || !text.Contains("\n") ? "\r\n" : "\n";
            Change(text);
        }

        void Change(string text)
        {
            int i = 0;
            var root = Read(text, ref i, 0);
            Skip(text, ref i);
            if (i < text.Length)
                throw Wrong(text, i);
            Text = text;
            Root = root;
        }

        // ---- reading
        static Exception Wrong(string s, int i) =>
            new FormatException(Lang.F("There's a mistake in the text, in line {0}.", s.Take(Math.Min(i, s.Length)).Count(c => c == '\n') + 1));

        static void Skip(string s, ref int i)
        {
            while (i < s.Length)
                if (char.IsWhiteSpace(s[i]))
                    i++;
                else if (s[i] == '/' && i + 1 < s.Length && s[i + 1] == '/')
                    while (i < s.Length && s[i] != '\n')
                        i++;
                else
                    return;
        }

        static void ReadString(string s, ref int i)
        {
            int from = i++;
            while (i < s.Length && s[i] != '"' && s[i] != '\n')
                i += s[i] == '\\' ? 2 : 1;
            if (i >= s.Length || s[i] != '"')
                throw Wrong(s, from);
            i++;
        }

        static Node Read(string s, ref int i, int depth)
        {
            Skip(s, ref i);
            if (i >= s.Length || depth > 60)
                throw Wrong(s, i);
            var n = new Node { Start = i, Kind = s[i] };
            if (s[i] == '"')
                ReadString(s, ref i);
            else if (s[i] == '{' || s[i] == '[')
            {
                char end = s[i] == '{' ? '}' : ']';
                i++;
                Skip(s, ref i);
                while (i >= s.Length || s[i] != end)
                {
                    if (i >= s.Length)
                        throw Wrong(s, i);
                    var item = new Item { Start = i };
                    if (end == '}')
                    {
                        if (s[i] != '"')
                            throw Wrong(s, i);
                        ReadString(s, ref i);
                        item.Key = MiniJson.Parse(s.Substring(item.Start, i - item.Start)) as string;
                        Skip(s, ref i);
                        if (i >= s.Length || s[i++] != ':')
                            throw Wrong(s, i - 1);
                    }
                    item.Value = Read(s, ref i, depth + 1);
                    n.Items.Add(item);
                    Skip(s, ref i);
                    if (i < s.Length && s[i] == ',')
                    {
                        i++;
                        Skip(s, ref i);
                        if (i < s.Length && s[i] == end) // (a comma too many: the game's reader doesn't take it)
                            throw Wrong(s, i);
                    }
                    else if (i < s.Length && s[i] != end)
                        throw Wrong(s, i);
                }
                i++;
            }
            else
            {
                n.Kind = 'v';
                while (i < s.Length && (char.IsLetterOrDigit(s[i]) || "+-.".IndexOf(s[i]) >= 0))
                    i++;
                var word = s.Substring(n.Start, i - n.Start);
                if (word != "true" && word != "false" && word != "null" && !(word.Length > 0 && !char.IsLetter(word[0]) &&
                    double.TryParse(word, NumberStyles.Float, CultureInfo.InvariantCulture, out _)))
                    throw Wrong(s, n.Start);
            }
            n.End = i;
            return n;
        }

        static Item Child(Node n, object step) => n == null ? null :
            step is int k ? n.Kind == '[' && k >= 0 && k < n.Items.Count ? n.Items[k] : null :
            n.Kind == '{' ? n.Items.LastOrDefault(x => x.Key == (string)step) : null; // (twice the same name: the last one counts)

        public Node Find(params object[] path) => path.Aggregate(Root, (n, step) => Child(n, step)?.Value);
        public string Raw(params object[] path) => Find(path) is Node n ? Text.Substring(n.Start, n.End - n.Start) : null;
        // its value as MiniJson gives it, null when it isn't there
        public object Value(params object[] path) => Find(path) is Node n ? Plain(n) : null;
        object Plain(Node n)
        {
            if (n.Kind == '{')
            {
                var d = new Dictionary<string, object>();
                foreach (var i in n.Items)
                    d[i.Key] = Plain(i.Value);
                return d;
            }
            return n.Kind == '[' ? n.Items.Select(i => Plain(i.Value)).ToList() : MiniJson.Parse(Text.Substring(n.Start, n.End - n.Start));
        }
        public int Count(params object[] path) => Find(path)?.Items.Count ?? 0;

        // ---- changing
        public void Set(string json, params object[] path)
        {
            Check(json);
            var n = Find(path);
            if (n != null)
            {
                Change(Text.Substring(0, n.Start) + json + Text.Substring(n.End));
                return;
            }
            var up = path.Take(path.Length - 1).ToArray();
            var name = path[path.Length - 1] as string ?? throw new ArgumentException("no such place in the list");
            if (Find(up)?.Kind != '{')
                Set("{}", up);
            Insert(Find(up), MiniJson.Serialize(name) + ": " + json);
        }

        public void Add(string json, params object[] list)
        {
            Check(json);
            if (Find(list)?.Kind != '[')
                Set("[]", list);
            Insert(Find(list), json);
        }

        static void Check(string json)
        {
            int i = 0;
            Read(json, ref i, 0);
            Skip(json, ref i);
            if (i < json.Length)
                throw Wrong(json, i);
        }

        string IndentAt(int at)
        {
            int line = at == 0 ? 0 : Text.LastIndexOf('\n', at - 1) + 1, i = line;
            while (i < Text.Length && (Text[i] == ' ' || Text[i] == '\t'))
                i++;
            return Text.Substring(line, i - line);
        }

        static bool OwnLine(string s, int at)
        {
            while (at > 0 && (s[at - 1] == ' ' || s[at - 1] == '\t'))
                at--;
            return at == 0 || s[at - 1] == '\n';
        }

        // a comment after that place, in the same line: where it ends (or the same place)
        static int AfterComment(string s, int at)
        {
            int i = at;
            while (i < s.Length && (s[i] == ' ' || s[i] == '\t'))
                i++;
            if (i + 1 >= s.Length || s[i] != '/' || s[i + 1] != '/')
                return at;
            while (i < s.Length && s[i] != '\n' && s[i] != '\r')
                i++;
            return i;
        }

        void Insert(Node into, string json)
        {
            if (into.Items.Count == 0)
            {
                // (what may be inside is a comment: it stays, above)
                var inside = Text.Substring(into.Start + 1, into.End - into.Start - 2);
                bool lines = into == Root || json.Contains("\n") || inside.Contains("//") || into.Kind == '[';
                var under = IndentAt(into.Start);
                Change(Text.Substring(0, into.Start + 1) + (lines ? inside.TrimEnd() + nl + under + "  " + Under(json, under + "  ") + nl + under : " " + json + " ") + Text.Substring(into.End - 1));
                return;
            }
            var last = into.Items[into.Items.Count - 1];
            int end = last.Value.End;
            bool own = OwnLine(Text, last.Start);
            if (!own && !json.Contains("\n") && AfterComment(Text, end) == end)
            {
                Change(Text.Substring(0, end) + ", " + json + Text.Substring(end));
                return;
            }
            var indent = own ? IndentAt(last.Start) : IndentAt(into.Start) + "  ";
            int tail = AfterComment(Text, end);
            var rest = Text.Substring(tail);
            if (!rest.StartsWith("\n") && !rest.StartsWith("\r")) // the bracket is in the same line
                rest = nl + IndentAt(into.Start) + rest.TrimStart(' ', '\t');
            Change(Text.Substring(0, end) + "," + Text.Substring(end, tail - end) + nl + indent + Under(json, indent) + rest);
        }

        // some lines of JSON, written from the left, at that indentation
        string Under(string json, string indent) => json.Replace("\r\n", "\n").Replace("\n", nl + indent);

        // what it's written like, from the left: to put it somewhere else
        public string Copy(params object[] path)
        {
            var raw = Raw(path)?.Replace("\r\n", "\n");
            var indent = raw == null ? "" : IndentAt(Find(path).Start);
            return indent.Length == 0 ? raw : raw.Replace("\n" + indent, "\n");
        }

        public void Remove(params object[] path)
        {
            var up = Find(path.Take(path.Length - 1).ToArray());
            var item = Child(up, path[path.Length - 1]);
            if (item == null)
                return;
            int k = up.Items.IndexOf(item), start = item.Start, end = item.Value.End;
            var cut = new List<(int From, int To)>();
            int after = end;
            Skip(Text, ref after);
            if (Text[after] == ',')
            {
                if (after == end)
                    end = after + 1;
                else
                    cut.Add((after, after + 1));
            }
            else if (k > 0)
            {
                int comma = up.Items[k - 1].Value.End;
                Skip(Text, ref comma);
                cut.Add((comma, comma + 1));
            }
            int tail = AfterComment(Text, end), stop = tail;
            while (stop < Text.Length && (Text[stop] == ' ' || Text[stop] == '\t' || Text[stop] == '\r'))
                stop++;
            if (OwnLine(Text, start) && stop < Text.Length && Text[stop] == '\n') // whole lines, with what's said of it
            {
                end = stop + 1;
                start = Text.LastIndexOf('\n', Math.Max(0, start - 1)) + 1;
                while (up.Kind == '[' && start > 0)
                {
                    int line = start < 2 ? 0 : Text.LastIndexOf('\n', start - 2) + 1;
                    if (!Text.Substring(line, start - line).TrimStart().StartsWith("//"))
                        break;
                    start = line;
                }
            }
            else
                while (end < Text.Length && Text[end] == ' ' && start > 0 && char.IsWhiteSpace(Text[start - 1]))
                    end++;
            cut.Add((start, end));
            var text = Text;
            foreach (var (from, to) in cut.OrderByDescending(c => c.From))
                text = text.Substring(0, from) + text.Substring(to);
            Change(text);
        }
    }
}
