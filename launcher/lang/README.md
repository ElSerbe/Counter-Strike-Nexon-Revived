# Launcher translations

`en.json` is the source: every text the launcher shows, in English (each key is the English text, and so is its
value). The launcher's English is written in the code, so `en.json` itself isn't used at run time; it's here for
translators.

To add a language:
1. Copy `en.json` to `<code>.json` (the two-letter ISO code, for example `sl.json` for Slovenian).
2. Translate the values only. Keep the keys exactly as they are, and keep `{0}`, `\n` and other placeholders.
   A text left empty, or missing, stays in English.
3. Add the language to `LauncherLanguages` in `launcher/Lang.cs` (code and the language's own name).

When the launcher gets new texts they're added to `en.json`; a text that's in `en.json` but not in your file is one
still to translate.
