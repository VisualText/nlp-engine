/*******************************************************************************
Copyright (c) 2026 by VisualText.
All rights reserved.
********************************************************************************
*
* NAME:	READINGS.CPP
* FILE:	lite/readings.cpp
* SUBJ:	The readings (complete analyses) of a word's node.
* NOTE:	"leaves" is the plural of leaf or a form of the verb leave. Each is
*			one reading: a KB concept holding the part of speech, root and
*			features together. A node's readings are
*				1. the concepts in its "readings" attribute, if it has one;
*				2. else the children m01, m02, ... of its "meaning";
*				3. else its "meaning" itself, if that has attributes.
*			The tokenizer sets "meaning" for a .dict word with an entry in the
*			.kbb of the same name. "readings" is written only when readings are
*			ruled out, so other analyzers' trees don't change. The concepts are
*			shared by every node with that word and are never modified.
*			Design: docs/design/readings.md.
*
*******************************************************************************/

#include "StdAfx.h"
#include <algorithm>
#include <string>
#include <string.h>
#include <vector>

#include "machine.h"
#include "lite/lite.h"
#include "lite/global.h"
#include "u_out.h"
#include "consh/libconsh.h"
#include "consh/cg.h"
#include "htab.h"
#include "kb.h"
#include "prim/libprim.h"
#include "kbm/libkbm.h"
#include "kbm/sym_s.h"
#include "kbm/sym.h"
#include "kbm/con_s.h"
#include "kbm/con_.h"
#include "kbm/ptr_s.h"
#include "kbm/ptr.h"
#include "dlist.h"
#include "node.h"
#include "tree.h"
#include "lite/iarg.h"
#include "inline.h"
#include "str.h"
#include "io.h"
#include "pn.h"
#include "parse.h"
#include "ana.h"
#include "lite/nlppp.h"
#include "rfasem.h"
#include "arg.h"
#include "ipair.h"
#include "var.h"
#include "ivar.h"
#include "lite/pre.h"
#include "lite/Arun.h"
#include "fn.h"
#include "readings.h"

static _TCHAR s_readings[] = _T("readings");
static _TCHAR s_meaning[] = _T("meaning");
static _TCHAR s_posnum[] = _T("pos num");

// A concept's name, or null.
static const _TCHAR *conName(const CON *con)
{
if (!con)
	return 0;
const SYM *sym = 0;
if (con->kind == cBASIC)
	sym = con->v.vname;
else if (con->kind == cWORD)
	sym = con->v.vsym;
return sym ? sym->str : 0;
}

// The first value of a concept's attribute, or null.
static const PTR *attrVals(const CON *con, const _TCHAR *attr, size_t len)
{
for (const PTR *ptr = con ? con->attrs : 0; ptr; ptr = ptr->next)
	{
	const PTR *slot = ptr->v.vptr;
	const _TCHAR *name = slot ? conName(slot->v.vcon) : 0;
	if (name && _tcslen(name) == len && !_tcsncmp(name, attr, len))
		return slot->next;
	}
return 0;
}

static bool sameText(const _TCHAR *str, const _TCHAR *val, size_t len)
{
return str && _tcslen(str) == len && !_tcsncmp(str, val, len);
}

static bool valueIs(const PTR *ptr, const _TCHAR *val, size_t len)
{
switch (ptr->kind)
	{
	case pST:
		return sameText(ptr->v.vst, val, len);
	case pNUM:
		return sameText(std::to_string(ptr->v.vnum).c_str(), val, len);
	case pCON:
		return sameText(conName(ptr->v.vcon), val, len);
	case pFLOAT:							// Only a weight can be one.
		{
		std::string str(val, len);
		char *end = 0;
		float num = (float) strtod(str.c_str(), &end);
		return end != str.c_str() && !*end && num == ptr->v.vfloat;
		}
	default:
		return false;
	}
}

// Whether a concept is named as a reading: m01, m02, ...
static bool readingName(const _TCHAR *name)
{
if (!name || *name++ != 'm' || !*name)
	return false;
for (; *name; ++name)
	if (*name < '0' || *name > '9')
		return false;
return true;
}

static bool blank(_TCHAR ch) { return ch == ' ' || ch == '\t'; }

/********************************************
* FN:		NEXTPAIR
* SUBJ:	Take the next attr=value pair from a condition.
* RET:	1 if there was one, 0 at the end, -1 if malformed.
* NOTE:	Written as in a .dict line: a value with blanks is in double quotes.
********************************************/

static int nextPair(const _TCHAR *&p,
	/*UP*/ const _TCHAR *&attr, size_t &alen, const _TCHAR *&val, size_t &vlen)
{
while (blank(*p))
	++p;
if (!*p)
	return 0;
attr = p;
while (*p && *p != '=' && *p != '"' && !blank(*p))
	++p;
alen = p - attr;
if (!alen || *p != '=')
	return -1;
++p;
if (*p == '"')
	{
	val = ++p;
	while (*p && *p != '"')
		++p;
	if (!*p)
		return -1;
	vlen = p++ - val;
	return !*p || blank(*p) ? 1 : -1;
	}
val = p;
while (*p && !blank(*p))
	{
	if (*p == '"')
		return -1;
	++p;
	}
vlen = p - val;
return vlen ? 1 : -1;
}

bool Readings::wellFormed(const _TCHAR *cond)
{
if (!cond)
	return false;
const _TCHAR *attr, *val;
size_t alen, vlen;
int count = 0, got;
while ((got = nextPair(cond, attr, alen, val, vlen)) > 0)
	++count;
return !got && count;
}

bool Readings::pairs(const _TCHAR *cond,
	/*UP*/ std::vector<std::pair<std::string, std::string> > &list)
{
const _TCHAR *attr, *val;
size_t alen, vlen;
int got = 0;
while (cond && (got = nextPair(cond, attr, alen, val, vlen)) > 0)
	list.push_back(std::make_pair(std::string(attr, alen), std::string(val, vlen)));
return !got;
}

bool Readings::fits(CON *reading, const _TCHAR *cond)
{
if (!reading || !cond)
	return false;
const _TCHAR *attr, *val;
size_t alen, vlen;
int count = 0, got;
while ((got = nextPair(cond, attr, alen, val, vlen)) > 0)
	{
	const PTR *ptr = attrVals(reading, attr, alen);
	// A weight of 0 isn't written on a reading.
	bool light = !ptr && sameText(_T("weight"), attr, alen) && sameText(_T("0"), val, vlen);
	while (ptr && !valueIs(ptr, val, vlen))
		ptr = ptr->next;
	if (!ptr && !light)
		return false;
	++count;
	}
return !got && count;
}

// Append the concepts in a node variable.
static bool varConcepts(Pn *pn, _TCHAR *name, /*UP*/ std::vector<CON *> &list)
{
Ipair *pair = 0;
if (pn->getDsem())
	Var::find(name, pn->getDsem(), /*UP*/ pair);
if (!pair || !pair->getVals())
	return false;
for (Delt<Iarg> *darg = pair->getVals()->getFirst(); darg; darg = darg->Right())
	{
	Iarg *arg = darg->getData();
	RFASem *sem = arg->getType() == IASEM ? arg->getSem() : 0;
	if (sem && sem->getType() == RS_KBCONCEPT && sem->getKBconcept())
		list.push_back((CON *) sem->getKBconcept());
	}
return !list.empty();
}

void Readings::of(Pn *pn, /*UP*/ std::vector<CON *> &list)
{
list.clear();
if (!pn || varConcepts(pn, s_readings, list))
	return;
std::vector<CON *> meaning;
if (!varConcepts(pn, s_meaning, meaning))
	return;
for (CON *con = meaning[0]->dn; con; con = con->next)
	if (readingName(conName(con)))
		list.push_back(con);
if (list.empty() && meaning[0]->attrs)
	list.push_back(meaning[0]);
}

bool Readings::any(Pn *pn, const _TCHAR *cond)
{
std::vector<CON *> list;
of(pn, list);
for (CON *con : list)
	if (fits(con, cond))
		return true;
return false;
}

bool Readings::havePos(Pn *pn)
{
std::vector<CON *> list;
of(pn, list);
for (CON *con : list)
	if (attrVals(con, _T("pos"), 3))
		return true;
return false;
}

bool Readings::all(Pn *pn, const _TCHAR *cond)
{
std::vector<CON *> list;
of(pn, list);
for (CON *con : list)
	if (!fits(con, cond))
		return false;
return !list.empty();
}

// The node flag the tokenizer sets for a part of speech (DICTTok::applyAttrs).
static const _TCHAR *posFlag(const _TCHAR *pos)
{
if (!_tcscmp(pos, _T("adjective")))
	return _T("adj");
if (!_tcscmp(pos, _T("adverb")))
	return _T("adv");
if (!_tcscmp(pos, _T("pronoun")))
	return _T("pro");
if (!_tcscmp(pos, _T("conjunction")))
	return _T("conj");
return pos;
}

// The parts of speech in a list of readings, each once: "walked" is one, a verb,
// though it has two readings. The .dict files list it that way too.
static void posFlags(const std::vector<CON *> &list, /*UP*/ std::vector<std::string> &flags)
{
for (CON *con : list)
	for (const PTR *ptr = attrVals(con, _T("pos"), 3); ptr; ptr = ptr->next)
		{
		const _TCHAR *str = ptr->kind == pST ? ptr->v.vst
			: ptr->kind == pCON ? conName(ptr->v.vcon) : 0;
		if (str && *str && std::find(flags.begin(), flags.end(), posFlag(str)) == flags.end())
			flags.push_back(posFlag(str));
		}
}

// Put a list of readings on a node, in place of any it has.
static void setReadings(Pn *pn, const std::vector<CON *> &list, Parse *parse)
{
Dlist<Iarg> *vals = new Dlist<Iarg>();
for (CON *con : list)
	vals->rpush(new Iarg(new RFASem((CONCEPT *) con, RS_KBCONCEPT)));
_TCHAR *name = 0;
parse->internStr(s_readings, /*UP*/ name);
Ivar::nodeRemoveval(pn, name);
pn->getDsem()->rpush(new Ipair(name, vals));		// Has "meaning" at least.
}

/********************************************
* FN:		NARROW
* SUBJ:	Rule out some of a node's readings.
* RET:	The number left. 0, and no change, if none would be.
* NOTE:	Also takes away the part-of-speech flags (noun, verb, ...) that no
*			remaining reading has, and recounts "pos num", so rules that test
*			those agree with rules that test readings. Flags are never added.
*			Names put on the node are interned: a compiled analyzer's library
*			can be unloaded while the tree is still in use.
********************************************/

long Readings::narrow(Pn *pn, const _TCHAR *cond, bool keep, Parse *parse)
{
std::vector<CON *> list, left;
of(pn, list);
for (CON *con : list)
	if (fits(con, cond) == keep)
		left.push_back(con);
if (left.empty() || left.size() == list.size())
	return (long) left.size();

setReadings(pn, left, parse);
_TCHAR *name = 0;

std::vector<std::string> had, have;
posFlags(list, had);
posFlags(left, have);
for (std::string &flag : had)
	{
	bool found = false;
	for (std::string &other : have)
		if (flag == other)
			found = true;
	if (!found)
		Ivar::nodeRemoveval(pn, &flag[0]);
	}
if (Ivar::nodeVarNZ(pn, s_posnum))
	{
	parse->internStr(s_posnum, /*UP*/ name);
	Ivar::nodeReplaceval(pn, name, (long long) have.size());
	}
return (long) left.size();
}


// Whether another reading has the same values for an attribute.
static bool sameVals(const PTR *a, const PTR *b)
{
for (; a && b; a = a->next, b = b->next)
	if (a->kind != b->kind
			|| (a->kind == pST ? _tcscmp(a->v.vst, b->v.vst) != 0 : a->v.vnum != b->v.vnum))
		return false;
return !a && !b;
}

/********************************************
* FN:		PUT
* SUBJ:	Give a node the readings of a word that a transducer analyzed.
* NOTE:	Sets "meaning", the part-of-speech flags and "pos num" as for a .dict
*			word, and any other attribute that every reading agrees on. Where
*			they differ, picking one would mix readings up again. A weight isn't
*			set: it is about the form, and a likely name for a variable.
*			What the node has already is from the word's own dictionary entry
*			and stays. If that includes a "meaning", the readings go in
*			"readings" instead, which counts first.
********************************************/

void Readings::put(Pn *pn, CON *word, Parse *parse)
{
if (!pn || !word || !word->dn)
	return;
_TCHAR *name = 0, *val = 0;
std::vector<CON *> list, meaning;
for (CON *con = word->dn; con; con = con->next)
	list.push_back(con);
if (varConcepts(pn, s_meaning, meaning))
	setReadings(pn, list, parse);
else
	{
	parse->internStr(s_meaning, /*UP*/ name);
	Ivar::nodeReplaceval(pn, name, (CONCEPT *) word);
	}

std::vector<std::string> flags;
posFlags(list, flags);
for (std::string &flag : flags)
	{
	parse->internStr(&flag[0], /*UP*/ name);
	Ivar::nodeReplaceval(pn, name, 1LL);
	}
if (!flags.empty())
	{
	parse->internStr(s_posnum, /*UP*/ name);
	Ivar::nodeReplaceval(pn, name, (long long) flags.size());
	}

for (const PTR *ptr = list[0]->attrs; ptr; ptr = ptr->next)
	{
	const PTR *slot = ptr->v.vptr;
	const _TCHAR *attr = slot ? conName(slot->v.vcon) : 0;
	if (!attr || !_tcscmp(attr, _T("pos")) || !_tcscmp(attr, _T("weight")) || !slot->next)
		continue;
	bool agree = true;
	for (CON *con : list)
		agree = agree && sameVals(slot->next, attrVals(con, attr, _tcslen(attr)));
	if (!agree)
		continue;
	parse->internStr((_TCHAR *) attr, /*UP*/ name);
	Ipair *pair = 0;
	if (pn->getDsem() && Var::find(name, pn->getDsem(), /*UP*/ pair) && pair)
		continue;
	if (slot->next->kind == pNUM)
		Ivar::nodeReplaceval(pn, name, (long long) slot->next->v.vnum);
	else if (slot->next->kind == pST)
		{
		parse->internStr(slot->next->v.vst, /*UP*/ val);
		Ivar::nodeReplaceval(pn, name, val);
		}
	}
}


/********************************************
* SUBJ:	Rule conditions reading= and allreadings=, interpreted and compiled.
********************************************/

// The condition, or null if malformed. Not reported here: that was done when the
// rule was loaded (Ielt::intern), and this runs for every node the rule tries.
static const _TCHAR *preCond(Delt<Iarg> *args)
{
return args && !args->Right() && args->getData()->getType() == IASTR
	? args->getData()->getStr() : 0;
}

bool Pre::preReading(Delt<Iarg> *args, Pn *pn)
{
return Readings::any(pn, preCond(args));
}

bool Pre::preAllreadings(Delt<Iarg> *args, Pn *pn)
{
return Readings::all(pn, preCond(args));
}

bool Arun::reading(Nlppp *nlppp, _TCHAR *cond)
{
return Readings::any(nlppp->node_->getData(), cond);
}

bool Arun::reading(Nlppp *nlppp, RFASem *sem)
{
if (!sem)
	return false;
_TCHAR *cond = sem_to_str(sem);
delete sem;
return reading(nlppp, cond);
}

bool Arun::allreadings(Nlppp *nlppp, _TCHAR *cond)
{
return Readings::all(nlppp->node_->getData(), cond);
}

bool Arun::allreadings(Nlppp *nlppp, RFASem *sem)
{
if (!sem)
	return false;
_TCHAR *cond = sem_to_str(sem);
delete sem;
return allreadings(nlppp, cond);
}


/********************************************
* SUBJ:	Builtins. Compiled analyzers reach them through Arun::fnbridge.
********************************************/

// Get the node argument, and the condition if the function takes one.
static bool readingArgs(_TCHAR *fname, Delt<Iarg> *args, Nlppp *nlppp,
	/*UP*/ Pn *&pn, _TCHAR **cond)
{
pn = 0;
Parse *parse = nlppp->getParse();
RFASem *sem = 0;
if (!Arg::sem1(fname, nlppp, (DELTS*&)args, sem))
	return false;
if (cond && !Arg::str1(fname, (DELTS*&)args, *cond))
	return false;
if (!Arg::done((DELTS*)args, fname, parse))
	return false;
if (cond && !Readings::wellFormed(*cond))
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[") << fname << _T(": Expected attr=value pairs, got \"")
			  << (*cond ? *cond : _T("")) << _T("\".]") << std::ends;
	return parse->errOut(&gerrStr, false);
	}
if (!sem)
	return true;			// No node, so no readings.
if (sem->getType() != RSNODE || !sem->getNode())
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[") << fname << _T(": First argument must be a node.]") << std::ends;
	return parse->errOut(&gerrStr, false);
	}
pn = sem->getNode()->getData();
return true;
}

// readings(node): array of the node's readings.
bool Fn::fnReadings(Delt<Iarg> *args, Nlppp *nlppp, /*UP*/ RFASem *&sem)
{
sem = 0;
Pn *pn;
if (!readingArgs(_T("readings"), args, nlppp, pn, 0))
	return false;
std::vector<CON *> list;
Readings::of(pn, list);
Dlist<Iarg> *vals = new Dlist<Iarg>();
for (CON *con : list)
	vals->rpush(new Iarg(new RFASem((CONCEPT *) con, RS_KBCONCEPT)));
sem = new RFASem(vals);
return true;
}

// findreading(node, cond): the first reading that fits, or 0.
bool Fn::fnFindreading(Delt<Iarg> *args, Nlppp *nlppp, /*UP*/ RFASem *&sem)
{
sem = 0;
Pn *pn;
_TCHAR *cond = 0;
if (!readingArgs(_T("findreading"), args, nlppp, pn, &cond))
	return false;
std::vector<CON *> list;
Readings::of(pn, list);
for (CON *con : list)
	if (Readings::fits(con, cond))
		{
		sem = new RFASem((CONCEPT *) con, RS_KBCONCEPT);
		return true;
		}
sem = new RFASem(0LL);
return true;
}

// keepreadings(node, cond), dropreadings(node, cond): the number left, or 0
// if nothing would be left, in which case nothing changes.
bool Fn::fnNarrowreadings(Delt<Iarg> *args, Nlppp *nlppp, /*UP*/ RFASem *&sem, bool keep)
{
sem = 0;
Pn *pn;
_TCHAR *cond = 0;
if (!readingArgs((_TCHAR *) (keep ? _T("keepreadings") : _T("dropreadings")), args, nlppp, pn, &cond))
	return false;
sem = new RFASem((long long) (pn ? Readings::narrow(pn, cond, keep, nlppp->getParse()) : 0));
return true;
}

// Whether a transducer was named that isn't there. Reports it.
static bool noSuchFst(const _TCHAR *fname, const _TCHAR *name, Parse *parse)
{
if (!name || (*name && parse->getAna()->getCG()->hasFst(name)))
	return false;
std::_t_strstream gerrStr;
gerrStr << _T("[") << fname << _T(": No transducer \"") << name << _T(".att\" in kb") << DIR_STR
		  << _T("user.]") << std::ends;
parse->errOut(&gerrStr, false);
return true;
}

// morph(word), morph(word, transducer): array of the readings the transducers in
// kb/user give, whether or not the word is in the dictionary.
bool Fn::fnMorph(Delt<Iarg> *args, Nlppp *nlppp, /*UP*/ RFASem *&sem)
{
sem = 0;
_TCHAR *word = 0, *name = 0;
Parse *parse = nlppp->getParse();
if (!Arg::str1(_T("morph"), (DELTS*&)args, word))
	return false;
if (args && !Arg::str1(_T("morph"), (DELTS*&)args, name))
	return false;
if (!Arg::done((DELTS*)args, _T("morph"), parse))
	return false;
CG *cg = parse->getAna()->getCG();
if (noSuchFst(_T("morph"), name, parse))
	return false;
Dlist<Iarg> *vals = new Dlist<Iarg>();
CON *con = (CON *) cg->morphWord(word, name);
for (con = con ? con->dn : 0; con; con = con->next)
	vals->rpush(new Iarg(new RFASem((CONCEPT *) con, RS_KBCONCEPT)));
sem = new RFASem(vals);
return true;
}

// inflect(root, cond), inflect(root, cond, transducer): the form of the word that
// fits best, or 0. inflections(...): array of every form that fits, best first.
// guess=1 in the condition allows guesses. It is not a value to match: a root
// that is known gives its known form.
bool Fn::fnInflect(Delt<Iarg> *args, Nlppp *nlppp, /*UP*/ RFASem *&sem, bool every)
{
sem = 0;
_TCHAR *fname = (_TCHAR *) (every ? _T("inflections") : _T("inflect"));
_TCHAR *root = 0, *cond = 0, *name = 0;
Parse *parse = nlppp->getParse();
if (!Arg::str1(fname, (DELTS*&)args, root) || !Arg::str1(fname, (DELTS*&)args, cond))
	return false;
if (args && !Arg::str1(fname, (DELTS*&)args, name))
	return false;
if (!Arg::done((DELTS*)args, fname, parse) || noSuchFst(fname, name, parse))
	return false;
std::vector<std::pair<std::string, std::string> > want;
if (!Readings::pairs(cond, want))
	{
	std::_t_strstream gerrStr;
	gerrStr << _T("[") << fname << _T(": Expected attr=value pairs, got \"") << cond
			  << _T("\".]") << std::ends;
	return parse->errOut(&gerrStr, false);
	}
bool guess = false;
for (size_t i = want.size(); i-- > 0; )
	if (want[i].first == "guess")
		{
		guess = guess || want[i].second != "0";
		want.erase(want.begin() + i);
		}

std::vector<std::string> forms;
parse->getAna()->getCG()->inflect(root, want, guess, name, forms);
Dlist<Iarg> *vals = every ? new Dlist<Iarg>() : 0;
for (std::string &form : forms)
	{
	_TCHAR *str = 0;
	parse->internStr(&form[0], /*UP*/ str);
	if (!every)
		{
		sem = new RFASem(str, RSSTR);
		return true;
		}
	vals->rpush(new Iarg(new RFASem(str, RSSTR)));
	}
sem = every ? new RFASem(vals) : new RFASem(0LL);
return true;
}
