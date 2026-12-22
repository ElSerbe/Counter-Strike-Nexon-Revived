// CSNZ Revived launcher: a small JSON reader and writer of its own.
// It used System.Web's JavaScriptSerializer, which on some PCs fails before it reads anything ("The type initializer
// for 'System.Web.Util.Utf16StringValidator' threw an exception": it reads ASP.NET settings from the PC's .NET
// configuration), so Play, Unpatch and the update check all stopped there (issue #199). This one needs nothing but
// the base library and reads and writes what the launcher uses: objects as Dictionary<string, object>, arrays as
// ArrayList (object[] at the top), numbers as int, long or double, true/false/null, and public fields and settable
// properties of the launcher's own classes (strings, numbers, bools, enums, DateTime, lists, nested classes).
// DateTime is written the way JavaScriptSerializer did ("\/Date(ms)\/"), so files it saved still load.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Reflection;
using System.Text;

namespace CsnzLauncher
{
    public static class MiniJson
    {
        // ---------------------------------------------------------------- reading
        public static object Parse(string text)
        {
            int i = 0;
            var v = Value(text ?? "", ref i);
            Space(text, ref i);
            if (i < text.Length)
                throw new FormatException("JSON: unexpected text at " + i);
            return v;
        }

        public static T Deserialize<T>(string text) => (T)Convert(Parse(text), typeof(T));

        // one of the mod's own files. A damaged one (all zeros after a power cut, #284) said only "JSON: unexpected '": it's
        // named, with what puts it right
        public static T File<T>(string path)
        {
            var text = System.IO.File.ReadAllText(path, Encoding.UTF8);
            try { return Deserialize<T>(text); }
            catch (Exception e) when (e is FormatException || e is InvalidCastException)
            {
                throw new Exception(Lang.T("This file of the mod is damaged:") + "\n" + path + "\n\n" +
                                    Lang.T("Download the mod again from its page and unpack it over this one: your accounts, settings and progress stay."), e);
            }
        }

        static void Space(string s, ref int i)
        {
            while (i < s.Length && char.IsWhiteSpace(s[i]))
                i++;
        }

        static object Value(string s, ref int i)
        {
            Space(s, ref i);
            if (i >= s.Length)
                throw new FormatException("JSON: unexpected end");
            char c = s[i];
            if (c == '{')
            {
                var d = new Dictionary<string, object>();
                i++;
                Space(s, ref i);
                if (i < s.Length && s[i] == '}')
                {
                    i++;
                    return d;
                }
                while (true)
                {
                    Space(s, ref i);
                    if (i >= s.Length || s[i] != '"')
                        throw new FormatException("JSON: a name expected at " + i);
                    string key = Str(s, ref i);
                    Space(s, ref i);
                    if (i >= s.Length || s[i] != ':')
                        throw new FormatException("JSON: ':' expected at " + i);
                    i++;
                    d[key] = Value(s, ref i);
                    Space(s, ref i);
                    if (i < s.Length && s[i] == ',')
                    {
                        i++;
                        continue;
                    }
                    if (i < s.Length && s[i] == '}')
                    {
                        i++;
                        return d;
                    }
                    throw new FormatException("JSON: ',' or '}' expected at " + i);
                }
            }
            if (c == '[')
            {
                var a = new ArrayList();
                i++;
                Space(s, ref i);
                if (i < s.Length && s[i] == ']')
                {
                    i++;
                    return a;
                }
                while (true)
                {
                    a.Add(Value(s, ref i));
                    Space(s, ref i);
                    if (i < s.Length && s[i] == ',')
                    {
                        i++;
                        continue;
                    }
                    if (i < s.Length && s[i] == ']')
                    {
                        i++;
                        return a;
                    }
                    throw new FormatException("JSON: ',' or ']' expected at " + i);
                }
            }
            if (c == '"')
                return Str(s, ref i);
            if (string.CompareOrdinal(s, i, "true", 0, 4) == 0)
            {
                i += 4;
                return true;
            }
            if (string.CompareOrdinal(s, i, "false", 0, 5) == 0)
            {
                i += 5;
                return false;
            }
            if (string.CompareOrdinal(s, i, "null", 0, 4) == 0)
            {
                i += 4;
                return null;
            }
            int start = i;
            while (i < s.Length && "+-0123456789.eE".IndexOf(s[i]) >= 0)
                i++;
            if (i == start)
                throw new FormatException("JSON: unexpected " + (c < ' ' ? "character " + (int)c : "'" + c + "'") + " at " + i);
            string num = s.Substring(start, i - start);
            if (num.IndexOfAny(new[] { '.', 'e', 'E' }) < 0)
            {
                if (int.TryParse(num, NumberStyles.Integer, CultureInfo.InvariantCulture, out int n))
                    return n;
                if (long.TryParse(num, NumberStyles.Integer, CultureInfo.InvariantCulture, out long l))
                    return l;
            }
            return double.Parse(num, NumberStyles.Float, CultureInfo.InvariantCulture);
        }

        static string Str(string s, ref int i)
        {
            var sb = new StringBuilder();
            i++; // the opening quote
            while (i < s.Length)
            {
                char c = s[i++];
                if (c == '"')
                    return sb.ToString();
                if (c != '\\')
                {
                    sb.Append(c);
                    continue;
                }
                if (i >= s.Length)
                    break;
                char e = s[i++];
                switch (e)
                {
                    case 'n': sb.Append('\n'); break;
                    case 'r': sb.Append('\r'); break;
                    case 't': sb.Append('\t'); break;
                    case 'b': sb.Append('\b'); break;
                    case 'f': sb.Append('\f'); break;
                    case 'u':
                        if (i + 4 > s.Length)
                            throw new FormatException("JSON: a short \\u escape");
                        sb.Append((char)System.Convert.ToInt32(s.Substring(i, 4), 16));
                        i += 4;
                        break;
                    default: sb.Append(e); break; // \" \\ \/
                }
            }
            throw new FormatException("JSON: a string without its end");
        }

        // a parsed value as the given type
        static object Convert(object v, Type t)
        {
            if (t == typeof(object))
                return v;
            var nullable = Nullable.GetUnderlyingType(t);
            if (v == null)
                return t.IsValueType && nullable == null ? Activator.CreateInstance(t) : null;
            if (nullable != null)
                t = nullable;
            if (t.IsInstanceOfType(v) && !(v is ArrayList))
                return v;
            if (t == typeof(string))
                return v is string ? v : System.Convert.ToString(v, CultureInfo.InvariantCulture);
            if (t.IsEnum)
                return v is string es ? Enum.Parse(t, es, true) : Enum.ToObject(t, System.Convert.ToInt64(v, CultureInfo.InvariantCulture));
            if (t == typeof(DateTime))
                return ParseDate(v as string);
            if (t.IsPrimitive || t == typeof(decimal))
                return System.Convert.ChangeType(v, t, CultureInfo.InvariantCulture);
            if (v is ArrayList list)
            {
                if (t.IsArray)
                {
                    var et = t.GetElementType();
                    var arr = Array.CreateInstance(et, list.Count);
                    for (int k = 0; k < list.Count; k++)
                        arr.SetValue(Convert(list[k], et), k);
                    return arr;
                }
                if (t.IsGenericType && typeof(IList).IsAssignableFrom(t))
                {
                    var et = t.GetGenericArguments()[0];
                    var l = (IList)Activator.CreateInstance(t);
                    foreach (var x in list)
                        l.Add(Convert(x, et));
                    return l;
                }
                if (t.IsAssignableFrom(typeof(ArrayList)))
                    return list;
                throw new FormatException("JSON: an array for " + t.Name);
            }
            if (v is Dictionary<string, object> d)
            {
                if (t.IsAssignableFrom(typeof(Dictionary<string, object>)))
                    return d;
                var o = Activator.CreateInstance(t, true);
                foreach (var kv in d)
                {
                    var f = t.GetField(kv.Key, BindingFlags.Public | BindingFlags.Instance);
                    if (f != null && !f.IsInitOnly)
                    {
                        f.SetValue(o, Convert(kv.Value, f.FieldType));
                        continue;
                    }
                    var p = t.GetProperty(kv.Key, BindingFlags.Public | BindingFlags.Instance);
                    if (p != null && p.CanWrite && p.GetIndexParameters().Length == 0)
                        p.SetValue(o, Convert(kv.Value, p.PropertyType));
                }
                return o;
            }
            return System.Convert.ChangeType(v, t, CultureInfo.InvariantCulture);
        }

        // "\/Date(1765584000000)\/" (JavaScriptSerializer's form, UTC) or an ISO date
        static DateTime ParseDate(string s)
        {
            if (string.IsNullOrEmpty(s))
                return default;
            if (s.StartsWith("/Date(") || s.StartsWith("\\/Date("))
            {
                int a = s.IndexOf('(') + 1, b = s.IndexOfAny(new[] { ')', '+', '-' }, a + 1);
                if (b > a && long.TryParse(s.Substring(a, b - a), out long ms))
                    return new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(ms).ToLocalTime();
            }
            return DateTime.TryParse(s, CultureInfo.InvariantCulture, DateTimeStyles.AdjustToUniversal | DateTimeStyles.AssumeUniversal, out var d)
                ? d.ToLocalTime() : default;
        }

        // ---------------------------------------------------------------- writing
        public static string Serialize(object o)
        {
            var sb = new StringBuilder();
            Write(sb, o);
            return sb.ToString();
        }

        static void Write(StringBuilder sb, object o)
        {
            switch (o)
            {
                case null: sb.Append("null"); return;
                case string s: WriteString(sb, s); return;
                case bool b: sb.Append(b ? "true" : "false"); return;
                case char ch: WriteString(sb, ch.ToString()); return;
                case DateTime dt:
                    long ms = (long)(dt.ToUniversalTime() - new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc)).TotalMilliseconds;
                    sb.Append("\"\\/Date(").Append(ms.ToString(CultureInfo.InvariantCulture)).Append(")\\/\"");
                    return;
                case Enum e: sb.Append(System.Convert.ToInt64(e).ToString(CultureInfo.InvariantCulture)); return;
                case float f: sb.Append(f.ToString("R", CultureInfo.InvariantCulture)); return;
                case double d: sb.Append(d.ToString("R", CultureInfo.InvariantCulture)); return;
                case decimal m: sb.Append(m.ToString(CultureInfo.InvariantCulture)); return;
                case IDictionary dict:
                    sb.Append('{');
                    bool first = true;
                    foreach (DictionaryEntry kv in dict)
                    {
                        if (!first) sb.Append(',');
                        first = false;
                        WriteString(sb, System.Convert.ToString(kv.Key, CultureInfo.InvariantCulture));
                        sb.Append(':');
                        Write(sb, kv.Value);
                    }
                    sb.Append('}');
                    return;
                case IEnumerable seq:
                    sb.Append('[');
                    bool firstItem = true;
                    foreach (var x in seq)
                    {
                        if (!firstItem) sb.Append(',');
                        firstItem = false;
                        Write(sb, x);
                    }
                    sb.Append(']');
                    return;
            }
            var t = o.GetType();
            if (t.IsPrimitive)
            {
                sb.Append(System.Convert.ToString(o, CultureInfo.InvariantCulture));
                return;
            }
            sb.Append('{');
            bool any = false;
            foreach (var f in t.GetFields(BindingFlags.Public | BindingFlags.Instance))
            {
                if (any) sb.Append(',');
                any = true;
                WriteString(sb, f.Name);
                sb.Append(':');
                Write(sb, f.GetValue(o));
            }
            foreach (var p in t.GetProperties(BindingFlags.Public | BindingFlags.Instance))
            {
                // read-only (computed) properties are left out: nothing could read them back
                if (!p.CanRead || !p.CanWrite || p.GetIndexParameters().Length != 0)
                    continue;
                if (any) sb.Append(',');
                any = true;
                WriteString(sb, p.Name);
                sb.Append(':');
                Write(sb, p.GetValue(o));
            }
            sb.Append('}');
        }

        static void WriteString(StringBuilder sb, string s)
        {
            sb.Append('"');
            foreach (char c in s)
            {
                switch (c)
                {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    case '\b': sb.Append("\\b"); break;
                    case '\f': sb.Append("\\f"); break;
                    default:
                        if (c < 0x20)
                            sb.Append("\\u").Append(((int)c).ToString("x4"));
                        else
                            sb.Append(c);
                        break;
                }
            }
            sb.Append('"');
        }
    }
}
