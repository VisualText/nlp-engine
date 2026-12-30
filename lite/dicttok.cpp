/*******************************************************************************
Copyright (c) 2011 by Text Analysis International, Inc.
All rights reserved.
********************************************************************************
*
* NAME:	DICTTOK.CPP
* FILE:	lite\tok.cpp
* CR:		07/29/11 AM.
* SUBJ:	Tokenization.
* NOTE:	(1) Copy the TOK.cpp pass.
*			(2) Clean it up to look more like the CMLTOK pass.
*			(3) Save that off as something like SIMPLETOK, to serve as a template.
*			(4) Include the "Unicode issues" in this one.
*			Because CMLTOK is nicely structured for building complex tokenizers and
*			parse trees. (eg, with pages, lines, blobs of tokens, and so on.)
*
*******************************************************************************/

#include "StdAfx.h"
#include "machine.h"	// 10/25/06 AM.
#include "lite/global.h"
#include "u_out.h"		// 01/19/06 AM.
#include "consh/libconsh.h"
#include "consh/cg.h"
#include "htab.h"
#include "kb.h"
//#include "lite/global.h"
#include "inline.h"		// 05/19/99 AM.
#include "lite/lite.h"				// 07/07/03 AM.
#include "dlist.h"					// 07/07/03 AM.
#include "node.h"				// 07/07/03 AM.
#include "tree.h"				// 07/07/03 AM.
#include "lite/iarg.h"		// 05/14/03 AM.
#include "str.h"				// 02/26/01 AM.
#include "unicode/uchar.h"	// u_toupper (#386).
#include "unicode/utf8.h"
#include "io.h"
#include "node.h"	// 07/07/03 AM.
#include "parse.h"
#include "ana.h"
#include "Eana.h"				// 02/26/01 AM.
#include "nlp.h"				// 06/25/03 AM.
#include "ivar.h"
#include "ipair.h"

#include "pn.h"
#include "prim/libprim.h"
#include "kbm/libkbm.h"
#include "kbm/sym_s.h"
#include "kbm/sym.h"
#include "kbm/con_s.h"
#include "kbm/con_.h"
#include "kbm/ptr_s.h"
#include "kbm/ptr.h"

#ifdef UNICODE
#include "utypes.h"	// 03/03/05 AM.
#include "uchar.h"
#endif

#include "dicttok.h"
#include "readings.h"

// For pretty printing the algorithm name.
static _TCHAR algo_name[] = _T("dicttok");

// Room for the lowercase form of any token. internTok() keeps a token under
// MAXSTR bytes, and lowercasing can make UTF-8 text up to 3 times as long. With
// MAXSTR bytes, a word of 256 Cyrillic letters overflowed the stack.
#define LCSIZ (3 * MAXSTR + 4)

// Look up the Capitalized form of a lowercase word ("jumps" -> "Jumps").
// Single-word lookups try the token as written, then lowercase; a .dict
// entry written "Jumps" was found only by the exact token "Jumps", never by
// "JUMPS" or "jumps" (#386). Trying the Capitalized form as a last resort
// finds it without merging entries that differ only by case.	// 10/13/26 DD.
static CONCEPT *findCapitalized(CG *cg, const _TCHAR *lc)
{
	if (!lc || !*lc)
		return NULL;
	int32_t length = (int32_t)_tcslen(lc);
	int32_t i = 0;
	UChar32 c;
	U8_NEXT(lc, i, length, c);
	if (c < 0 || u_toupper(c) == c)
		return NULL;					// Nothing to capitalize.
	_TCHAR buf[MAXSTR];
	int32_t o = 0;
	UBool err = false;
	U8_APPEND((uint8_t *)buf, o, (int32_t)(MAXSTR - 1), u_toupper(c), err);
	if (err || o + (length - i) >= MAXSTR)
		return NULL;
	_tcscpy(&buf[o], &lc[i]);
	// In memory only: a miss here must not search the *full files or land in
	// missing-words.log -- this runs for every word the dictionary lacks.
	return cg->findWordInMemory(buf);
}

/********************************************
* FN:		Special Functions for DICTTok class.
* CR:		10/09/98 AM.
********************************************/

DICTTok::DICTTok()			// Constructor
	: Algo(algo_name /*, 0 */)
{
bad_ = false;					// 01/15/99 AM.
zapwhite_ = false;			// 08/16/11 AM.
//parse = 0;
lines_ = tabs_ = 0;	// 08/16/11 AM.
tottabs_ = 0;
totlines_ = 1;	// Every text has minimum 1 line.
totlowers_ = totcaps_ = totuppers_ = totnums_ = 0;
token_ = new Tok();
}

DICTTok::DICTTok(const DICTTok &orig)			// Copy constructor	// 12/03/98 AM.
{
name = orig.name;
//parse = orig.parse;			// 12/04/98 AM.
debug_ = orig.debug_;
bad_ = orig.bad_;
zapwhite_ = orig.zapwhite_;
lines_ = tabs_ = 0;
tottabs_ = 0;
totlines_ = 1;
totlowers_ = totcaps_ = totuppers_ = totnums_ = 0;
token_ = new Tok(*orig.token_);
}

#ifdef OLD_
DICTTok::DICTTok(			// Constructor that does it all.
	Parse *p
	)
	: Algo(p)
{
//parse = p;

// PERFORM TOKENIZATION.
//Tokenize();
}
#endif

/********************************************
* FN:		Access functions
********************************************/

//Parse		*DICTTok::getParse() { return parse; }
bool		DICTTok::getBad()		{return bad_;}				// 01/15/99 AM.
bool		DICTTok::getZapwhite()		{return zapwhite_;}		// 08/16/11 AM.


/********************************************
* FN:		Modify functions
********************************************/

//void DICTTok::setParse(Parse *x) { parse = x; }
void		DICTTok::setBad(bool x)	{bad_		= x;}			// 01/15/99 AM.
void		DICTTok::setWords(bool x)	{token_->setWords(x);}	// #909
void		DICTTok::setZapwhite(bool x)	{zapwhite_		= x;}			// 08/16/11 AM. AM.

/********************************************
* FN:		DUP
* CR:		12/03/98 AM.
* SUBJ:	Duplicate the given Algo object.
* NOTE:	Don't know a better way to have a base pointer duplicate the
*			object that it points to!
********************************************/

Algo &DICTTok::dup()
{
DICTTok *ptr;
ptr = new DICTTok(*this);					// Copy constructor.
//ptr = new Pat();
//ptr->setName(this->name);
//ptr->setParse(this->parse);
return (Algo &) *ptr;
}


/********************************************
* FN:		SETUP
* CR:		12/04/98 AM.
* SUBJ:	Set up Algo as an analyzer pass.
* ARG:	s_data = This is an argument from the analyzer sequence file,
*		   if any, for the current pass.
********************************************/

void DICTTok::setup(_TCHAR *s_data)
{
// No arguments to this pass in sequence file.
}


/********************************************
* FN:		EXECUTE
* CR:		10/12/98 AM.
* SUBJ:	Perform the tokenization.
* ASS:	text is in place, and tree should be empty.
* NOTE:	Will make this a virtual function in Pass class.
********************************************/

bool DICTTok::Execute(Parse *parse, Seqn *seqn)
{
// Initialize the tokenizer.
initTok(parse);

// Ignore the pass data.
Tokenize(parse);

return finTok();	// Final cleanups for pass.
}


/********************************************
* FN:		TOKENIZE
* CR:		10/09/98 AM.
* SUBJ:	Perform the tokenization.
* RET:	ok - true if ok, false if failure.
* ASS:	text is in place, and tree should be empty.
********************************************/

bool DICTTok::Tokenize(Parse *parse)
{

//////////////////////////////////////////////////////////
// Traverse buffer, creating a node for every token found.
//////////////////////////////////////////////////////////

_TCHAR *buf = text_;			// For traversing text.
int32_t start = 0;			// Count offset of current char.
Node<Pn> *last = 0;			// Last token node.	// FIX. ZERO INIT.	// 08/28/11 AM.
StringPiece sp(text_);
const char *s = sp.data();

int32_t ustart = 0;	// [UNICODE]

prevwh_ = false;	// No whitespace before first token.	// 08/16/11 AM.

// Bookkeep line numbers for debug.										// 05/17/01 AM.
long line = 1;
long len  = parse->getLength();

token_->startWords(s, len);		// #909

// Get first token and attach to tree.
FirstToken(tree_, htab_, &buf, s, len, start, ustart, last, line);

// Continue getting tokens.
while (*buf)
	{
	if (!NextToken(tree_, htab_, &buf, s, len, start, ustart, last, line))
		{
		token_->endWords();
		return false;															// 01/26/02 AM.
		}
	}
token_->endWords();

// Match dict file
ApplyDictFiles();

return true;																	// 01/26/02 AM.
}

bool DICTTok::ApplyDictFiles() {
	Node<Pn> *root = tree_->getRoot();
	Node<Pn> *node = root->pDown;
	Node<Pn> *last = NULL;
	Node<Pn> *curr = NULL;
	CONCEPT *con = NULL;
	_TCHAR *name, *suggested, *str, *lcstr;
	bool reduceIt = false;
	_TCHAR buf[LCSIZ];
	_TCHAR conName[MAXSTR];
	bool litFlag = false;

	while (node) {
		name = node->data.getName();
		con = cg_->findWordConcept(name);
		if (con) {
			lcstr = name;
		} else {
			lcstr = str_to_lower(name,buf);
			con = cg_->findWordConcept(lcstr);
		}
		CON *c = (CON *)con;

		// A token the dictionary splits into words (#426): replace it with
		// the words and go on from the first of them.
		if (con && splitToken(node, con))
			continue;

		int length = 0;
		CONCEPT *end = NULL;
		Node<Pn> *endNode = token_->getWords()
			? matchWords(con,node,&end,length)				// #909
			: MatchLongest(con,node,&end,length,0);
		if (length == 1 && end != con && splitToken(node, end))
			continue;			// Found only by matchWords.
		ATTR *attrs = cg_->findAttrs(end);
		if (endNode && end && attrs) {
			CON *e = (CON *)end;

			// A phrase whose words become one token (#434): look the joined
			// token up in turn, so "hotrod s=vehicle" applies to it.
			if (length > 1 && cg_->findVals(end, _T("join"))) {
				VAL *jv = cg_->findVals(end, _T("join"));
				long long jnum = 1;
				if (cg_->isValNum(jv))
					cg_->popVal(jv, jnum);
				Node<Pn> *joined = jnum ? joinPhrase(node, endNode, end) : 0;
				if (joined) {
					node = joined;
					continue;
				}
			}

			// Construct phrase text from the end up
			std::string text = "";
			CONCEPT *start = end;
			while (start) {
				cg_->conceptName(start,conName);
				std::string word = conName;
				text = word + " " + text;
				if (con == start)
					break;
				start = cg_->Up(start);
			}

			con = end;
			Pn *pnEnd = (Pn *)endNode;
			litFlag = false;

			VAL *vals = cg_->findVals(con, _T("s"));
			if (!vals) {
				vals = cg_->findVals(con, _T("l"));
				litFlag = true;
			}
			std::string sugg;		// Any length. (#861)
			bool reduces = true;
			if (vals) {
				suggested = popsval(vals);
				sugg = std::string(litFlag ? "" : "_") + (suggested ? suggested : "");
				// The reader gives s=phrase to an entry it keeps as several
				// concepts, such as a Chinese word. As one token, it is a word.
				if (token_->getWords() && length == 1 && sugg == "_phrase")	// #909
					reduces = false;
			} else if (length > 1) {
				sugg = "_phrase";
			} else {
				reduces = false;
			}
			_TCHAR *suggName = (_TCHAR *) sugg.c_str();

			Pn *pn = node->getData();

			if (reduces) {
				long start = pn->getStart();
				long end = pnEnd->getEnd();
				long ustart = pn->getUstart();
				long uend = pnEnd->getUend();
				long line = pn->getLine();

				// Make new suggested node
				Sym *sym = internTok(suggName, _tcslen(suggName), htab_, lcstr);
				str = sym->getStr();
				Node<Pn>* suggestedN = Pn::makeTnode(start, end, ustart, uend, PNNODE, suggName, str, sym, line);

				// Rewire the tree branches
				Node<Pn>* lefty = node->Left();
				if (lefty) {
					suggestedN->setLeft(lefty);
					lefty->setRight(suggestedN);
				} else {
					tree_->insertDown(*suggestedN,*root_);
				}
				if (endNode->pRight) {
					suggestedN->setRight(endNode->pRight);
					endNode->pRight->setLeft(suggestedN);
				}
				suggestedN->setDown(node);
				node->setUp(suggestedN);
				node->setLeft(0);
				endNode->setRight(0);

				// Transfer NL and NOSP to the parent if there are there
				copyAttrsToSuggested(pn, suggestedN, endNode);

				// The phrase's text is the input text it spans: point into the
				// input buffer at its first token, as every other node does.
				// It used to point at the matched dictionary entry rebuilt with
				// spaces between tokens, so $text was lowercased, spaced and cut
				// to the span's length -- "well-known" read "well - kno" and
				// "New York" read "new york".					// 10/13/26 DD.
				suggestedN->getData()->setText(pn->getText());

				// Attributes for every node of this name, from a dictionary
				// line such as "_bridge type=location" (#417). The entry's
				// own attributes, applied next, win over them.
				if (suggName[0] == '_') {
					CONCEPT *shared = cg_->findWordInMemory(suggName);
					if (shared)
						applyAttrs(suggestedN, shared);
				}

				findAttrs(suggestedN, con, name, true);
				node = suggestedN;
				pn = node->getData();
			}

			pn->setFired(true);
		}

		last = node;
		if (node)
			node = node->pRight;
	}

	return true;
}

/********************************************
* FN:		APPLYTOSUBTREE
* CR:		09/13/26 DD.
* SUBJ:	Run this pass's dictionary step on part of an existing tree.
* NOTE:	For an analyzer run by callanalyzer(), which works on a node of
*			its caller's tree and must not rebuild it. Every token under top
*			is looked up -- lazily loaded *full dictionaries included -- and
*			given its dictionary attributes, then multi-word dictionary
*			phrases are matched among top's children.
********************************************/

bool DICTTok::applyToSubtree(Parse *parse, Node<Pn> *top)
{
if (!parse || !top)
	return false;

parse_ = parse;
cg_ = parse->getAna()->getCG();
htab_ = parse->htab_;
Tree<Pn> subtree(top);		// Does not own the nodes.
tree_ = &subtree;
root_ = top;

lookupTokens(top->Down());
ApplyDictFiles();

tree_ = 0;
root_ = 0;
return true;
}

// Give every token in a list of nodes, and beneath them, its dictionary
// attributes.
void DICTTok::lookupTokens(Node<Pn> *node)
{
_TCHAR buf[LCSIZ];
for (; node; node = node->Right())
	{
	Pn *pn = node->getData();
	if (pn->getType() == PNNODE)
		{
		lookupTokens(node->Down());
		continue;
		}
	_TCHAR *name = pn->getName();
	if (pn->getType() == PNWHITE || !name || !*name)
		continue;
	CONCEPT *con = cg_->findWordConcept(name);
	if (!con)
		con = cg_->findWordConcept(str_to_lower(name, buf));
	if (!con)
		con = findCapitalized(cg_, buf);	// #386.
	if (token_->getWords() && !cg_->findAttrs(con))		// #909
		{
		CONCEPT *end = 0;
		int length = 0;
		if (matchWords(con, node, &end, length) && length == 1)
			con = end;
		}
	findAttrs(node, con, name, false);
	morphAttrs(node, con, name);
	}
}

Node<Pn>* DICTTok::MatchLongest(CONCEPT *con, Node<Pn> *parentN, CONCEPT **end, int &length, int level) {
	_TCHAR conName[MAXSTR];
	CONCEPT *next = con;
	CON *c = (CON *)next;
	Node<Pn> *pn = parentN;
	int len = length + 1;

	while (next && parentN) {
		cg_->conceptName(next, conName);
		if (!parentN) {
			break;
		}
		Pn *parentPN = &(parentN->data);
		_TCHAR *pnName = parentPN->getName();
		if (parentPN->getType() == PNWHITE) {
			parentN = parentN->pRight;
		}
		else {
			if (!strcmp_i(conName, pnName)) {	// Any alphabet.	// #903
				*end = next;
				length = len;
				pn = parentN;

				if (cg_->Down(con)) {
					CONCEPT *cn = cg_->Down(con);
					Node<Pn>*p = parentN->pRight;
					CONCEPT *e = NULL;
					int l = len;
					Node<Pn> *match = MatchLongest(cn,p,&e,l,level+1);
					if (match && l > len) {
						*end = e;
						length = l;
						pn = match;
					}
				} else if (level == 0)
					return pn;
			}
			next = cg_->Next(next);
			con = next;
		}
	}
	return pn;
}

/********************************************
* FN:		MATCHWORDS
* SUBJ:	Longest dictionary entry at a token, for "dicttok words". (#909)
* RET:	Its last token, or 0. END gets the entry's concept and LENGTH the
*			number of tokens. CON is the token's own concept, if it has one.
* NOTE:	A .dict entry is kept as the reader cut it, which is not how ICU
*			cuts the text: Chinese one concept per character, Thai one concept
*			for the whole entry. So text written without spaces is compared by
*			letters, and an entry matches if it ends where a token ends. An
*			entry can start with any letters the text starts with.
********************************************/

static const int MATCHTOKS = 8;	// Tokens the first word of an entry can span.

static bool unspaced(Node<Pn> *node) {
	Pn *pn = node->getData();
	return pn->getType() == PNALPHA && pn->getName()
		&& unicu::isUnspaced(unicu::firstChar(pn->getName()));
}

Node<Pn> *DICTTok::matchWords(CONCEPT *con, Node<Pn> *node, CONCEPT **end, int &length) {
	Node<Pn> *last = 0;
	length = 0;
	if (con)
		walkEntry(con, node, 0, 0, last, end, length);
	if (!unspaced(node))
		return last;

	std::string text;
	std::vector<size_t> ends;		// Where each token ends in text.
	int count = 0;
	for (Node<Pn> *n = node; n && count < MATCHTOKS && unspaced(n); n = n->Right(), ++count) {
		text += n->getData()->getName();
		ends.push_back(text.size());
	}
	// The whole tokens first: that loads their entries from a *full.dict.
	for (size_t i = 0; i < ends.size(); ++i) {
		std::string word = text.substr(0, ends[i]);
		cg_->findWordConcept(word.data());
	}
	int32_t pos = 0;
	while (pos < (int32_t) text.size()) {
		U8_FWD_1(text.data(), pos, (int32_t) text.size());
		std::string word = text.substr(0, pos);
		CONCEPT *start = cg_->findWordInMemory(word.data());
		if (start && start != con)
			walkEntry(start, node, 0, 0, last, end, length);
	}
	return last;
}

// Compare an entry's word with the text OFF bytes into the token NODE, after
// COUNT tokens, then go on with the words after it in the entry.
void DICTTok::walkEntry(CONCEPT *con, Node<Pn> *node, size_t off, int count,
	Node<Pn>* &last, CONCEPT **end, int &length) {
	_TCHAR name[MAXSTR];
	cg_->conceptName(con, name);
	if (!off)
		while (node && node->getData()->getType() == PNWHITE)
			node = node->Right();
	if (!node || !*name)
		return;

	Node<Pn> *done = 0;			// Last token used up.
	if (!off && !strcmp_i(name, node->getData()->getName())) {
		done = node;
		node = node->Right();
		++count;
	} else {
		const _TCHAR *p = name;
		while (*p) {
			if (!node || !unspaced(node))
				return;
			const _TCHAR *t = node->getData()->getName() + off;
			while (*t && *t == *p) {
				++t;
				++p;
				++off;
			}
			if (!*t) {
				done = node;
				node = node->Right();
				++count;
				off = 0;
			} else if (*p)
				return;
		}
	}
	if (!off && done && count > length && cg_->findAttrs(con)) {
		*end = con;
		last = done;
		length = count;
	}
	for (CONCEPT *next = cg_->Down(con); next; next = cg_->Next(next))
		walkEntry(next, node, off, count, last, end, length);
}

/********************************************
* FN:		LOOKUPWORD
* SUBJ:	A word's dictionary concept: as written, lowercase, then Capitalized.
********************************************/

CONCEPT *DICTTok::lookupWord(_TCHAR *name) {
	_TCHAR buf[LCSIZ];
	CONCEPT *con = cg_->findWordConcept(name);
	if (!con)
		con = cg_->findWordConcept(str_to_lower(name, buf));
	if (!con)
		con = findCapitalized(cg_, buf);	// #386.
	return con;
}

/********************************************
* FN:		MAKELITTOK
* SUBJ:	A token whose text is NAME, not the input it spans (#426, #434).
* NOTE:	Typed as the tokenizer would type NAME: all digits num, one ASCII
*			punctuation character punct, otherwise alpha.
********************************************/

Node<Pn> *DICTTok::makeLitTok(const _TCHAR *name, long start, long end, long ustart,
	long uend, _TCHAR *text, long line) {
	long len = (long) _tcslen(name);
	if (!len || len >= MAXSTR)
		return 0;
	_TCHAR buf[MAXSTR];
	_tcscpy(buf, name);
	_TCHAR *lcstr = 0;
	Sym *sym = internTok(buf, len, htab_, lcstr);
	if (!sym)
		return 0;
	enum Pntype typ = PNNUM;
	for (const _TCHAR *p = name; *p; ++p)
		if (*p < '0' || *p > '9')
			typ = PNALPHA;
	if (typ == PNALPHA && len == 1 && (_TUCHAR) name[0] < 0x80 && !alphabetic(name[0]))
		typ = PNPUNCT;
	Node<Pn> *node = Pn::makeTnode(start, end, ustart, uend, typ, text, sym->getStr(), sym, line);
	if (node)
		node->getData()->setLiteral(true);
	return node;
}

/********************************************
* FN:		REPLACERANGE
* SUBJ:	Put the sibling list NFIRST..NLAST in place of FIRST..LAST, and
*			delete FIRST..LAST.
********************************************/

void DICTTok::replaceRange(Node<Pn> *first, Node<Pn> *last, Node<Pn> *nfirst,
	Node<Pn> *nlast) {
	Node<Pn> *lefty = first->Left();
	Node<Pn> *righty = last->Right();
	if (lefty) {
		lefty->setRight(nfirst);
		nfirst->setLeft(lefty);
	} else {
		Node<Pn> *up = first->Up();
		nfirst->setUp(up);
		if (up)
			up->setDown(nfirst);
		first->setUp(0);
	}
	if (righty) {
		righty->setLeft(nlast);
		nlast->setRight(righty);
	}
	first->setLeft(0);
	last->setRight(0);
	tree_->deleteSubsNC(first);
}

/********************************************
* FN:		SPLITTOKEN
* SUBJ:	Replace a token with the words of its split= value (#426).
* EX:		licenseplate split="license plate"
* NOTE:	The words are separated by whitespace in the value and become
*			adjacent tokens (no whitespace node between them). When their
*			letters spell the token, each word gets the offsets of its own
*			letters; otherwise (clutter, a misspelling) each spans the whole
*			token. Only tokens straight from the tokenizer are split, so a
*			word is never split again. NODE becomes the first word.
********************************************/

bool DICTTok::splitToken(Node<Pn>* &node, CONCEPT *con) {
	Pn *pn = node->getData();
	if (pn->getType() == PNNODE || pn->getType() == PNWHITE || pn->getLiteral())
		return false;
	VAL *vals = cg_->findVals(con, _T("split"));
	if (!vals || !cg_->isValStr(vals))
		return false;
	_TCHAR *value = cg_->valStr(vals);		// Any length. (#861)

	std::vector<std::string> words;
	std::string spelled;
	for (_TCHAR *p = value; *p; ) {
		while (*p == ' ' || *p == '\t')
			++p;
		_TCHAR *w = p;
		while (*p && *p != ' ' && *p != '\t')
			++p;
		if (p > w) {
			words.push_back(std::string(w, p - w));
			spelled += words.back();
		}
	}
	if (words.empty())
		return false;

	// Do the words spell the token, ignoring ASCII case?
	long blen = pn->getEnd() - pn->getStart() + 1;
	_TCHAR *text = pn->getText();
	bool aligned = text && (long) spelled.size() == blen;
	for (long i = 0; aligned && i < blen; ++i) {
		_TCHAR a = text[i], b = spelled[i];
		if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
		if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
		if (a != b)
			aligned = false;
	}

	long bpos = pn->getStart();
	long upos = pn->getUstart();
	_TCHAR *tpos = text;
	Node<Pn> *first = 0, *prev = 0;
	for (size_t i = 0; i < words.size(); ++i) {
		const std::string &w = words[i];
		long wb = (long) w.size();
		long wu = 0;
		for (size_t k = 0; k < w.size(); ++k)
			if (((unsigned char) w[k] & 0xC0) != 0x80)
				++wu;
		Node<Pn> *piece;
		if (aligned) {
			piece = makeLitTok(w.c_str(), bpos, bpos + wb - 1, upos, upos + wu - 1, tpos, pn->getLine());
			bpos += wb;
			upos += wu;
			tpos += wb;
		} else
			piece = makeLitTok(w.c_str(), pn->getStart(), pn->getEnd(), pn->getUstart(),
				pn->getUend(), text, pn->getLine());
		if (!piece) {
			if (first)
				tree_->deleteSubsNC(first);
			return false;
		}
		if (prev) {
			prev->setRight(piece);
			piece->setLeft(prev);
			replaceNum(piece, _T("SP"), 1);
		} else {
			first = piece;
			copyAttrsToSuggested(pn, piece, node);	// NL, SP, NOSP, TABS.
		}
		Pn *pp = piece->getData();
		CONCEPT *word = lookupWord(pp->getName());
		findAttrs(piece, word, pp->getName(), false);
		morphAttrs(piece, word, pp->getName());
		markSource(piece, con);	// The split= entry, if the word has none.
		prev = piece;
	}

	replaceRange(node, node, first, prev);
	node = first;
	return true;
}

/********************************************
* FN:		JOINPHRASE
* SUBJ:	Replace a phrase's tokens with one token of its words (#434).
* EX:		hot - rod join=1   turns "hot-rod" into the token "hotrod".
* NOTE:	Whitespace and punctuation are dropped; the token keeps the case
*			of the input and spans the phrase. Returns the token, or 0.
********************************************/

Node<Pn> *DICTTok::joinPhrase(Node<Pn> *node, Node<Pn> *endNode, CONCEPT *entry) {
	std::string joined;
	for (Node<Pn> *n = node; n; n = n->Right()) {
		Pn *p = n->getData();
		if (p->getType() == PNNODE)
			return 0;
		if (p->getType() != PNWHITE && p->getType() != PNPUNCT)
			joined += p->getName();
		if (n == endNode)
			break;
	}
	Pn *pn = node->getData();
	Pn *pe = endNode->getData();
	Node<Pn> *tok = makeLitTok(joined.c_str(), pn->getStart(), pe->getEnd(),
		pn->getUstart(), pe->getUend(), pn->getText(), pn->getLine());
	if (!tok)
		return 0;
	copyAttrsToSuggested(pn, tok, endNode);	// NL, SP, NOSP, TABS.
	Pn *tp = tok->getData();
	CONCEPT *word = lookupWord(tp->getName());
	findAttrs(tok, word, tp->getName(), false);
	morphAttrs(tok, word, tp->getName());
	markSource(tok, entry);	// The join= entry, if the word has none.
	replaceRange(node, endNode, tok, tok);
	return tok;
}

/********************************************
* FN:		MARKSOURCE
* SUBJ:	Under -DICTSOURCE, give a token made by join= or split= the file
*			and line of the entry that made it, unless its own word has an
*			entry (#432).
********************************************/

void DICTTok::markSource(Node<Pn> *node, CONCEPT *entry) {
	if (!CG::getDictSource() || !node || !entry)
		return;
	if (Ivar::nodeVarhasval(node->getData(), _T("dictfile")))
		return;
	_TCHAR *key, *val;
	VAL *vals = cg_->findVals(entry, _T("dictfile"));
	if (vals && cg_->isValStr(vals)) {
		parse_->internStr(_T("dictfile"), key);
		parse_->internStr(cg_->valStr(vals), val);
		replaceStr(node, key, val);
	}
	vals = cg_->findVals(entry, _T("dictline"));
	if (vals && cg_->isValNum(vals)) {
		long long num = 0;
		cg_->popVal(vals, num);
		parse_->internStr(_T("dictline"), key);
		replaceNum(node, key, num);
	}
}

bool DICTTok::copyAttrsToSuggested(Pn *pn, Node<Pn> *suggestedPn, Node<Pn> *endNode) {
	Dlist<Ipair> *dsem_ = pn->getDsem();
	bool found = false;
	if (dsem_) {
		Delt<Ipair> *delt;
		Ipair *sempair;
		_TCHAR *key;
		Delt<Iarg> *darg;
		Dlist<Iarg> *vls;
		Iarg *arg;

		for (delt = dsem_->getFirst(); delt; delt = delt->Right()) {
			sempair = delt->getData();
			key = sempair->getKey();
			vls = sempair->getVals();
			for (darg = vls->getFirst(); darg; darg = darg->Right()) { 
				arg = darg->getData();
				if (arg->getType() == IANUM) {
					if (!_tcsicmp(key, _T("nl")) || !_tcsicmp(key, _T("sp")) || !_tcsicmp(key, _T("nosp")) || !_tcsicmp(key, _T("tabs"))) {
						replaceNum(suggestedPn,key,arg->getNum());
						found = true;
					}
				}
			}
		}	
	}
	return found;
}


/********************************************
* FN:		INITTOK
* CR:		07/31/11 AM.
* SUBJ:	Initialize tokenizer.
********************************************/

bool DICTTok::initTok(Parse *parse)
{
if (!parse)
	return false;

if (parse->Verbose())
	*gout << _T("[DICTTok:]") << std::endl;

// Need to get the current KB.
cg_ = parse->getAna()->getCG();
//CONCEPT *root = cg_->findRoot();


text_ = parse->text;

if (!parse->text)
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[DICTTok: Given no text.]") << std::ends;
	return errOut(&gerrStr,false);
	}

tree_ = (Tree<Pn> *)parse->getTree();

if (tree_)
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[DICTTok: Parse tree exists. Ignoring tokenization pass.]") << std::ends;
	errOut(&gerrStr,false);
	return true;
	}

//////////////////////

// Reset.  No bad chars seen yet.
bad_ = false;
// zapwhite_	// Comes from caller of the tokenizer, leave it be.
lines_ = tabs_ = 0;
tottabs_ = 0;
totlines_ = 1;	// Every text has minimum 1 line.
totlowers_ = totcaps_ = totuppers_ = totnums_ = 0;

// Track line numbers in input text, for debug messages, etc.
lineno_ = 1;

htab_ = parse->htab_;
parse_ = parse;

// Initialize parse tree levels.
root_ = 
// page_ = line_ = word_ = 
tok_ = 0;
//firsttok_ = 0;

fmpos_ = 0;
fmupos_ = 0;	// [UNICODE]	// 06/15/22 AM.

fmptr_ = parse->text;

// The allocated input buffer length.
// Note that we'll be using less of it after removing information text.
long len  = parse->length;
long ulen = parse->ulength;	// [UNICODE]	// 06/15/22 AM.

// CREATE PARSE TREE ROOT.
_TCHAR *str = _T("_ROOT");
Sym *sym = htab_->hsym(str);
tree_ = Pn::makeTree(0, len-1, 0, ulen-1, PNNODE, fmptr_, str, sym); // Create parse tree.
parse->setTree(tree_);								// Update global data.

if (!tree_)
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[DICTTok: Could not create parse tree.]") << std::ends;
	errOut(&gerrStr,false);
	return false;
	}

root_ = tree_->getRoot();	// FETCH PARSE TREE ROOT.

if (!root_)
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[DICTTok: No parse tree root.]") << std::ends;
	errOut(&gerrStr,false);
	return false;
	}

// NEED TO MAKE THE ROOT NODE UNSEALED!
Pn *pn = root_->getData();
pn->setUnsealed(true);

return true;
}


/********************************************
* FN:		FINTOK
* CR:		07/31/11 AM.
* SUBJ:	Final processing of tokenizer pass.
********************************************/

bool DICTTok::finTok()
{
if (!parse_ || !tree_ || !root_)
	return false;

// Place totals onto parse tree root.
replaceNum(root_,_T("TOT LINES"),totlines_);
replaceNum(root_,_T("TOT TABS"),tottabs_);
replaceNum(root_,_T("TOT LOWERS"),totlowers_);
replaceNum(root_,_T("TOT CAPS"),totcaps_);
replaceNum(root_,_T("TOT UPPERS"),totuppers_);
replaceNum(root_,_T("TOT NUMS"),totnums_);

// MOVED HERE FROM TOKENIZE fn.	// 08/18/11 AM.
//if (parse_->Verbose())											// FIX	// 02/01/00 AM.
if (parse_->getEana()->getFlogfiles())						// FIX	// 02/01/00 AM.
	{
	//*gout << "[Tokenize: Dumping parse tree.]" << std::endl;
	tree_->Traverse(root_, *gout);
	Pn::TraverseSetFlags(root_,false,false);
	}

return true;
}

/********************************************
* FN:		FIRSTTOKEN
* CR:		10/09/98 AM.
* SUBJ:	Find and set up first token.
********************************************/

void DICTTok::FirstToken(
	Tree<Pn> *tree,
	Htab *htab,
	_TCHAR* *buf,
	const char* s,
	int32_t length,
	int32_t &start,
	int32_t &ustart,
	Node<Pn>* &last,
	long &line					// Bookkeep line number.				// 05/17/01 AM.
	)
{
int32_t end;
enum Pntype typ;
enum TokWhite white;

ustart = 0;	// [UNICODE]
int32_t uend = 0;	// [UNICODE]
int32_t ulen = 0;	// [UNICODE]

// Get first token information.
token_->nextTok(s, start, end, ulen, length, typ, white);
int len = end-start+1;
uend = ustart + ulen - 1;	// [UNICODE]

/* Attach first node. */
Sym *sym;
_TCHAR *str;
_TCHAR *lcstr;

// If skipping whitespace!	// 08/16/11 AM.
if (zapwhite_ && typ == PNWHITE)	// 08/16/11 AM.
	{
	prevwh_ = true;	// 08/16/11 AM.
	}
else
	{
	sym = internTok(*buf, end-start+1, htab,/*UP*/lcstr);
	str = sym->getStr();
	last = Pn::makeTnode(start, end, ustart, uend, typ, *buf, str, sym,				// 10/09/99 AM.
								line);												// 05/17/01 AM.

	// Lookup, add attrs, reduce, attach to tree.	// 07/31/11 AM
	last = handleTok(last,0,typ,str,lcstr,htab);	// 07/31/11 AM.
	//tree->firstNode(*last);	// Attach first node to tree.

	}	// END else (not zapwhite or not whitespace)

if (white == TKNL) {		// First token was a newline!						// 05/17/01 AM.
	++line;																// 05/17/01 AM.
	lines_++;
}
else if (white == TKTAB) {
	tabs_++;
}

/* UP */
start = ++end;	// Continue tokenizing from next char.
ustart = ++uend;	// [UNICODE]
*buf += len;
}


/********************************************
* FN:		NEXTTOKEN
* CR:		10/09/98 AM.
* SUBJ:	Find and set up next token in parse tree.
* RET:	ok - true if ok, false if failed.
********************************************/

bool DICTTok::NextToken(
	Tree<Pn> *tree,
	Htab *htab,
	_TCHAR* *buf,
	const char* s,
	int32_t length,
	int32_t &start,
	int32_t &ustart,	// [UNICODE]
	Node<Pn>* &last,
	long &line					// Bookkeep line number.				// 05/17/01 AM.
	)
{
int32_t end;
enum Pntype typ;


// Get next token information.
enum TokWhite white;
int32_t ulen = 0;	// [UNICODE]
token_->nextTok(s, start, end, ulen, length, typ, white);
int32_t len = end-start+1;													// 05/17/01 AM.
int32_t uend = ustart + ulen - 1;	// [UNICODE]

/* Attach next node to list. */
Sym *sym;
_TCHAR *str;
_TCHAR *lcstr;

// If skipping whitespace!	// 08/16/11 AM.
if (zapwhite_ && typ == PNWHITE)	// 08/16/11 AM.
	{
	prevwh_ = true;	// 08/16/11 AM.
	}
else
	{
	sym = internTok(*buf, end-start+1, htab,/*UP*/lcstr);
	str = sym->getStr();
	Node<Pn> *node;
	//node = Pn::makeNode(start, end, typ, *buf, str, sym);			// 10/09/99 AM.
	node = Pn::makeTnode(start, end, ustart, uend, typ, *buf, str, sym,				// 10/09/99 AM.
								line);												// 05/17/01 AM.

	// CHECK NODE OVERFLOW.														// 01/24/02 AM.
	if (!node)																		// 01/24/02 AM.
		{
		std::_t_strstream gerrStr;						// 01/24/02 AM.
		gerrStr << _T("[Node overflow at ") << start << _T(" chars, ")		// 01/24/02 AM.
			<< last->getCount() << _T(" nodes.]") << std::ends;					// 01/24/02 AM.
		return errOut(&gerrStr,false,0,0);												// 01/26/02 AM.
		}

	// Lookup, add attrs, reduce, attach to tree.	// 07/31/11 AM
	last = handleTok(node,last,typ,str,lcstr,htab);

	}	// END else (not zapwhite or not whitespace)

if (white == TKNL) {																	// 05/17/01 AM.
	++line;																		// 05/17/01 AM.
	lines_++;
}
else if (white == TKTAB) {
	tabs_++;
}

/* UP */
start = ++end;	// Continue tokenizing from next char.
ustart = ++uend;	// [UNICODE]
*buf += len;
return true;																	// 01/26/02 AM.
}


/********************************************
* FN:		INTERNTOK
* CR:		10/28/98 AM.
* SUBJ:	Internalize the token.
* NOTE:	Need to lookup/place one copy of the token in a hash table.
*			(If alphabetic).  This is a placeholder for string and hash
*			table implementation in the future.
********************************************/

Sym *DICTTok::internTok(
	_TCHAR *str,				// Ptr to string in a buffer.
	long len,				// Length of string within buffer.
	Htab *htab,				// Hashed symbol table.		// 11/19/98 AM.
	/*UP*/ _TCHAR* &lcstr
	)
{
lcstr = 0;
if (empty(str) || len <= 0)
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[internTok: Given bad string or length.]") << std::ends;
	errOut(&gerrStr,false);
	return 0;
	}

// If token too long, truncate.	// FIX.	// 08/06/06 AM.
if (len >= MAXSTR)					// FIX.	// 08/06/06 AM.
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[Intern Token: Too long -- truncating.]") << std::ends;
	errOut(&gerrStr,false);
	len = MAXSTR - 1;	// Recover.	// FIX.	// 08/06/06 AM.
	while (len > 1 && ((_TUCHAR) str[len] & 0xC0) == 0x80)
		--len;				// Not inside a UTF-8 character.
	}

// 01/26/99 AM. Building lowercase variant of sym here also.
Sym *sym;
if (!(sym = htab->hsym_kb(str, len,/*UP*/lcstr)))			// 01/26/99 AM.
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[Intern Token: Failed.]") << std::ends;
	errOut(&gerrStr,false);
	return 0;
	}

return sym;								// 11/19/98 AM.
}


/********************************************
* FN:		HANDLETOK
* CR:		07/31/11 AM.
* SUBJ:	Lookup, reduce, attach token to tree.
* NOTE:	Looking up alphabetics in KB DICTIONARY.
********************************************/

Node<Pn> * DICTTok::handleTok(
	Node<Pn> *node,
	Node<Pn> *last,
	enum Pntype typ,
	_TCHAR *str,
	_TCHAR *lcstr,	// Lowercase str
	Htab *htab
	)
{
if (!node)
	return 0;

// If ctrl, get code onto node.
// If alphabetic, lookup in dictionary.
// If unique part of speech, can reduce here as desired.
// Put attributes on.
CONCEPT *con = 0;
CONCEPT *conChild = 0;
_TCHAR *suggested = 0;

switch (typ)
	{
	case PNCTRL:
		{
		// Put this as a variable on the node!
		int ansi = (unsigned char) *str;
		replaceNum(node,_T("CTRL"),ansi);
		findTokAttrs(node,last,con,str,lcstr);
		}
		break;
	case PNALPHA:
	case PNEMOJI:
		findTokAttrs(node,last,con,str,lcstr);
		break;
	case PNNUM:	// Placed here for easy reference.
		++totnums_;
		// Fall through to PNPUNCT for now.
	case PNPUNCT:
		findTokAttrs(node,last,con,str,lcstr);
		break;
	case PNWHITE:
		prevwh_ = true;
		break;
	case PNNULL:
	default:
		break;
	}

if (last)
	tree_->insertRight(*node,*last);
else if (root_)	// Sanity check.
	tree_->insertDown(*node,*root_);
return node;
}

void DICTTok::findTokAttrs(Node<Pn> *node, 	Node<Pn> *last, CONCEPT *con, _TCHAR *str, _TCHAR *lcstr) {
	makeTextAttrs(node,last);
	con = NULL;
	if (str && *str) {
		con = cg_->findWordConcept(str);
	}
	if (!con && lcstr && *lcstr) {
		con = cg_->findWordConcept(lcstr);
	}
	if (!con)
		con = findCapitalized(cg_, lcstr);	// #386.
	if (token_->getWords() && !cg_->findAttrs(con)) {		// #909
		CONCEPT *end = 0;
		int length = 0;
		if (matchWords(con, node, &end, length))	// This token alone: it is
			con = end;							// not in the tree yet.
	}
	findAttrs(node, con, str, false);
	morphAttrs(node, con, str);
}

/********************************************
* FN:		MORPHATTRS
* SUBJ:	Analyze a word with the transducers, unless the dictionary has.
* NOTE:	CON is its dictionary entry, if any. The dictionary has analyzed the
*			word if the entry, or a reading in its .kbb, gives a part of speech.
*			An entry such as "acre state=1" says something else about it, and
*			keeps what it says; but such a word is known, so don't guess at it.
********************************************/

void DICTTok::morphAttrs(Node<Pn> *node, CONCEPT *con, _TCHAR *str) {
	Pn *pn = node->getData();
	if (!cg_->hasFsts() || pn->getType() != PNALPHA
			|| (con && cg_->findVals(con, _T("pos"))) || Readings::havePos(pn))
		return;
	bool known = con && cg_->findAttrs(con);
	Readings::put(pn, (struct con *) cg_->morphWord(str, 0, !known), parse_);
}

void DICTTok::makeTextAttrs(Node<Pn> *node, Node<Pn> *last) {
	if (prevwh_)
		replaceNum(node,_T("SP"),1);
	else
		replaceNum(node,_T("NOSP"),1);
	if (lines_)
		replaceNum(node,_T("NL"),lines_);
	if (tabs_)
		replaceNum(node,_T("TABS"),tabs_);
	prevwh_ = false;
	lines_ = tabs_ = 0;
}

inline bool DICTTok::findAttrs(Node<Pn> *node, CONCEPT *con, _TCHAR *str, bool isSuggested) {
	bool lower = false;
	bool cap = false;
	bool upper = false;

	// Check for upper and lower in single node and suggested node
	if (isSuggested) {
		Node<Pn> *pn = node->Down();
		lower = true;
		upper = true;
		cap = true;
		while (pn && (lower || cap || upper)) {
			Pn *p = pn->getData();
			_TCHAR *name = p->getName();
			bool l = false;
			bool c = false;
			bool u = false;
			if (checkCase(name,pn,l,c,u)) {
				if (l == false)
					lower = false;
				if (c == false)
					cap = false;
				if (u == false)
					upper = false;				
			}
			pn = pn->Right();
		}
	} else {
		checkCase(str,node,lower,cap,upper);
	}

	// Mark accordingly
	if (lower || upper || cap) {
		if (lower) {
			replaceNum(node,_T("lower"),1);
			++totlowers_;
		}
		else {
			++totcaps_;
			replaceNum(node,_T("cap"),1);
			if (upper) {
				++totuppers_;
				replaceNum(node,_T("upper"),1);
			}
		}		
	}

	return applyAttrs(node, con);
}

/********************************************
* FN:		APPLYATTRS
* SUBJ:	Put a dictionary entry's attributes on a node.
* RET:	True if the entry has an s= (suggested node) attribute.
********************************************/

bool DICTTok::applyAttrs(Node<Pn> *node, CONCEPT *con) {
	_TCHAR attrName[NAMESIZ];
	ATTR *attrs = cg_->findAttrs(con);
	bool reduceIt = false;
	_TCHAR *val;

	while (attrs) {
		cg_->attrName(attrs, attrName, NAMESIZ);
		
		if (!_tcscmp(_T("s"),attrName)) {
			reduceIt = true;

		} else if (!_tcscmp(_T("pos"),attrName)) {
			VAL *vals = cg_->findVals(con, _T("pos"));

			int pos_num = 0;	// Count parts of speech.
			while (vals) {
				val = popsval(vals);
				// Some kb editing.
				if (!_tcscmp(_T("adjective"),val))
					val = _T("adj");
				else if (!_tcscmp(_T("adverb"),val))
					val = _T("adv");
				else if (!_tcscmp(_T("pronoun"),val))
					val = _T("pro");
				else if (!_tcscmp(_T("conjunction"),val))
					val = _T("conj");
				// TODO: Look for COLON as first char, copy attr and VALUE.
				replaceNum(node,val,1);
				++pos_num;
				vals = cg_->nextVal(vals);
			}
			if (pos_num)
				replaceNum(node,_T("pos num"),pos_num);
		}

		VAL *vals = cg_->findVals(con, attrName);
		_TCHAR *strattr, *strval;
		parse_->internStr(attrName, strattr);

		if (_tcscmp(_T("pos"),strattr) && _tcscmp(_T("s"),strattr) && _tcscmp(_T("l"),strattr)
			&& _tcscmp(_T("join"),strattr) && _tcscmp(_T("split"),strattr)) {
			// This needs to loop if there is more than one value for the same attribute
			if (cg_->isValStr(vals)) {
				parse_->internStr(cg_->valStr(vals), strval);	// Any length. (#861)
				replaceStr(node,strattr,strval);
			} else if (cg_->isValNum(vals)) {
				long long num = 0L;
				cg_->popVal(vals,num);
				replaceNum(node,strattr,num);
			} else if (cg_->isValCon(vals)) {
				CONCEPT *con = NULL;
				cg_->popVal(vals,con);
				replaceCon(node,strattr,con);
			} else
				cg_->nextVal(vals);
		}
		cg_->popAttr(attrs);
	}
	return reduceIt;
}

bool DICTTok::checkCase(_TCHAR *name, Node<Pn> *node, bool &lower, bool &cap, bool &upper) {
	bool found = false;
	if (unicu::isStrAlphabetic(name)) {
		if (unicu::isStrLower(name)) {
			lower = true;
			found = true;
		}
		else if (!unicu::hasUpper(name)) {
			found = true;		// A script without case: none of the three.
		}
		else {
			cap = true;
			std::vector<_TCHAR> ucstr(3 * _tcslen(name) + 4);	// Can lengthen. (#862)
			str_to_upper(name, &ucstr[0]);
			if (!_tcscmp(name,&ucstr[0])) {
				upper = true;
			}
			found = true;
		}
	}
	return found;
}

/********************************************
* FN:		REPLACENUM
* CR:		08/21/08 AM.
* SUBJ:	Add/replace numeric var in node.
* RET:	true if ok.
* NOTE:	Shouldn't need to worry about interning name.
********************************************/

inline bool DICTTok::replaceNum(
	Node<Pn> *node,
	_TCHAR *name,	// variable name.
	long long val
	)
{
if (!node)
	return false;

Pn *pn = node->getData();
return Ivar::nodeReplaceval(pn, name, val);
}

/********************************************
* FN:		REPLACESTR
* CR:		08/30/08 AM.
* SUBJ:	Add/replace string var in node.
* RET:	true if ok.
* NOTE:	Shouldn't need to worry about interning name.
********************************************/

inline bool DICTTok::replaceStr(
	Node<Pn> *node,
	_TCHAR *name,	// variable name.
	_TCHAR *val
	)
{
if (!node)
	return false;

Pn *pn = node->getData();
return Ivar::nodeReplaceval(pn, name, val);
}


inline bool DICTTok::replaceCon(
	Node<Pn> *node,
	_TCHAR *name,	// variable name.
	CONCEPT *con
	)
{
if (!node)
	return false;

Pn *pn = node->getData();

return Ivar::nodeReplaceval(pn, name, con);
}

/********************************************
* FN:		POPSVAL
* CR:		08/01/11 AM.
* SUBJ:	Pop string attr value from list. KB convenience.
* RET:	Interned string value.
********************************************/

inline _TCHAR *DICTTok::popsval(
	VAL *val
	)
{

_TCHAR num[MAXSTR];
_TCHAR *buf = cg_->valStr(val);		// Any length. (#861)
if (!buf)
	{
	cg_->popSval(val, /*UP*/ num);
	buf = num;
	}
if (!buf[0])
	return 0;

_TCHAR *str;
parse_->internStr(buf, /*UP*/ str);
return str;
}