// Behaviour checks for the engine; run with scripts/test-engine.sh.
#include <cstdio>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <unistd.h>
#include "Engine.h"

int vLanguage = 1, vInputType = 0, vFreeMark = 0, vCodeTable = 0, vSwitchKeyStatus = 0;
int vCheckSpelling = 1, vUseModernOrthography = 1, vQuickTelex = 0, vRestoreIfWrongSpelling = 0;
int vFixRecommendBrowser = 0, vUseMacro = 1, vUseMacroInEnglishMode = 0, vAutoCapsMacro = 0;
int vUseSmartSwitchKey = 0, vUpperCaseFirstChar = 0, vTempOffSpelling = 0, vAllowConsonantZFWJ = 0;
int vQuickStartConsonant = 0, vQuickEndConsonant = 0, vRememberCode = 0, vOtherLanguage = 0, vTempOffOpenKey = 0;

static int failures = 0;
#define CHECK(expr) do { if (!(expr) && ++failures <= 20) \
    fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); } while (0)

typedef vector<Byte> Bytes;

static string repeat(size_t n, char c = 'a') { return string(n, c); }

// A letter of the Unicode table: its row and position (even: capital).
struct Letter { Uint32 row; int k; };

static vector<Letter> letters() {
    vector<Letter> out;
    for (auto& e : _codeTable[0])
        for (int k = 0; k < (int)e.second.size(); k++)
            if (e.second[k]) out.push_back({e.first, k});
    return out;
}

// The form that _codeTable defines for a value of the given table.
static wstring encode(int table, Uint16 v) {
    wstring s;
    if (table == 2 || table == 4) {
        s += (wchar_t)(v & 0xFF);
        if ((v >> 8) > 32) s += (wchar_t)(v >> 8);
    } else if (table == 3 && (v >> 13)) {
        s += (wchar_t)(v & 0x1FFF);
        s += (wchar_t)_unicodeCompoundMark[(v >> 13) - 1];
    } else {
        s += (wchar_t)v;
    }
    return s;
}

static wstring form(int table, const Letter& l, int k) { return encode(table, _codeTable[table][l.row][k]); }

static string utf8(const Letter& l) { return wideStringToUtf8(form(0, l, l.k)); }

#pragma mark text

static void testText() {
    for (const char* bad : {"\xFF\xFE", "\xED\xA0\x80", "\xC0\xAF", "a\xE1\xBA"})
        CHECK(utf8ToWideString(bad).empty());
    CHECK(wideStringToUtf8(wstring(1, (wchar_t)0xD800)).empty());
    CHECK(wideStringToUtf8(wstring(1, (wchar_t)0xDC00)).empty());
    const string good = "Tiếng Việt \xF0\x9F\x98\x80";
    CHECK(wideStringToUtf8(utf8ToWideString(good)) == good);
}

#pragma mark choices

static void testChoices() {
    for (long v = 0; v <= 4; v++) CHECK(normalizeCodeTable(v) == v);
    for (long v = 0; v <= 3; v++) CHECK(normalizeInputType(v) == v);
    for (long v : {-1L, 5L, 99L, 256L, LONG_MIN, LONG_MAX}) CHECK(normalizeCodeTable(v) == 0);
    for (long v : {-1L, 4L, 99L, 256L, LONG_MIN, LONG_MAX}) CHECK(normalizeInputType(v) == 0);
}

#pragma mark memory

static Bytes blob(const vector<Bytes>& entries, int count = -1) {
    if (count < 0) count = (int)entries.size();
    Bytes out = {(Byte)count, (Byte)(count >> 8)};
    for (auto& e : entries) out.insert(out.end(), e.begin(), e.end());
    return out;
}

static Bytes macroEntry(const string& name, const string& content) {
    Bytes e = {(Byte)name.size()};
    e.insert(e.end(), name.begin(), name.end());
    e.push_back((Byte)content.size());
    e.push_back((Byte)(content.size() >> 8));
    e.insert(e.end(), content.begin(), content.end());
    return e;
}

static Bytes appEntry(const string& id, Byte state) {
    Bytes e = {(Byte)id.size()};
    e.insert(e.end(), id.begin(), id.end());
    e.push_back(state);
    return e;
}

// Loads from a heap block of the exact size so that ASan sees every byte read past it.
static void load(void (*init)(const Byte*, const int&), const Bytes& data) {
    std::unique_ptr<Byte[]> block(new Byte[data.size()]);
    if (!data.empty()) memcpy(block.get(), data.data(), data.size());
    init(block.get(), (int)data.size());
}

static Bytes savedMacros() { Bytes out; getMacroSaveData(out); return out; }
static Bytes savedApps() { Bytes out; getSmartSwitchKeySaveData(out); return out; }

static void checkParser(void (*init)(const Byte*, const int&), Bytes (*save)(), const vector<Bytes>& entries) {
    const Bytes valid = blob(entries);
    load(init, valid);
    CHECK(save() == valid);

    for (size_t cut = 0; cut <= valid.size(); cut++) {
        vector<Bytes> whole;
        size_t end = 2;
        for (auto& e : entries) {
            end += e.size();
            if (end > cut) break;
            whole.push_back(e);
        }
        load(init, Bytes(valid.begin(), valid.begin() + cut));
        CHECK(save() == blob(whole));
    }

    load(init, blob(entries, 0xFFFF));
    CHECK(save() == valid);

    std::mt19937 rng(1);
    for (int n = 0; n < 1000; n++) {
        Bytes data;
        if (n % 2) {
            data = valid;
            for (int i = 1 + rng() % 4; i > 0; i--) data[rng() % data.size()] = (Byte)rng();
            data.resize(rng() % (data.size() + 1));
        } else {
            data.resize(rng() % 64);
            for (auto& b : data) b = (Byte)rng();
        }
        load(init, data);
        save();
    }
}

static void testMemory() {
    const vector<Bytes> macros = {macroEntry("a", "á à"), macroEntry("s", ""), macroEntry("d", repeat(300))};
    checkParser(initMacroMap, savedMacros, macros);
    for (const Bytes& bad : {macroEntry("", "x"), macroEntry("\xFF", "x"), macroEntry("d", "\xFF\xFE")}) {
        load(initMacroMap, blob({macros[0], bad, macros[1]}));
        CHECK(savedMacros() == blob({macros[0]}));
    }

    const vector<Bytes> apps = {appEntry("com.apple.TextEdit", 1), appEntry("com.b", 0), appEntry("com.c", 3)};
    checkParser(initSmartSwitchKey, savedApps, apps);

    // identifier limits
    load(initSmartSwitchKey, blob({apps[1]}));
    setAppInputMethodStatus(repeat(255), 1);
    const Bytes with255 = blob({appEntry(repeat(255), 1), apps[1]});
    CHECK(savedApps() == with255);
    load(initSmartSwitchKey, with255);
    CHECK(savedApps() == with255);

    string shaped("\x00\x05" "com.x" "\x13", 8);
    shaped.resize(256, 'z');
    for (const string& id : {repeat(256), shaped}) {
        load(initSmartSwitchKey, blob({apps[1]}));
        CHECK(getAppInputMethodStatus(id, 1) == -1);
        CHECK(getAppInputMethodStatus(id, 1) == -1);
        setAppInputMethodStatus(id, 1);
        CHECK(savedApps() == blob({apps[1]}));
    }

    // a full list takes no new application but still updates a known one
    load(initSmartSwitchKey, Bytes{0, 0});
    for (int i = 0; i < 0xFFFF; i++) setAppInputMethodStatus(std::to_string(i), 0);
    const Bytes full = savedApps();
    CHECK(getAppInputMethodStatus("new", 1) == -1);
    setAppInputMethodStatus("new", 1);
    CHECK(savedApps() == full);
    setAppInputMethodStatus("7", 1);
    CHECK(savedApps() != full);
    CHECK(getAppInputMethodStatus("7", 0) == 1);
}

#pragma mark macros

static vector<std::pair<string, string>> macroList() {
    vector<vector<Uint32>> keys;
    vector<string> names, contents;
    getAllMacro(keys, names, contents);
    vector<std::pair<string, string>> out;
    for (size_t i = 0; i < names.size(); i++) out.push_back({names[i], contents[i]});
    return out;
}

static void clearMacros() { load(initMacroMap, Bytes{0, 0}); }

static bool hasEntry(const string& name, const string& content) {
    for (auto& m : macroList())
        if (m.first == name && m.second == content) return true;
    return false;
}

// Imports the lines on top of one existing macro and checks that the result survives a restart.
static void importLines(const vector<string>& lines, size_t expected) {
    char path[] = "/tmp/openkey-macro.XXXXXX";
    close(mkstemp(path));
    {
        std::ofstream f(path);
        if (!lines.empty()) f << ";header\n";
        for (auto& l : lines) f << l << "\n";
    }
    clearMacros();
    addMacro("keep", "kept content");
    const int rejected = readFromFile(path, true);
    remove(path);
    // the callers below only list new names, so every line not kept was rejected
    CHECK(rejected == (int)(lines.size() + 1 - expected));
    CHECK(macroList().size() == expected);
    CHECK(hasEntry("keep", "kept content"));
    const auto before = macroList();
    load(initMacroMap, savedMacros());
    CHECK(macroList() == before);
}

static void testImport() {
    importLines({repeat(255) + ":x"}, 2);
    CHECK(hasEntry(repeat(255), "x"));
    importLines({repeat(256) + ":x", "ok:y"}, 2);
    CHECK(hasEntry("ok", "y"));
    importLines({"n:" + repeat(65535)}, 2);
    CHECK(hasEntry("n", repeat(65535)));
    importLines({"n:" + repeat(65536)}, 1);
    importLines({"n:" + repeat(65534) + "á"}, 1);
    importLines({"n:\xFF\xFE", "\xFF:x", "ok:y"}, 2);
    importLines({}, 1);
    importLines({repeat(256) + ":x", "n:\xFF"}, 1);

    vector<string> many;
    for (int i = 0; i < 65600; i++) many.push_back("n" + std::to_string(i) + ":x");
    importLines(many, 65535);
    addMacro("keep", "edited");
    CHECK(hasEntry("keep", "edited"));
}

// What the engine holds for a letter while the user types it.
static Uint32 typed(const Letter& l) {
    static const Uint32 marks[] = {MARK1_MASK, MARK2_MASK, MARK3_MASK, MARK4_MASK, MARK5_MASK};
    Uint32 data = l.row;
    if (l.k % 2 == 0) data |= CAPS_MASK;
    const Uint32 base = l.row & CHAR_MASK;
    if ((l.row & (TONE_MASK | TONEW_MASK)) || base == KEY_I || base == KEY_Y) return data | marks[l.k / 2];
    if (base == KEY_D || l.k < 2) return data | TONE_MASK;
    if (l.k < 4) return data | TONEW_MASK;
    return data | marks[(l.k - 4) / 2];
}

static Uint32 charCode(int table, const Letter& l, int k) { return _codeTable[table][l.row][k] | CHAR_CODE_MASK; }

static void testMacroTables() {
    const vector<Letter> all = letters();
    vCodeTable = 0;
    clearMacros();
    for (auto& l : all) addMacro(utf8(l), utf8(l) + "x");
    CHECK(macroList().size() == all.size());
    const Bytes saved = savedMacros();

    for (int table = 0; table < 5; table++) {
        vCodeTable = table;
        load(initMacroMap, saved);
        CHECK(savedMacros() == saved);

        vCodeTable = 0;
        load(initMacroMap, saved);
        vCodeTable = table;
        onTableCodeChange();
        for (vAutoCapsMacro = 0; vAutoCapsMacro < 2; vAutoCapsMacro++)
            for (auto& l : all) {
                vector<Uint32> key = {typed(l)}, content;
                CHECK(findMacro(key, content));
                CHECK(key.size() == 1);
                const vector<Uint32> expected = {charCode(table, l, l.k), _characterMap['x']};
                // an automatic capital never applies to a macro found by its exact name
                CHECK(content == expected);
            }
        vAutoCapsMacro = 0;

        // only the small letters: capital and small stay different names
        clearMacros();
        for (auto& l : all)
            if (l.k % 2) addMacro(utf8(l), utf8(l) + "x");
        for (auto& l : all) {
            if (l.k % 2 == 0) continue;
            const Letter capital = {l.row, l.k - 1};
            CHECK(!hasMacro(utf8(capital)));
            CHECK(!deleteMacro(utf8(capital)));
            vector<Uint32> key = {typed(capital)}, content;
            CHECK(!findMacro(key, content));
            vAutoCapsMacro = 1;
            key = {typed(capital)};
            CHECK(findMacro(key, content));
            CHECK(content.size() == 2 && content[0] == charCode(table, capital, capital.k));
            vAutoCapsMacro = 0;
            CHECK(deleteMacro(utf8(l)));
        }
    }
    vCodeTable = 0;
}

static void testAddResults() {
    clearMacros();
    CHECK(addMacro("", "x") == MacroNameInvalidLength);
    CHECK(addMacro(repeat(256), "x") == MacroNameInvalidLength);
    CHECK(addMacro("n", repeat(65536)) == MacroContentTooLong);
    CHECK(addMacro("\xFF", "x") == MacroInvalidText);
    CHECK(addMacro("n", "\xFF") == MacroInvalidText);
    CHECK(macroList().empty());
    CHECK(addMacro(repeat(255), repeat(65535)) == MacroAdded);
    for (int i = 1; i < 0xFFFF; i++) addMacro("n" + std::to_string(i), "x");
    CHECK(addMacro("one-more", "x") == MacroListFull);
    CHECK(addMacro("n1", "edited") == MacroAdded);
    CHECK(macroList().size() == 0xFFFF);
}

// A NUL would cut the key and the validity check short.
static void testNul() {
    const string ab("a\0b", 3), bad("x\0\xFF", 3), lead("\0x", 2);
    clearMacros();
    CHECK(addMacro(ab, "one") == MacroInvalidText);
    CHECK(addMacro("n", bad) == MacroInvalidText);
    CHECK(addMacro("n", lead) == MacroInvalidText);
    CHECK(macroList().empty());

    importLines({ab + ":one", string("a\0c", 3) + ":two", "n:" + bad, "ok:y"}, 2);
    importLines({string("keep\0z", 6) + ":x"}, 1);

    // entries that an earlier version saved still load
    const Bytes old = blob({macroEntry("a", lead), macroEntry(string("s\0d", 3), "y"), macroEntry("d", bad)});
    load(initMacroMap, old);
    CHECK(savedMacros() == old);
}

static void testMacros() {
    testNul();
    testAddResults();
    testImport();
    testMacroTables();
}

#pragma mark convert

static string convertText(int from, int to, const wstring& text) {
    convertToolFromCode = from;
    convertToolToCode = to;
    return convertUtil(wideStringToUtf8(text));
}

// A one-unit VNI or CP 1258 letter with a two-unit target; the old code wrote it raw.
static bool wasRaw(int from, int to, const Letter& l) {
    return (from == 2 || from == 4) && form(from, l, l.k).size() == 1 && form(to, l, l.k | 1).size() == 2;
}

static void checkMiddle(int from, int to, const Letter& l, bool caps) {
    const wstring b = caps ? L"B" : L"b";
    const wstring expected = b + form(to, l, caps ? (l.k & ~1) : (l.k | 1)) + b;
    CHECK(convertText(from, to, L"b" + form(from, l, l.k) + L"b") == wideStringToUtf8(expected));
}

// Passes before and after the rewrite of convertUtil.
static void testConvertKept() {
    for (int from = 0; from < 5; from++)
        for (int to = 0; to < 5; to++)
            for (auto& l : letters()) {
                if (!wasRaw(from, to, l)) checkMiddle(from, to, l, false);
                if ((from == 0 || from == 3) && l.k % 2) {
                    convertToolToAllCaps = true;
                    checkMiddle(from, to, l, true);
                    convertToolToAllCaps = false;
                }
            }
}

static void testConvert() {
    const int before = failures;
    testConvertKept();
    printf("convert (kept behaviour): %s\n", failures > before ? "FAILED" : "ok");

    // characters that are not Vietnamese letters, even if their value is in a table
    wstring other = utf8ToWideString("\xF0\x9F\x98\x80\xF0\xA0\x90\xA0");
    for (int table = 0; table < 5; table++)
        for (auto& e : _codeTable[table])
            for (Uint16 v : e.second)
                if (v >= 0xAC00 && v <= 0xD7A3) other += (wchar_t)v;

    for (int caps = 0; caps < 2; caps++) {
        convertToolToAllCaps = caps;
        for (int from = 0; from < 5; from++)
            for (int to = 0; to < 5; to++) {
                for (auto& l : letters()) {
                    checkMiddle(from, to, l, caps);
                    const wstring source = form(from, l, l.k);
                    const wstring target = form(to, l, caps ? (l.k & ~1) : (l.k | 1));
                    CHECK(convertText(from, to, source) == wideStringToUtf8(target));
                    CHECK(convertText(from, to, (caps ? L"B" : L"b") + source) ==
                          wideStringToUtf8((caps ? L"B" : L"b") + target));
                }
                CHECK(convertText(from, to, other) == wideStringToUtf8(other));
                for (size_t i = 0; i < other.size(); i++)
                    if (other[i] >= 0xAC00 && other[i] <= 0xD7A3)
                        CHECK(convertText(from, to, wstring(1, other[i])) == wideStringToUtf8(wstring(1, other[i])));
                CHECK(convertUtil("").empty());
                CHECK(convertUtil("a\xFF").empty());
            }
    }
    convertToolToAllCaps = false;
}

#pragma mark typing

static wchar_t shown(Uint32 data) { return (data & CHAR_CODE_MASK) ? (wchar_t)(data & 0xFFFF) : keyCodeToCharacter(data); }

// Text on screen after typing the keys: '<' is Backspace, '|' a click that moves the caret to a new place.
static string typeKeys(const char* keys) {
    vKeyHookState* state = (vKeyHookState*)vKeyInit();
    startNewSession();
    vKeyHandleEvent(Mouse, MouseDown, 0);
    wstring screen;
    for (; *keys; keys++) {
        if (*keys == '|') {
            vKeyHandleEvent(Mouse, MouseDown, 0);
            screen += L'|';
            continue;
        }
        const Uint32 key = *keys == '<' ? KEY_DELETE : *keys == ' ' ? KEY_SPACE : _characterMap[*keys];
        vKeyHandleEvent(Keyboard, KeyDown, (Uint16)key, (key & CAPS_MASK) ? 1 : 0);
        if (state->code == vDoNothing) {
            if (*keys != '<') screen += *keys;
            else if (!screen.empty()) screen.pop_back();
            continue;
        }
        CHECK(state->backspaceCount <= screen.size());
        screen.resize(screen.size() - std::min<size_t>(screen.size(), state->backspaceCount));
        for (int i = state->newCharCount - 1; i >= 0; i--) screen += shown(state->charData[i]);
        if (state->code == vRestore || state->code == vRestoreAndStartNewSession) screen += *keys;
        if (state->code == vRestoreAndStartNewSession) startNewSession();
    }
    return wideStringToUtf8(screen);
}

static void checkKeys(const vector<std::pair<const char*, const char*>>& cases) {
    for (auto& c : cases) {
        const string text = typeKeys(c.first);
        CHECK(text == c.second);
        if (text != c.second) fprintf(stderr, "  %s: %s, expected %s\n", c.first, text.c_str(), c.second);
    }
}

static void testTyping() {
    vUseMacro = 0;
    vRestoreIfWrongSpelling = 1;
    checkKeys({
        {"dduwowngf ", "đường "}, {"w", "ư"},
        // restoring a wrong word brings back the keys of the remaining characters only
        {"chuws<ajk ", "chajk "}, {"dduwowcj<<k ", "dduwk "}, {"dduwowngf<k ", "dduwownfk "},
        {"userd<s ", "users "},
        // also for a word that Backspace reached again
        {"dduwowcj <<<k ", "dduwk "}, {"dduwowngf,<<<<k ", "dduwk "}, {"dduwowngf abc<<<<<<<k ", "dduwk "},
        {"wng,<<<kb ", "wkb "},
        // a click ends a wrong word
        {"vieetk|as", "viêtk|á"},
    });
    vInputType = vVNI;
    for (vCheckSpelling = 0; vCheckSpelling < 2; vCheckSpelling++) {
        vSetCheckSpelling();
        checkKeys({
            {"d9ot87", "đot87"}, {"a8n76", "ăn76"}, {"pho6i87", "phôi87"}, {"o87", "o87"}, {"a76", "a76"}, {"a71", "a71"},
            {"pho7i", "phơi"}, {"ngu7o7i2", "người"}, {"hoa8n", "hoăn"}, {"thu7a", "thưa"},
        });
    }
    checkKeys({{"d9u7o7ng2,<<<<k ", "d9u7k "}});
    vInputType = vTelex;
    vCheckSpelling = 1;
    vSetCheckSpelling();

    // Space after Backspace is a normal key, not one more deletion
    vKeyHookState* state = (vKeyHookState*)vKeyInit();
    typeKeys("ab<");
    vKeyHandleEvent(Keyboard, KeyDown, KEY_SPACE);
    CHECK(state->code == vDoNothing && state->extCode == 3);

    std::mt19937 rng(1);
    const string keys = "aeiouywdsfrxjznghctmpkbl<<< ,[]|AOUDW0123456789";
    for (int n = 0; n < 4000; n++) {
        vInputType = n % 4;
        string word;
        for (int i = 1 + rng() % 60; i > 0; i--) word += keys[rng() % keys.size()];
        typeKeys(word.c_str());
    }
    vInputType = vTelex;
    vRestoreIfWrongSpelling = 0;
    vUseMacro = 1;
}

int main(int argc, char** argv) {
    const struct { const char* name; void (*run)(); } groups[] = {
        {"text", testText}, {"choices", testChoices}, {"memory", testMemory}, {"macros", testMacros}, {"convert", testConvert},
        {"typing", testTyping},
    };
    bool ran = false;
    for (auto& g : groups) {
        if (argc > 1 && strcmp(argv[1], g.name) != 0) continue;
        const int before = failures;
        g.run();
        ran = true;
        printf("%s: %s\n", g.name, failures > before ? "FAILED" : "ok");
        fflush(stdout);
    }
    if (!ran) fprintf(stderr, "unknown group: %s\n", argv[1]);
    return ran && !failures ? 0 : 1;
}
