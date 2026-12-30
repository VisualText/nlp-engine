#include "prim/unicu.h"

#include "unicode/uscript.h"

#include <string.h>

using namespace unicu;

bool unicu::isAlphabetic(UChar32 c) {
	return u_isUAlphabetic(c);
}

// Marks written on or around the letter before them: accents, vowel signs,
// tone marks, viramas (general category M). Unicode counts many of them as
// not alphabetic, but they are part of the word they are in.
bool unicu::isMark(UChar32 c) {
	return (U_GET_GC_MASK(c) & U_GC_M_MASK) != 0;
}

// The invisible joiners written inside Persian, Sinhala and other words to
// choose the shape of a letter. They do not end a word (UAX #29).
bool unicu::isJoiner(UChar32 c) {
	return u_hasBinaryProperty(c, UCHAR_JOIN_CONTROL) != 0;
}

bool unicu::isDigit(UChar32 c) {
	return u_isdigit(c);
}

bool unicu::isWhiteSpace(UChar32 c) {
	return u_isUWhiteSpace(c);
}

bool unicu::isPunct(UChar32 c) {
	return u_ispunct(c) || isPunct128(c);
}

bool unicu::isPunct128(UChar32 c) {
	return (
		(33 <= c && c <= 47) ||
		(60 <= c && c <= 62) ||
		(94 <= c && c <= 96) ||
		(124 <= c && c <= 127)
	);
}

// Printable symbol characters: currency ($ EUR GBP JPY), math, modifier, and
// other symbols. Tokenizers treat these like punctuation instead of dropping
// them into the PNCTRL (control-char) bucket -- see #500.
bool unicu::isSymbol(UChar32 c) {
	switch (u_charType(c)) {
		case U_CURRENCY_SYMBOL:
		case U_MATH_SYMBOL:
		case U_MODIFIER_SYMBOL:
		case U_OTHER_SYMBOL:
			return true;
		default:
			return false;
	}
}

bool unicu::isSingle(UChar32 c) {
	return isChinese(c) || isEmoji(c);
}

// A letter of the Han script. Chinese is written without spaces, so the
// tokenizers make a token of each one.					// #908
bool unicu::isChinese(UChar32 c) {
	UErrorCode err = U_ZERO_ERROR;
	return c >= 0x80 && uscript_getScript(c, &err) == USCRIPT_HAN && u_isUAlphabetic(c);
}

// A letter of a language written without spaces between words: Thai, Lao,
// Khmer, Burmese and the scripts like them (Unicode's line breaking class for
// them is SA), Chinese and Japanese.					// #909
bool unicu::isUnspaced(UChar32 c) {
	if (c < 0x0E00 || !u_isUAlphabetic(c))
		return false;
	return u_getIntPropertyValue(c, UCHAR_LINE_BREAK) == U_LB_COMPLEX_CONTEXT
		|| uscript_hasScript(c, USCRIPT_HAN)
		|| uscript_hasScript(c, USCRIPT_HIRAGANA)
		|| uscript_hasScript(c, USCRIPT_KATAKANA);
}

unicu::WordBreaks::~WordBreaks() {
	iter_.reset();			// Before the text it reads.
	if (text_)
		utext_close(text_);
}

bool unicu::WordBreaks::open(const char *text, int32_t length) {
	UErrorCode err = U_ZERO_ERROR;
	text_ = utext_openUTF8(text_, text, length, &err);
	if (U_FAILURE(err))
		return false;
	iter_.reset(icu::BreakIterator::createWordInstance(icu::Locale::getRoot(), err));
	if (U_FAILURE(err) || !iter_) {
		iter_.reset();
		return false;
	}
	iter_->setText(text_, err);
	return U_SUCCESS(err) != 0;
}

int32_t unicu::WordBreaks::next(int32_t start) {
	return iter_ ? iter_->following(start) : icu::BreakIterator::DONE;
}

// Emoji by Unicode's properties. Emoji that are also ordinary text signs stay
// what they were: letterlike and punctuation ones, (c) (R) TM !! and so on,
// which come before the arrows (U+2190).				// #908
// ICU 62 added Extended_Pictographic. The Linux Python wheels build with ICU
// 60, where the Emoji property comes closest.				// #914
#if U_ICU_VERSION_MAJOR_NUM >= 62
#define UNICU_PICTOGRAPHIC UCHAR_EXTENDED_PICTOGRAPHIC
#else
#define UNICU_PICTOGRAPHIC UCHAR_EMOJI
#endif

bool unicu::isEmoji(UChar32 c) {
	if (c < 0x2190)
		return false;
	return u_hasBinaryProperty(c, UCHAR_EMOJI_PRESENTATION)
		|| u_hasBinaryProperty(c, UCHAR_EMOJI_MODIFIER)
		|| (u_hasBinaryProperty(c, UNICU_PICTOGRAPHIC) && !u_ispunct(c));
}

bool unicu::isEmojiJoiner(UChar32 c) {
	return (
		0x200D == c
	);
}

// What goes on with the emoji before it: a variation selector, a skin tone,
// or the tags that spell the region of a flag.
bool unicu::isEmojiVariation(UChar32 c) {
	return u_hasBinaryProperty(c, UCHAR_VARIATION_SELECTOR)
		|| u_hasBinaryProperty(c, UCHAR_EMOJI_MODIFIER)
		|| ublock_getCode(c) == UBLOCK_TAGS;
}

bool unicu::isUpper(UChar32 c) {
	return u_isupper(c);
}

bool unicu::isLower(UChar32 c) {
	return u_islower(c);
}

// First character of a UTF-8 string; 0 if none. UP next - offset of the second.
static inline UChar32 firstChar(const _TCHAR *str, int32_t &next) {
	next = 0;
	if (!str || !*str)
		return 0;
	if ((unsigned char) *str < 0x80) {		// ASCII needs no decoding.
		next = 1;
		return (unsigned char) *str;
	}
	UChar32 c;
	U8_NEXT(str, next, -1, c);				// -1: null-terminated.
	return c;
}

// First character of a string, for testing with the functions above; 0 if none.
UChar32 unicu::firstChar(const _TCHAR *str) {
	int32_t next;
	return ::firstChar(str, next);
}

// The string with its first letter made a capital.
std::string unicu::upperFirst(const _TCHAR *str) {
	int32_t next;
	std::string out;
	UChar32 c = ::firstChar(str, next);
	if (!next)
		return out;
	if (c < 0)						// Not UTF-8: leave it alone.
		return str;
	icu::UnicodeString((UChar32) u_totitle(c)).toUTF8String(out);
	return out + (str + next);
}

// The string with case differences removed, one character for one character.
std::string unicu::foldCase(const _TCHAR *str) {
	std::string out;
	if (!str)
		return out;
	int32_t length = (int32_t) strlen(str);
	int32_t i = 0;
	UChar32 c;
	while (i < length) {
		int32_t start = i;
		U8_NEXT(str, i, length, c);
		if (c < 0)
			out.append(str + start, i - start);
		else if (c < 0x80)
			out += (char) u_foldCase(c, U_FOLD_CASE_DEFAULT);
		else
			icu::UnicodeString((UChar32) u_foldCase(c, U_FOLD_CASE_DEFAULT)).toUTF8String(out);
	}
	return out;
}

// Is the first character of a string upper case? Looking at the first byte
// alone, as _xCAP, [cap] and $cap did, says no to every letter outside ASCII.
bool unicu::firstIsUpper(const _TCHAR *str) {
	int32_t next;
	return unicu::isUpper(::firstChar(str, next));
}

bool unicu::firstIsLower(const _TCHAR *str) {
	int32_t next;
	return unicu::isLower(::firstChar(str, next));
}

// Is the string a single letter, with any marks on it?
bool unicu::isOneLetter(const _TCHAR *str) {
	int32_t next;
	UChar32 c = ::firstChar(str, next);
	if (!next || !unicu::isAlphabetic(c))
		return false;
	while (str[next]) {
		U8_NEXT(str, next, -1, c);
		if (!unicu::isMark(c))
			return false;
	}
	return true;
}

// True if every character of a UTF-8 string passes the test; true for "".
// The loop runs over BYTES, as U8_NEXT does. Bounding it by a count of
// characters or UTF-16 units goes wrong on anything but ASCII: too few and
// the end of the string is never looked at, too many and the terminating
// null is tested as if it were a character.
static bool allChars(const _TCHAR *str, bool (*test)(UChar32)) {
	int32_t length = (int32_t) strlen(str);
	int32_t i = 0;
	UChar32 c;
	while (i < length) {
		U8_NEXT(str, i, length, c);
		if (!test(c))
			return false;
	}
	return true;
}

static bool isAlphaOrMark(UChar32 c) {
	return unicu::isAlphabetic(c) || unicu::isMark(c) || unicu::isJoiner(c);
}

static bool isLowerOrMark(UChar32 c) {
	return unicu::isLower(c) || unicu::isMark(c) || unicu::isJoiner(c);
}

static bool isUpperOrMark(UChar32 c) {
	return unicu::isUpper(c) || unicu::isMark(c) || unicu::isJoiner(c);
}

// Is a string what the tokenizer takes for one word: a letter, then letters
// and marks? True for "".
bool unicu::isStrAlphabetic(_TCHAR *str) {
	int32_t next;
	UChar32 c = ::firstChar(str, next);
	return !next || (unicu::isAlphabetic(c) && allChars(str, isAlphaOrMark));
}

bool unicu::isStrLower(_TCHAR *str) {
	return allChars(str, isLowerOrMark);
}

bool unicu::isStrUpper(_TCHAR *str) {
	return allChars(str, isUpperOrMark);
}

// Does any letter of a string have a capital form that it is in? No for the
// scripts without case: Arabic, Hebrew, Chinese, Hindi, ...
bool unicu::hasUpper(const _TCHAR *str) {
	int32_t length = (int32_t) strlen(str);
	int32_t i = 0;
	UChar32 c;
	while (i < length) {
		U8_NEXT(str, i, length, c);
		if (unicu::isUpper(c) || u_istitle(c))
			return true;
	}
	return false;
}

bool unicu::isStrWhiteSpace(_TCHAR *str) {
	return allChars(str, unicu::isWhiteSpace);
}

int unicu::strLen(const UChar *str) {
	return u_strlen(str);
}

int unicu::strCmp(_TCHAR *str1, _TCHAR *str2) {
	icu::UnicodeString ustr1 = icu::UnicodeString::fromUTF8(icu::StringPiece(str1));
	const UChar *strBuff1 = reinterpret_cast<const UChar *>(ustr1.getTerminatedBuffer());
	icu::UnicodeString ustr2 = icu::UnicodeString::fromUTF8(icu::StringPiece(str2));
	const UChar *strBuff2 = reinterpret_cast<const UChar *>(ustr2.getTerminatedBuffer());
	return u_strcasecmp(strBuff1, strBuff2, U_COMPARE_IGNORE_CASE);
}

UChar *unicu::contains(_TCHAR *str1, _TCHAR *str2, bool noCase=true) {
	icu::UnicodeString ustr1 = icu::UnicodeString::fromUTF8(icu::StringPiece(str1 ));
	if (noCase)
		ustr1.toLower();
	const UChar *strBuff1 = reinterpret_cast<const UChar *>(ustr1.getTerminatedBuffer());
	icu::UnicodeString ustr2 = icu::UnicodeString::fromUTF8(icu::StringPiece(str2));
	if (noCase)
		ustr2.toLower();
	const UChar *strBuff2 = reinterpret_cast<const UChar *>(ustr2.getTerminatedBuffer());
	return u_strstr(strBuff2,strBuff1);
}

bool unicu::isCaps(const UChar *str) {
	int32_t length = unicu::strLen(str);
	int32_t i = 0;
	UChar32 c;
	while (i < length) {
		U16_NEXT(str, i, length, c);
		if (unicu::isLower(c))
			return false;
	}
	return true;
}

bool unicu::isNumeric(_TCHAR *str) {
	return allChars(str, unicu::isDigit);
}

int unicu::charToDigit(UChar ch)
{
	switch (ch)
		{
		case '0':	return 0;
		case '1':	return 1;
		case '2':	return 2;
		case '3':	return 3;
		case '4':	return 4;
		case '5':	return 5;
		case '6':	return 6;
		case '7':	return 7;
		case '8':	return 8;
		case '9':	return 9;
		default:
			return 0;
		}
}

// Digits of any script: isDigit() accepts them all, so they must count.
bool unicu::strToLong(_TCHAR *str, long long &num)
{
	if (str[0] == '\0')
		return false;

	int32_t length = (int32_t) strlen(str);
	int32_t i = 0;
	UChar32 c;
	num = 0;
	while (i < length) {
		U8_NEXT(str, i, length, c);
		if (!unicu::isDigit(c))
			return false;
		num = 10 * num + u_charDigitValue(c);
	}
	return true;
}
