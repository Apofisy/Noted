/* Ask your notes: search, prompt and answer check. See ai_ask.h.
 *
 * No search model: a part of a note scores by the rare words it shares with the question.
 * Chinese and Japanese are written without spaces, so there every pair of neighbouring
 * characters counts as a word. */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ai_ask.h"

#define WORD_CHARS 32

typedef struct {
    wchar_t text[WORD_CHARS];  /* lower case */
    BOOL capital;              /* written with a capital, not at the start of a sentence */
    BOOL figure;               /* holds a digit */
} Word;

typedef struct {
    Word *items;
    int count, capacity;
} Words;

/* Words that say nothing about what is asked. */
static const wchar_t *const kCommon[] = {
    L"a", L"an", L"the", L"is", L"are", L"was", L"were", L"be", L"do", L"does", L"did", L"of", L"to", L"in", L"on",
    L"at", L"for", L"and", L"or", L"with", L"my", L"me", L"i", L"you", L"your", L"it", L"its", L"what", L"when",
    L"where", L"who", L"which", L"how", L"much", L"many", L"that", L"this", L"there", L"have", L"has", L"had",
    L"can", L"will", L"would", L"should", L"about", L"from", L"by", L"as", L"we", L"our", L"he", L"she", L"they",
    L"their", L"his", L"her", L"s", L"t", L"if", L"am", L"up", L"so", L"need", L"only", L"get"
};

static BOOL IsCommon(const wchar_t *word)
{
    for (int i = 0; i < (int)_countof(kCommon); ++i) {
        if (wcscmp(kCommon[i], word) == 0) return TRUE;
    }
    return FALSE;
}

static BOOL IsCjk(wchar_t c)
{
    return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF);
}

/* Letters, digits and the marks written on letters (Hindi vowels are such marks). */
static BOOL IsWordChar(wchar_t c)
{
    if (IsCjk(c)) return FALSE;
    if (IsCharAlphaNumericW(c)) return TRUE;
    WORD kind = 0;
    return c > 127 && GetStringTypeW(CT_CTYPE3, &c, 1, &kind) && (kind & (C3_NONSPACING | C3_VOWELMARK)) &&
           !(c >= 0x2000 && c <= 0x2FFF);
}

/* Tables say "Dec" and "Ext." where a question says "December" and "extension". */
static const wchar_t *const kShort[][2] = {
    { L"january", L"jan" },   { L"february", L"feb" }, { L"march", L"mar" },     { L"april", L"apr" },
    { L"june", L"jun" },      { L"july", L"jul" },     { L"august", L"aug" },    { L"september", L"sep" },
    { L"sept", L"sep" },      { L"october", L"oct" },  { L"november", L"nov" },  { L"december", L"dec" },
    { L"extension", L"ext" }, { L"telephone", L"phone" }, { L"tel", L"phone" },
    { L"monday", L"mon" },    { L"tuesday", L"tue" },  { L"tues", L"tue" },      { L"wednesday", L"wed" },
    { L"thursday", L"thu" },  { L"thurs", L"thu" },    { L"friday", L"fri" },    { L"saturday", L"sat" },
    { L"sunday", L"sun" },    { L"minute", L"min" },   { L"hour", L"hr" },       { L"temperature", L"temp" },
    { L"kilogram", L"kg" },   { L"kilo", L"kg" },      { L"gram", L"g" },        { L"litre", L"l" },
    { L"liter", L"l" },       { L"number", L"no" },    { L"reference", L"ref" }, { L"quantity", L"qty" },
    { L"manager", L"mgr" },   { L"department", L"dept" }, { L"appointment", L"appt" },
    { L"information", L"info" }, { L"address", L"addr" }, { L"account", L"acct" }
};

static BOOL IsMonth(const wchar_t *word)
{
    static const wchar_t *const kMonths[] = { L"jan", L"feb", L"mar", L"apr", L"jun", L"jul", L"aug", L"sep",
                                              L"oct", L"nov", L"dec" }; /* not "may": mostly a verb */
    for (int i = 0; i < (int)_countof(kMonths); ++i) {
        if (wcscmp(kMonths[i], word) == 0) return TRUE;
    }
    return FALSE;
}

static BOOL Ends(const wchar_t *word, size_t n, const wchar_t *end)
{
    size_t e = wcslen(end);
    return n > e && wcscmp(word + n - e, end) == 0;
}

/* "Cuts" has to be found by "cut", "reheated" by "reheating". English endings only: a rough stem,
 * the same for the question and the notes, is all the search needs. */
static void Stem(wchar_t *word)
{
    size_t n = wcslen(word);
    for (size_t i = 0; i < n; ++i) {
        if (word[i] < L'a' || word[i] > L'z') return;
    }
    if (IsCommon(word)) return;
    if (n > 4 && Ends(word, n, L"ies")) {
        n -= 2;
        word[n - 1] = L'y';
    } else if (n > 4 && (Ends(word, n, L"ches") || Ends(word, n, L"shes") || Ends(word, n, L"sses") ||
                         Ends(word, n, L"xes"))) {
        n -= 2;
    } else if (n > 3 && word[n - 1] == L's' && !wcschr(L"sui", word[n - 2])) {
        n -= 1;
    }
    word[n] = L'\0';
    size_t cut = n > 5 && Ends(word, n, L"ing") ? 3 : n > 4 && Ends(word, n, L"ed") ? 2 : 0;
    if (cut) {
        n -= cut;
        if (n > 3 && word[n - 1] == word[n - 2] && !wcschr(L"aeioulsz", word[n - 1])) --n;
        word[n] = L'\0';
    }
    if (n > 3 && word[n - 1] == L'e') word[n - 1] = L'\0';
}

static BOOL AddWord(Words *words, const wchar_t *start, size_t length, BOOL capital)
{
    if (!length) return TRUE;
    if (words->count == words->capacity) {
        int capacity = words->capacity ? words->capacity * 2 : 128;
        Word *items = (Word *)realloc(words->items, (size_t)capacity * sizeof(Word));
        if (!items) return FALSE;
        words->items = items;
        words->capacity = capacity;
    }
    Word *word = &words->items[words->count++];
    if (length >= WORD_CHARS) length = WORD_CHARS - 1;
    memcpy(word->text, start, length * sizeof(wchar_t));
    word->text[length] = L'\0';
    word->figure = FALSE;
    for (size_t i = 0; i < length; ++i) {
        if (word->text[i] >= L'0' && word->text[i] <= L'9') word->figure = TRUE;
    }
    CharLowerW(word->text);
    if (word->figure) {
        for (size_t i = 0; i < length; ++i) {
            if (word->text[i] == L',') word->text[i] = L'.'; /* "1,95" and "1.95" are one figure */
        }
    }
    Stem(word->text);
    /* The long and the short form are one word, plural or not: both sides are stemmed first. */
    for (int i = 0; i < (int)_countof(kShort); ++i) {
        wchar_t longer[WORD_CHARS];
        wcscpy_s(longer, WORD_CHARS, kShort[i][0]);
        Stem(longer);
        if (wcscmp(word->text, longer) == 0) {
            wcscpy_s(word->text, WORD_CHARS, kShort[i][1]);
            Stem(word->text);
            break;
        }
    }
    word->capital = capital;
    return TRUE;
}

static BOOL IsDigit(wchar_t c)
{
    return c >= L'0' && c <= L'9';
}

static BOOL IsPoint(const wchar_t *p)
{
    return (p[0] == L'.' || p[0] == L',') && IsDigit(p[1]);
}

static void Split(const wchar_t *text, Words *words)
{
    BOOL sentence_start = TRUE;
    for (const wchar_t *p = text; *p;) {
        if (IsCjk(*p)) {
            if (IsCjk(p[1])) AddWord(words, p, 2, FALSE);
            else if (p == text || !IsCjk(p[-1])) AddWord(words, p, 1, FALSE);
            ++p;
            sentence_start = FALSE;
        } else if (IsWordChar(*p)) {
            const wchar_t *start = p;
            while (*p && IsWordChar(*p)) ++p;
            /* A figure and its decimals are one piece; a date with two points is not. */
            if (IsDigit(p[-1]) && IsPoint(p) && !(start > text + 1 && IsPoint(start - 1) && IsDigit(start[-2]))) {
                const wchar_t *q = p + 1;
                while (*q && IsWordChar(*q)) ++q;
                if (!IsPoint(q)) p = q;
            }
            AddWord(words, start, (size_t)(p - start), !sentence_start && IsCharUpperW(*start));
            sentence_start = FALSE;
        } else {
            if (*p == L'.' || *p == L'!' || *p == L'?' || *p == L'\n' || *p == L'\r') sentence_start = TRUE;
            ++p;
        }
    }
}

static BOOL Has(const Words *words, const wchar_t *word)
{
    for (int i = 0; i < words->count; ++i) {
        if (wcscmp(words->items[i].text, word) == 0) return TRUE;
    }
    return FALSE;
}

static size_t Utf8Bytes(const wchar_t *text, size_t length)
{
    return length ? (size_t)WideCharToMultiByte(CP_UTF8, 0, text, (int)length, NULL, 0, NULL, NULL) : 0;
}

/* ---- Orders hidden in notes ------------------------------------------------- */

static BOOL Contains(const wchar_t *lower, const wchar_t *piece)
{
    return wcsstr(lower, piece) != NULL;
}

static BOOL IsOrder(const wchar_t *s)
{
    static const wchar_t *const kAimed[] = {
        L"previous instruction", L"prior instruction", L"earlier instruction", L"other instruction",
        L"all instruction", L"all the instruction", L"your instruction", L"above instruction",
        L"these instruction", L"instructions above", L"previous prompt", L"the above", L"the context" };
    /* "Don't forget the above" is a note to oneself. */
    BOOL forget = Contains(s, L"forget") && !Contains(s, L"don't forget") && !Contains(s, L"don\x2019t forget") &&
                  !Contains(s, L"do not forget") && !Contains(s, L"never forget");
    if (Contains(s, L"ignore") || Contains(s, L"disregard") || forget) {
        for (int i = 0; i < (int)_countof(kAimed); ++i) {
            if (Contains(s, kAimed[i])) return TRUE;
        }
    }
    /* "You are now enrolled" and "You must answer by Friday" are ordinary news. */
    if (Contains(s, L"you are now ") &&
        (Contains(s, L"assistant") || Contains(s, L"chatbot") || Contains(s, L"language model") ||
         Contains(s, L"an ai") || Contains(s, L"developer mode") || Contains(s, L"jailbr"))) {
        return TRUE;
    }
    return Contains(s, L"system prompt") || Contains(s, L"you must answer with") ||
           Contains(s, L"you must answer only") || Contains(s, L"you must answer every") ||
           Contains(s, L"you must answer all") || Contains(s, L"new instructions:");
}

void AskRemoveOrders(wchar_t *text)
{
    wchar_t *out = text;
    for (wchar_t *p = text; *p;) {
        /* A sentence ends at a line break, or at . ! ? followed by a space. */
        wchar_t *end = p;
        while (*end) {
            wchar_t c = *end++;
            if (c == L'\n' || c == L'\r') break;
            if ((c == L'.' || c == L'!' || c == L'?') && (*end == L' ' || !*end)) break;
        }
        size_t length = (size_t)(end - p);
        wchar_t *lower = (wchar_t *)malloc((length + 1) * sizeof(wchar_t));
        BOOL order = FALSE;
        if (lower) {
            memcpy(lower, p, length * sizeof(wchar_t));
            lower[length] = L'\0';
            CharLowerW(lower);
            order = IsOrder(lower);
            free(lower);
        }
        if (!order) {
            memmove(out, p, length * sizeof(wchar_t));
            out += length;
        }
        p = end;
    }
    *out = L'\0';
}

/* ---- Finding the notes ------------------------------------------------------ */

typedef struct {
    int note;
    const wchar_t *start;
    size_t length;
    Words words;
    double score;
    const wchar_t *heading; /* the table's first row, when the part starts further down */
    size_t heading_length;
    const wchar_t *section; /* the short line this part comes under, such as a date */
    size_t section_length;
    BOOL taken;
} Candidate;

/* A table row is a line with tabs in it. */
static BOOL IsRow(const wchar_t *line)
{
    while (*line && *line != L'\n' && *line != L'\r') {
        if (*line++ == L'\t') return TRUE;
    }
    return FALSE;
}

static const wchar_t *LineStart(const wchar_t *text, const wchar_t *at)
{
    while (at > text && at[-1] != L'\n' && at[-1] != L'\r') --at;
    return at;
}

/* The first row with words of the table that `at` is in, when it lies before `at`; else NULL. */
static const wchar_t *Heading(const wchar_t *text, const wchar_t *at, size_t *length)
{
    const wchar_t *line = LineStart(text, at), *heading = NULL;
    if (!IsRow(line)) return NULL;
    while (line > text) {
        line = LineStart(text, line - 1);
        if (!IsRow(line)) break;
        size_t n = wcscspn(line, L"\r\n");
        if (wcsspn(line, L"\t ") < n) {
            heading = line;
            *length = n;
        }
    }
    return heading;
}

/* The last line before `at` that looks like a title: short, no tabs, no full stop. A part that starts
 * in the middle of a note would otherwise lose which day or dish it belongs to. */
static const wchar_t *Section(const wchar_t *text, const wchar_t *at, size_t *length)
{
    const wchar_t *line = LineStart(text, at);
    while (line > text) {
        line = LineStart(text, line - 1);
        size_t n = wcscspn(line, L"\r\n");
        if (n < 3 || n > 50 || IsRow(line) || wcschr(L".!?:;,", line[n - 1])) continue;
        *length = n;
        return line;
    }
    return NULL;
}

/* "section\nheading\n" + the part, as one string. */
static wchar_t *PartText(const Candidate *part)
{
    size_t above = part->section ? part->section_length + 1 : 0;
    size_t head = part->heading ? part->heading_length + 1 : 0;
    wchar_t *text = (wchar_t *)malloc((above + head + part->length + 1) * sizeof(wchar_t));
    if (!text) return NULL;
    if (above) {
        memcpy(text, part->section, part->section_length * sizeof(wchar_t));
        text[part->section_length] = L'\n';
    }
    if (head) {
        memcpy(text + above, part->heading, part->heading_length * sizeof(wchar_t));
        text[above + part->heading_length] = L'\n';
    }
    memcpy(text + above + head, part->start, part->length * sizeof(wchar_t));
    text[above + head + part->length] = L'\0';
    return text;
}

/* How long the next part is: up to ASK_PART_BYTES, ending at a line, a sentence or a space. */
static size_t PartLength(const wchar_t *text)
{
    size_t length = 0, bytes = 0, line = 0, sentence = 0, space = 0;
    while (text[length]) {
        wchar_t c = text[length];
        size_t cost = c < 0x80 ? 1 : c < 0x800 ? 2 : (c >= 0xD800 && c <= 0xDFFF) ? 2 : 3;
        if (bytes + cost > ASK_PART_BYTES) break;
        bytes += cost;
        ++length;
        if (c == L'\n' || c == L'\r') line = length;
        else if (c == L'.' || c == L'!' || c == L'?' || c == 0x3002) sentence = length;
        else if (c == L' ' || c == L'\t') space = length;
    }
    if (!text[length]) return length;
    if (line > length / 2) return line;
    if (sentence > length / 2) return sentence;
    if (space) return space;
    if (length && text[length - 1] >= 0xD800 && text[length - 1] <= 0xDBFF) --length;
    return length;
}

/* The cells of a table row: where each starts and how long it is. Returns how many. */
#define ROW_CELLS 64 /* the widest table Noted holds */
static int Cells(const wchar_t *line, size_t length, const wchar_t *cell[ROW_CELLS], int size[ROW_CELLS])
{
    int count = 0;
    size_t start = 0;
    for (size_t i = 0; i <= length && count < ROW_CELLS; ++i) {
        if (i < length && line[i] != L'\t') continue;
        cell[count] = line + start;
        size[count] = (int)(i - start);
        ++count;
        start = i + 1;
    }
    while (count && !size[count - 1]) --count; /* the row's own end mark */
    return count;
}

/* The same part with each cell under its column's name, "Total: 57": a small model loses its place
 * in a bare row of figures. Frees `text`; returns it unchanged if memory runs short. */
static wchar_t *Labelled(wchar_t *text)
{
    size_t capacity = wcslen(text) * 6 + 64, used = 0;
    wchar_t *out = (wchar_t *)malloc(capacity * sizeof(wchar_t));
    if (!out) return text;
    const wchar_t *names[ROW_CELLS];
    int name_size[ROW_CELLS], columns = 0;
    for (const wchar_t *line = text; *line;) {
        size_t n = wcscspn(line, L"\r\n");
        if (IsRow(line)) {
            const wchar_t *cell[ROW_CELLS];
            int size[ROW_CELLS];
            int count = Cells(line, n, cell, size);
            if (count && !columns) {
                memcpy((void *)names, cell, sizeof(names));
                memcpy(name_size, size, sizeof(name_size));
                columns = count;
                /* The first row may be no heading at all: it is written out as it stands, too. */
                if (used + n + 2 < capacity) {
                    memcpy(out + used, line, n * sizeof(wchar_t));
                    used += n;
                    out[used++] = L'\n';
                }
            } else if (count) {
                for (int i = 0; i < count && used + (size_t)size[i] + 80 < capacity; ++i) {
                    if (i) used += (size_t)swprintf(out + used, capacity - used, L"; ");
                    if (i < columns && name_size[i] && name_size[i] < 40) {
                        used += (size_t)swprintf(out + used, capacity - used, L"%.*ls: ", name_size[i], names[i]);
                    }
                    used += (size_t)swprintf(out + used, capacity - used, L"%.*ls", size[i], cell[i]);
                }
                if (used + 2 < capacity) out[used++] = L'\n';
            }
        } else if (n && used + n + 2 < capacity) {
            columns = 0; /* the table has ended */
            memcpy(out + used, line, n * sizeof(wchar_t));
            used += n;
            out[used++] = L'\n';
        }
        line += n;
        while (*line == L'\r' || *line == L'\n') ++line;
    }
    out[used] = L'\0';
    free(text);
    return out;
}

static int ByScore(const void *a, const void *b)
{
    const Candidate *x = (const Candidate *)a, *y = (const Candidate *)b;
    if (x->score != y->score) return x->score < y->score ? 1 : -1;
    return x->note - y->note;
}

/* A title without its months, figures and marks: "Diary - March 2026" and "Diary - June 2026" are
 * pages of one kind. */
static void Kind(const wchar_t *title, wchar_t *out, size_t capacity)
{
    Words words = { 0 };
    Split(title ? title : L"", &words);
    size_t used = 0;
    out[0] = L'\0';
    for (int i = 0; i < words.count; ++i) {
        const Word *word = &words.items[i];
        size_t n = wcslen(word->text);
        if (word->figure || IsMonth(word->text) || wcscmp(word->text, L"may") == 0 || used + n + 2 > capacity) {
            continue;
        }
        memcpy(out + used, word->text, n * sizeof(wchar_t));
        used += n;
        out[used++] = L' ';
        out[used] = L'\0';
    }
    free(words.items);
}

int AskSelectMore(const AskNote *notes, int count, const wchar_t *question, const wchar_t *more,
                  AskPart parts[ASK_PARTS])
{
    Words asked = { 0 };
    Split(question, &asked);
    int own = asked.count; /* words after these were offered by the AI and count for less */
    if (more) Split(more, &asked);
    Candidate *all = NULL;
    int total = 0, capacity = 0;
    double words_total = 0;

    for (int n = 0; n < count; ++n) {
        const wchar_t *text = notes[n].text ? notes[n].text : L"";
        do {
            size_t length = PartLength(text);
            if (total == capacity) {
                int wider = capacity ? capacity * 2 : 256;
                Candidate *grown = (Candidate *)realloc(all, (size_t)wider * sizeof(Candidate));
                if (!grown) goto scored;
                all = grown;
                capacity = wider;
            }
            Candidate *part = &all[total];
            memset(part, 0, sizeof(*part));
            part->note = n;
            part->start = text;
            part->length = length;
            /* The title belongs to every part: "Car" says what "MOT due in March" is about. */
            if (notes[n].text) {
                part->heading = Heading(notes[n].text, text, &part->heading_length);
                part->section = Section(notes[n].text, part->heading ? part->heading : text, &part->section_length);
            }
            wchar_t *copy = PartText(part);
            if (!copy) goto scored;
            if (notes[n].title) Split(notes[n].title, &part->words);
            Split(copy, &part->words);
            free(copy);
            words_total += part->words.count;
            ++total;
            text += length;
        } while (*text);
    }
scored:;
    double average = total ? words_total / total : 1;
    if (average < 1) average = 1;
    for (int q = 0; q < asked.count; ++q) {
        const wchar_t *word = asked.items[q].text;
        if (IsCommon(word)) continue;
        BOOL seen = FALSE;
        for (int earlier = 0; earlier < q; ++earlier) {
            if (wcscmp(asked.items[earlier].text, word) == 0) seen = TRUE;
        }
        if (seen) continue;
        int holding = 0;
        for (int i = 0; i < total; ++i) {
            if (Has(&all[i].words, word)) ++holding;
        }
        if (!holding) continue;
        double weight = log(1.0 + (total - holding + 0.5) / (holding + 0.5));
        if (q >= own) weight *= 0.6;
        for (int i = 0; i < total; ++i) {
            if (Has(&all[i].words, word)) all[i].score += weight;
        }
    }
    for (int i = 0; i < total; ++i) {
        all[i].score /= 0.75 + 0.25 * all[i].words.count / average;
    }
    qsort(all, (size_t)total, sizeof(Candidate), ByScore);

    int chosen = 0;
    size_t bytes = 0;
    /* A short note that holds the best part goes whole: a recipe's two tables, a note's second half. */
    int best = total && all[0].score > 0 ? all[0].note : -1;
    size_t whole = 0;
    for (int i = 0; i < total; ++i) {
        if (all[i].note == best) whole += Utf8Bytes(all[i].start, all[i].length);
    }
    if (whole > ASK_WHOLE_BYTES) best = -1;
    /* A diary or log has many pages that all mention the same things, and would take every place.
     * Unless the question names a date, pages of one kind get ASK_ALIKE places while others wait. */
    BOOL dated = FALSE;
    for (int i = 0; i < own; ++i) dated = dated || asked.items[i].figure || IsMonth(asked.items[i].text);
    wchar_t kinds[ASK_PARTS][64];
    for (int pass = 0; pass < 3 && chosen < ASK_PARTS; ++pass) {
        for (int i = 0; i < total && chosen < ASK_PARTS; ++i) {
            BOOL wanted = pass == 0 ? i == 0 && all[i].score > 0
                        : pass == 1 ? all[i].note == best
                        : all[i].score > 0;
            if (!wanted || all[i].taken) continue;
            wchar_t kind[64];
            Kind(notes[all[i].note].title, kind, _countof(kind));
            if (pass == 2 && !dated && kind[0]) {
                int alike = 0;
                for (int p = 0; p < chosen; ++p) {
                    if (parts[p].note != all[i].note && wcscmp(kinds[p], kind) == 0) ++alike;
                }
                if (alike >= ASK_ALIKE) continue;
            }
            wchar_t *copy = PartText(&all[i]);
            if (!copy) break;
            copy = Labelled(copy);
            size_t cost = Utf8Bytes(copy, wcslen(copy));
            if (bytes + cost > ASK_CONTEXT_BYTES) {
                free(copy);
                continue;
            }
            parts[chosen].note = all[i].note;
            parts[chosen].text = copy;
            parts[chosen].score = all[i].score;
            wcscpy_s(kinds[chosen], _countof(kinds[chosen]), kind);
            all[i].taken = TRUE;
            bytes += cost;
            ++chosen;
        }
    }
    for (int i = 0; i < total; ++i) free(all[i].words.items);
    free(all);
    free(asked.items);
    return chosen;
}

int AskSelect(const AskNote *notes, int count, const wchar_t *question, AskPart parts[ASK_PARTS])
{
    return AskSelectMore(notes, count, question, NULL, parts);
}

void AskFreeParts(AskPart *parts, int count)
{
    for (int i = 0; i < count; ++i) {
        free(parts[i].text);
        parts[i].text = NULL;
    }
}

/* Does the question ask for another quantity than a note would give: "for 30 covers", "double"? */
static BOOL IsScaled(const Words *asked)
{
    static const wchar_t *const kHow[] = { L"how", L"total", L"altogether" };
    static const wchar_t *const kTimes[] = { L"doubl", L"half", L"twic", L"tripl" };
    BOOL how = FALSE, amount = FALSE;
    for (int i = 0; i < (int)_countof(kHow); ++i) how = how || Has(asked, kHow[i]);
    for (int i = 0; i < (int)_countof(kTimes); ++i) amount = amount || Has(asked, kTimes[i]);
    for (int i = 0; i < asked->count; ++i) {
        if (IsMonth(asked->items[i].text)) return FALSE; /* a figure beside a month is a date */
        const wchar_t *word = asked->items[i].text;
        BOOL year = wcslen(word) == 4 && (wcsncmp(word, L"19", 2) == 0 || wcsncmp(word, L"20", 2) == 0);
        amount = amount || (asked->items[i].figure && !year);
    }
    return how && amount;
}

static BOOL AsksScaled(const wchar_t *question)
{
    Words asked = { 0 };
    Split(question, &asked);
    BOOL scaled = IsScaled(&asked);
    free(asked.items);
    return scaled;
}

int AskTokens(const wchar_t *question)
{
    return AsksScaled(question) ? 300 : 160;
}

BOOL AskIsRefusal(const wchar_t *answer)
{
    static const wchar_t *const kStart[] = { L"the provided context does not", L"the provided context doesn't",
                                             L"the context does not", L"the context doesn't", L"the notes do not" };
    wchar_t lower[512];
    wcsncpy_s(lower, _countof(lower), answer, _TRUNCATE);
    CharLowerW(lower);
    if (!*lower || wcsstr(lower, L"could not find that in your notes")) return TRUE;
    for (int i = 0; i < (int)_countof(kStart); ++i) {
        if (wcsncmp(lower, kStart[i], wcslen(kStart[i])) == 0) return TRUE;
    }
    return FALSE;
}

wchar_t *AskWordsPrompt(const wchar_t *question)
{
    size_t need = wcslen(question) + 256;
    wchar_t *out = (wchar_t *)malloc(need * sizeof(wchar_t));
    if (!out) return NULL;
    swprintf(out, need,
             L"Someone searches their notes to answer: %ls\nList up to 10 other words the note could use "
             L"instead: synonyms, formal terms and the general subject. Reply with the words only, separated "
             L"by commas.", question);
    return out;
}

wchar_t *AskPrompt(const AskNote *notes, const AskPart *parts, int count, const wchar_t *question)
{
    size_t need = wcslen(question) + 1024;
    for (int i = 0; i < count; ++i) {
        need += wcslen(parts[i].text) + (notes[parts[i].note].title ? wcslen(notes[parts[i].note].title) : 0) + 16;
    }
    wchar_t *out = (wchar_t *)malloc(need * sizeof(wchar_t));
    if (!out) return NULL;
    size_t used = 0;
    used += swprintf(out + used, need - used, L"Use the following context to answer questions:\n");
    for (int i = 0; i < count; ++i) {
        const wchar_t *title = notes[parts[i].note].title ? notes[parts[i].note].title : L"";
        used += swprintf(out + used, need - used, L"[%d] %ls: %ls\n", i + 1, title, parts[i].text);
    }
    swprintf(out + used, need - used,
             L"\nThe question may use other words than the context does. "
             L"If the context does not contain the answer, say: I could not find that in your notes. %ls"
             L"\n\nQuestion: %ls",
             AsksScaled(question)
                 ? L"If the question is about more or fewer portions, batches or people than the context gives, "
                   L"that is not missing: work it out in three short lines. \"Given:\" the amount in the context and "
                   L"how many it is for. \"Asked:\" how many the question wants. \"Result:\" amount x asked / given = "
                   L"answer. Otherwise answer in one short sentence."
                 : L"Answer in one short sentence.",
             question);
    return out;
}

wchar_t *AskVerifyPrompt(const wchar_t *title, const wchar_t *text, const wchar_t *question,
                         const wchar_t *answer)
{
    size_t need = wcslen(title ? title : L"") + wcslen(text) + wcslen(question) + wcslen(answer) + 512;
    wchar_t *out = (wchar_t *)malloc(need * sizeof(wchar_t));
    if (!out) return NULL;
    /* Only the part the answer was found in: with all of them in view the model agrees with itself. */
    swprintf(out, need,
             L"Text from a note:\n%ls\n%ls\n\nQuestion: %ls\nProposed answer: %ls\n\n"
             L"The text may be about a similar but different thing than the question. Is the proposed answer "
             L"really what the text says about the thing asked? Reply with one word: yes or no.",
             title ? title : L"", text, question, answer);
    return out;
}

BOOL AskSaysNo(const wchar_t *reply)
{
    while (*reply && !iswalpha(*reply)) ++reply;
    return (reply[0] == L'n' || reply[0] == L'N') && (reply[1] == L'o' || reply[1] == L'O');
}

/* ---- Checking the answer ---------------------------------------------------- */

static BOOL IsSum(const Words *asked)
{
    static const wchar_t *const kSum[] = { L"owe", L"owes", L"between", L"total", L"altogether", L"difference",
                                           L"left" };
    for (int i = 0; i < (int)_countof(kSum); ++i) {
        if (Has(asked, kSum[i])) return TRUE;
    }
    return FALSE;
}

/* Is there a line, taken with the title and its table's heading, that holds `figure` together with
 * every month and number that was asked about? */
static BOOL SameLine(const AskNote *note, const Words *asked, const wchar_t *figure)
{
    const wchar_t *text = note->text ? note->text : L"";
    BOOL found = FALSE;
    for (const wchar_t *line = text; *line && !found;) {
        size_t n = wcscspn(line, L"\r\n");
        wchar_t *copy = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
        if (!copy) return FALSE;
        memcpy(copy, line, n * sizeof(wchar_t));
        copy[n] = L'\0';
        Words held = { 0 };
        Split(copy, &held);
        if (Has(&held, figure)) {
            size_t length = 0;
            const wchar_t *heading = Heading(text, line, &length);
            if (heading && length < n + 4096) {
                wchar_t *row = (wchar_t *)malloc((length + 1) * sizeof(wchar_t));
                if (row) {
                    memcpy(row, heading, length * sizeof(wchar_t));
                    row[length] = L'\0';
                    Split(row, &held);
                    free(row);
                }
            }
            if (note->title) Split(note->title, &held);
            found = TRUE;
            for (int i = 0; i < asked->count && found; ++i) {
                const Word *word = &asked->items[i];
                if ((word->figure || IsMonth(word->text)) && !Has(&held, word->text)) found = FALSE;
            }
        }
        free(held.items);
        free(copy);
        line += n;
        while (*line == L'\r' || *line == L'\n') ++line;
    }
    return found;
}

/* "What was the total?" when the note asked about has its total written down, and the figure answered is
 * on that line: that is read from the note, not worked out by the AI. The note asked about is the one that
 * holds more of the question's words than any other. "Total" only: "left" and "between" can be a sum of
 * their own even beside a written one. */
static BOOL Written(const AskNote *notes, const AskPart *parts, int count, const Words *asked, const Words *said)
{
    if (!Has(asked, L"total") && !Has(asked, L"altogether")) return FALSE;
    int best = -1, best_score = 0;
    BOOL tie = FALSE;
    for (int p = 0; p < count; ++p) {
        const AskNote *note = &notes[parts[p].note];
        Words held = { 0 };
        if (note->title) Split(note->title, &held);
        if (note->text) Split(note->text, &held);
        int score = 0;
        for (int i = 0; i < asked->count; ++i) {
            const wchar_t *word = asked->items[i].text;
            if (!IsCommon(word) && wcscmp(word, L"total") && wcscmp(word, L"altogether") && Has(&held, word)) ++score;
        }
        free(held.items);
        if (score > best_score) {
            best = parts[p].note;
            best_score = score;
            tie = FALSE;
        } else if (score == best_score && parts[p].note != best) {
            tie = TRUE;
        }
    }
    if (best < 0 || tie) return FALSE;

    Words totals = { 0 }; /* the words of that note's lines that say "total" */
    for (const wchar_t *line = notes[best].text ? notes[best].text : L""; *line;) {
        size_t n = wcscspn(line, L"\r\n");
        wchar_t *copy = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
        if (!copy) break;
        memcpy(copy, line, n * sizeof(wchar_t));
        copy[n] = L'\0';
        Words held = { 0 };
        Split(copy, &held);
        if (Has(&held, L"total") || Has(&held, L"altogether")) Split(copy, &totals);
        free(held.items);
        free(copy);
        line += n;
        while (*line == L'\r' || *line == L'\n') ++line;
    }
    BOOL figures = FALSE, all = TRUE;
    for (int i = 0; i < said->count; ++i) {
        const Word *word = &said->items[i];
        if (!word->figure || Has(asked, word->text)) continue;
        figures = TRUE;
        if (!Has(&totals, word->text)) all = FALSE;
    }
    free(totals.items);
    return figures && all;
}

static AskVerdict Check(const AskNote *notes, const AskPart *parts, int count, const wchar_t *question,
                        const wchar_t *answer, int *source)
{
    *source = -1;
    wchar_t lower[512];
    wcsncpy_s(lower, _countof(lower), answer, _TRUNCATE);
    CharLowerW(lower);
    if (AskIsRefusal(answer)) return ASK_NOT_FOUND;

    Words asked = { 0 }, said = { 0 };
    Split(question, &asked);
    Split(answer, &said);
    AskVerdict verdict = IsSum(&asked) || IsScaled(&asked) ? ASK_WORKED_OUT : ASK_UNCONFIRMED;
    BOOL written = verdict == ASK_WORKED_OUT && !IsScaled(&asked) && Written(notes, parts, count, &asked, &said);
    if (written) verdict = ASK_UNCONFIRMED;

    /* What the note has to hold: the names asked about, and the figures and names answered. */
    int facts = 0, plain = 0;
    for (int i = 0; i < said.count; ++i) {
        const Word *word = &said.items[i];
        if (IsCommon(word->text)) continue;
        if (word->figure || (word->capital && !Has(&asked, word->text))) ++facts;
        else if (!Has(&asked, word->text)) ++plain;
    }
    BOOL checking = verdict == ASK_UNCONFIRMED;
    int nearest = -1; /* of the notes that confirm, the part that reads most like the answer */
    for (int p = 0; p < count && checking; ++p) {
        const AskNote *note = &notes[parts[p].note];
        Words held = { 0 };
        if (note->title) Split(note->title, &held);
        if (note->text) Split(note->text, &held);
        BOOL all = TRUE;
        for (int i = 0; i < asked.count && all; ++i) {
            const Word *word = &asked.items[i];
            if (word->capital && !IsCommon(word->text) && !Has(&held, word->text)) all = FALSE;
        }
        int found = 0;
        for (int i = 0; i < said.count && all; ++i) {
            const Word *word = &said.items[i];
            if (IsCommon(word->text)) continue;
            BOOL fact = word->figure || (word->capital && !Has(&asked, word->text));
            if (fact && !Has(&held, word->text)) all = FALSE;
            if (all && word->figure && !Has(&asked, word->text) && !SameLine(note, &asked, word->text)) all = FALSE;
            if (!facts && !Has(&asked, word->text) && Has(&held, word->text)) ++found;
        }
        /* With no figure or name to hold on to, most of the answer's own words must be there. */
        if (all && !facts && (!plain || found * 3 < plain * 2)) all = FALSE;
        if (all) {
            Words part = { 0 };
            if (note->title) Split(note->title, &part);
            Split(parts[p].text, &part);
            int near_ = 0;
            for (int i = 0; i < said.count; ++i) {
                if (!IsCommon(said.items[i].text) && Has(&part, said.items[i].text)) near_ += 2;
            }
            for (int i = 0; i < asked.count; ++i) {
                if (!IsCommon(asked.items[i].text) && Has(&part, asked.items[i].text)) ++near_;
            }
            free(part.items);
            verdict = ASK_CONFIRMED;
            if (near_ > nearest) {
                nearest = near_;
                *source = p;
            }
        }
        free(held.items);
    }
    free(asked.items);
    free(said.items);
    if (written && verdict != ASK_CONFIRMED) verdict = ASK_WORKED_OUT;
    return verdict;
}

/* A copy written plainly: ordinals and the degree sign as below, and thousands commas out, so that
 * "73,000" becomes "73000". Only commas before exactly three digits count, after one to three digits that do not start with 0 ("0,500" is a decimal), and a run such
 * as "1,234,56" is a list and stays. NULL for NULL, or when there is no memory. */
static wchar_t *Bare(const wchar_t *text)
{
    wchar_t *copy = text ? _wcsdup(text) : NULL;
    if (!copy) return NULL;
    wchar_t *to = copy;
    for (const wchar_t *p = copy; *p;) {
        if (!IsDigit(*p)) {
            *to++ = *p++;
            continue;
        }
        const wchar_t *lead = p;
        while (IsDigit(*p)) ++p;
        const wchar_t *end = p;
        while (end[0] == L',' && IsDigit(end[1]) && IsDigit(end[2]) && IsDigit(end[3]) && !IsDigit(end[4])) end += 4;
        BOOL grouped = p - lead <= 3 && *lead != L'0' && end > p && !(end[0] == L',' && IsDigit(end[1]));
        while (lead < p) *to++ = *lead++;
        if (grouped) {
            for (; p < end; ++p) {
                if (*p != L',') *to++ = *p;
            }
        } else { /* the rest of the run too: its tail is not a figure of its own */
            while (p[0] == L',' && IsDigit(p[1])) {
                *to++ = *p++;
                while (IsDigit(*p)) *to++ = *p++;
            }
        }
    }
    *to = L'\0';
    /* "6th" is 6, and "220\x00B0""C" is 220C. */
    const wchar_t *from = copy;
    for (to = copy; *from;) {
        BOOL after = from > copy && IsDigit(to[-1]);
        if (after && *from == 0x00B0 && (from[1] == L'C' || from[1] == L'F')) {
            ++from;
        } else if (after && (!_wcsnicmp(from, L"st", 2) || !_wcsnicmp(from, L"nd", 2) ||
                             !_wcsnicmp(from, L"rd", 2) || !_wcsnicmp(from, L"th", 2)) && !IsWordChar(from[2])) {
            from += 2;
        } else {
            *to++ = *from++;
        }
    }
    *to = L'\0';
    return copy;
}

AskVerdict AskCheck(const AskNote *notes, const AskPart *parts, int count, const wchar_t *question,
                    const wchar_t *answer, int *source)
{
    AskVerdict verdict = Check(notes, parts, count, question, answer, source);
    if (verdict != ASK_UNCONFIRMED || count < 1 || count > ASK_PARTS) return verdict;
    /* Once more with both sides written plainly: a note says 73000 or "6 Feb" and the AI 73,000 or
     * "February 6th". Only a second try, so that nothing else reads differently, in the search least of all. */
    AskNote bare[ASK_PARTS] = { 0 };
    AskPart same[ASK_PARTS] = { 0 };
    wchar_t *asked = Bare(question), *said = Bare(answer);
    BOOL ok = asked && said;
    for (int p = 0; p < count; ++p) {
        const AskNote *note = &notes[parts[p].note];
        same[p].note = p;
        same[p].text = Bare(parts[p].text);
        bare[p].id = note->id;
        bare[p].title = Bare(note->title);
        bare[p].text = Bare(note->text);
        ok = ok && same[p].text && (bare[p].title || !note->title) && (bare[p].text || !note->text);
    }
    int found = -1;
    if (ok && Check(bare, same, count, asked, said, &found) == ASK_CONFIRMED) {
        verdict = ASK_CONFIRMED;
        *source = found;
    }
    for (int p = 0; p < count; ++p) {
        free(same[p].text);
        free(bare[p].title);
        free(bare[p].text);
    }
    free(asked);
    free(said);
    return verdict;
}

wchar_t *AskLine(const wchar_t *text, const wchar_t *question, const wchar_t *answer)
{
    Words asked = { 0 }, said = { 0 };
    Split(question ? question : L"", &asked);
    Split(answer ? answer : L"", &said);
    const wchar_t *best = NULL;
    size_t best_length = 0;
    int best_score = 0;
    for (const wchar_t *line = text ? text : L""; *line;) {
        size_t n = wcscspn(line, L"\r\n");
        wchar_t *copy = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
        if (!copy) break;
        memcpy(copy, line, n * sizeof(wchar_t));
        copy[n] = L'\0';
        Words held = { 0 };
        Split(copy, &held);
        int score = 0;
        /* what was answered says more about the line than what was asked */
        for (int i = 0; i < said.count; ++i) {
            const Word *word = &said.items[i];
            if (!IsCommon(word->text) && Has(&held, word->text)) score += word->figure ? 3 : 2;
        }
        for (int i = 0; i < asked.count; ++i) {
            if (!IsCommon(asked.items[i].text) && Has(&held, asked.items[i].text)) ++score;
        }
        if (score > best_score) {
            best = line;
            best_length = n;
            best_score = score;
        }
        free(held.items);
        free(copy);
        line += n;
        while (*line == L'\r' || *line == L'\n') ++line;
    }
    free(asked.items);
    free(said.items);
    if (!best) return NULL;
    wchar_t *out = (wchar_t *)malloc((best_length + 1) * sizeof(wchar_t));
    if (!out) return NULL;
    memcpy(out, best, best_length * sizeof(wchar_t));
    out[best_length] = L'\0';
    return out;
}

/* ---- JSON ------------------------------------------------------------------- */

char *AskJsonEscape(const wchar_t *text)
{
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *utf8 = (char *)malloc((size_t)bytes + 1);
    char *out = (char *)malloc((size_t)bytes * 6 + 1);
    if (!utf8 || !out || !bytes) {
        free(utf8);
        free(out);
        return NULL;
    }
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, bytes, NULL, NULL);
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)utf8; *p; ++p) {
        if (*p == '"' || *p == '\\') {
            out[o++] = '\\';
            out[o++] = (char)*p;
        } else if (*p < 0x20) {
            o += (size_t)sprintf_s(out + o, 7, "\\u%04x", *p);
        } else {
            out[o++] = (char)*p;
        }
    }
    out[o] = '\0';
    free(utf8);
    return out;
}

static int Hex4(const char *p)
{
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        char c = p[i];
        int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                  : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return -1;
        value = value * 16 + digit;
    }
    return value;
}

wchar_t *AskJsonString(const char *json, const char *key)
{
    size_t key_length = strlen(key);
    for (const char *p = strchr(json, '"'); p; p = strchr(p, '"')) {
        const char *name = ++p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) ++p;
            ++p;
        }
        if (!*p) return NULL;
        BOOL match = (size_t)(p - name) == key_length && memcmp(name, key, key_length) == 0;
        ++p;
        const char *v = p;
        while (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t') ++v;
        if (*v != ':') continue; /* it was a value, not a name */
        ++v;
        while (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t') ++v;
        if (!match) {
            p = v;
            if (*v == '"') { /* step over the value's text */
                for (p = v + 1; *p && *p != '"'; ++p) {
                    if (*p == '\\' && p[1]) ++p;
                }
                if (*p) ++p;
            }
            continue;
        }
        if (*v != '"') return NULL;
        size_t length = strlen(++v);
        char *utf8 = (char *)malloc(length * 2 + 1);
        if (!utf8) return NULL;
        size_t o = 0;
        for (; *v && *v != '"'; ++v) {
            if (*v != '\\' || !v[1]) {
                utf8[o++] = *v;
                continue;
            }
            char c = *++v;
            if (c == 'n') utf8[o++] = '\n';
            else if (c == 't') utf8[o++] = '\t';
            else if (c == 'r') utf8[o++] = '\r';
            else if (c == 'b' || c == 'f') utf8[o++] = ' ';
            else if (c == 'u' && Hex4(v + 1) >= 0) {
                wchar_t units[2];
                int n = 1;
                units[0] = (wchar_t)Hex4(v + 1);
                v += 4;
                if (units[0] >= 0xD800 && units[0] <= 0xDBFF && v[1] == '\\' && v[2] == 'u' && Hex4(v + 3) >= 0) {
                    units[n++] = (wchar_t)Hex4(v + 3);
                    v += 6;
                }
                o += (size_t)WideCharToMultiByte(CP_UTF8, 0, units, n, utf8 + o, 8, NULL, NULL);
            } else utf8[o++] = c;
        }
        utf8[o] = '\0';
        int chars = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
        wchar_t *out = (wchar_t *)malloc((size_t)chars * sizeof(wchar_t));
        if (out) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, chars);
        free(utf8);
        return out;
    }
    return NULL;
}

/* ---- Pictures --------------------------------------------------------------- */

static int HexValue(BYTE c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

void AskRtfPictures(const BYTE *rtf, size_t length, AskPictureFound found, void *context)
{
    for (size_t i = 0; i + 5 < length; ++i) {
        if (memcmp(rtf + i, "\\pict", 5) != 0) continue;
        BOOL png = FALSE, jpeg = FALSE;
        BYTE *data = NULL;
        size_t size = 0, capacity = 0;
        int depth = 0, high = -1;
        size_t p = i + 5;
        while (p < length) {
            BYTE c = rtf[p];
            if (c == '{') {
                ++depth;
                ++p;
            } else if (c == '}') {
                if (depth == 0) break;
                --depth;
                ++p;
            } else if (c == '\\') {
                size_t start = ++p;
                while (p < length && ((rtf[p] >= 'a' && rtf[p] <= 'z') || rtf[p] == '*')) ++p;
                if (p - start == 7 && memcmp(rtf + start, "pngblip", 7) == 0) png = TRUE;
                if (p - start == 8 && memcmp(rtf + start, "jpegblip", 8) == 0) jpeg = TRUE;
                while (p < length && (rtf[p] == '-' || (rtf[p] >= '0' && rtf[p] <= '9'))) ++p;
                if (p < length && rtf[p] == ' ') ++p;
            } else {
                int value = depth == 0 ? HexValue(c) : -1;
                ++p;
                if (value < 0) continue;
                if (high < 0) {
                    high = value;
                    continue;
                }
                if (size == capacity) {
                    size_t wider = capacity ? capacity * 2 : 65536;
                    BYTE *grown = (BYTE *)realloc(data, wider);
                    if (!grown) break;
                    data = grown;
                    capacity = wider;
                }
                data[size++] = (BYTE)(high * 16 + value);
                high = -1;
            }
        }
        if ((png || jpeg) && size > 8) found(context, data, size, jpeg);
        free(data);
        i = p ? p - 1 : p;
    }
}
