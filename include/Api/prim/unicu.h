#ifndef NLP_INCLUDE_API_PRIM_UNICU_H
#define NLP_INCLUDE_API_PRIM_UNICU_H

#include "unicode/unistr.h"
#include "unicode/schriter.h"
#include "unicode/uchriter.h"
#include "unicode/utf8.h"
#include "unicode/uchar.h"
#include "unicode/ustring.h"
#include "unicode/coll.h"
#include "unicode/ucasemap.h"
#include "unicode/brkiter.h"
#include "unicode/locid.h"
#include "unicode/utext.h"

#include <memory>
#include <string>

#ifdef LINUX
#include <my_tchar.h>
#else
#include <tchar.h>
#endif

using namespace icu;

namespace unicu
{
    bool isAlphabetic(UChar32 c);
    bool isMark(UChar32 c);
    bool isJoiner(UChar32 c);
    bool isDigit(UChar32 c);
    bool isWhiteSpace(UChar32 c);
    bool isPunct(UChar32 c);
    bool isPunct128(UChar32 c);
    bool isSymbol(UChar32 c);
    bool isSingle(UChar32 c);
    bool isChinese(UChar32 c);
    bool isUnspaced(UChar32 c);
    bool isEmoji(UChar32 c);
    bool isEmojiJoiner(UChar32 c);
    bool isEmojiVariation(UChar32 c);
    bool isUpper(UChar32 c);
    bool isLower(UChar32 c);
    UChar32 firstChar(const _TCHAR *str);
    bool firstIsUpper(const _TCHAR *str);
    bool firstIsLower(const _TCHAR *str);
    std::string upperFirst(const _TCHAR *str);
    std::string foldCase(const _TCHAR *str);
    bool isOneLetter(const _TCHAR *str);
    bool isStrLower(_TCHAR *str);
    bool isStrUpper(_TCHAR *str);
    bool hasUpper(const _TCHAR *str);
    bool isStrWhiteSpace(_TCHAR *str);
    bool isStrAlphabetic(_TCHAR *str);
    int strLen(const UChar *str);
    int strCmp(_TCHAR *str1, _TCHAR *str2);
    UChar *contains(_TCHAR *str1, _TCHAR *str2, bool noCase);
    bool isCaps(const UChar *str);
    bool isNumeric(_TCHAR *str);
    bool strToLong(_TCHAR *str, long long &num);
    int charToDigit(UChar ch);

    // Where the words of a UTF-8 text begin and end, by ICU's dictionaries
    // for the languages written without spaces between words. (#909)
    class WordBreaks
    {
    public:
        WordBreaks() : text_(0) {}
        ~WordBreaks();
        bool open(const char *text, int32_t length);	// Text must outlive this.
        int32_t next(int32_t start);	// First boundary after a byte offset.
    private:
        WordBreaks(const WordBreaks &);
        WordBreaks &operator=(const WordBreaks &);
        std::unique_ptr<icu::BreakIterator> iter_;
        UText *text_;
    };
}


#endif // NLP_INCLUDE_API_PRIM_UNICU_H
