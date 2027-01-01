/*******************************************************************************
*
* NAME:	VARCHECK.CPP
* FILE:	lite/varcheck.cpp
* CR:		01/01/27 DD.
* SUBJ:	Warn of variables that are read but never set.
* NOTE:	See VARCHECK.H.
*******************************************************************************/

#include "StdAfx.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include "machine.h"
#include "u_out.h"
#include "lite/lite.h"
#include "lite/global.h"
#include "dlist.h"
#include "inline.h"
#include "node.h"
#include "tree.h"
#include "lite/iarg.h"
#include "str.h"
#include "rfasem.h"
#include "ivar.h"
#include "varcheck.h"

typedef std::basic_string<_TCHAR> Tstring;

namespace {

struct Use
	{
	enum Ivartype typ;
	Tstring name;
	long pass;
	long line;
	};

struct Notes
	{
	std::vector<Use> uses;
	std::set<Tstring> globals;							// G variables set.
	std::map<long,std::set<Tstring> > locals;		// L variables set, by pass file.
	std::set<Tstring> literals;						// Strings given to functions.
	};

// Each thread builds its own analyzer.
thread_local Notes notes;

void setvar(enum Ivartype typ, const _TCHAR *name, long pass)
{
if (!name || !*name)
	return;
if (typ == GLOBALVAR)
	notes.globals.insert(name);
else if (typ == LOCALVAR)
	notes.locals[pass].insert(name);
}

// L.count, or L."first name" if the name is not a plain word.
Tstring written(const Use &use)
{
Tstring out = (use.typ == GLOBALVAR ? _T("G.") : _T("L."));
bool plain = !_istdigit((_TUCHAR) use.name[0]);
for (size_t ii = 0; ii < use.name.size(); ++ii)
	{
	_TUCHAR ch = (_TUCHAR) use.name[ii];
	if (ch < 128 && !_istalnum(ch) && ch != '_')
		plain = false;
	}
if (plain)
	return out + use.name;
return out + _T("\"") + use.name + _T("\"");
}

// The set variable that this one may be a misspelling of.
Tstring closest(const Use &use, const std::set<Tstring> &names)
{
Tstring best;
long limit = (use.name.size() < 5 ? 1 : 2);
if (use.name.size() < 3)		// Every short name is close to every other.
	return best;
for (std::set<Tstring>::const_iterator it = names.begin(); it != names.end(); ++it)
	{
	if (it->size() < 3)
		continue;
	long dist = levenshtein_int((_TCHAR *) use.name.c_str(), (_TCHAR *) it->c_str());
	if (dist > 0 && dist <= limit)
		{
		best = *it;
		limit = dist - 1;
		}
	}
return best;
}

}	// namespace


void VarCheck::start()
{
notes = Notes();
}


void VarCheck::seen(enum Ivartype typ, _TCHAR *name, long pass, long line)
{
// The engine itself sets the special variables ($text, $input).
if ((typ != GLOBALVAR && typ != LOCALVAR) || !name || !*name || *name == '$')
	return;
Use use;
use.typ = typ;
use.name = name;
use.pass = pass;
use.line = line;
notes.uses.push_back(use);
}


void VarCheck::set(RFASem *sem, long pass)
{
if (sem && sem->getType() == RSVAR && sem->getVar())
	setvar(sem->getVar()->getType(), sem->getVar()->getName(), pass);
}


// "out.txt" << x  makes the variable G("out.txt").
void VarCheck::setOutput(RFASem *sem, long pass)
{
if (sem && sem->getType() == RSSTR && sem->getName())
	notes.literals.insert(sem->getName());
}


void VarCheck::setLocal(_TCHAR *name, long pass)
{
setvar(LOCALVAR, name, pass);
}


/********************************************
* FN:		ARGUMENT
* SUBJ:	Note an argument of a function that can set a variable: &L.x, the
*			array of push, or a variable's name in quotes, as in ginc("x").
********************************************/

void VarCheck::argument(_TCHAR *fn, RFASem *sem, bool ref, long pass)
{
if (!fn || !*fn || !sem)
	return;
if (ref || !strcmp_i(fn,_T("push")))
	set(sem, pass);
// One letter: the name inside L("x") itself.
if (*(fn+1) && sem->getType() == RSSTR && sem->getName())
	notes.literals.insert(sem->getName());
}


/********************************************
* FN:		REPORT
* SUBJ:	Warn, once for each name, of variables that are read but never set.
* NOTE:	G: set nowhere in the analyzer. L: set nowhere in the pass file.
*			The warnings are in make_ana.log, and with -DEV on the console too.
********************************************/

void VarCheck::report(bool console)
{
std::set<Tstring> done;
for (size_t ii = 0; ii < notes.uses.size(); ++ii)
	{
	const Use &use = notes.uses[ii];
	bool global = (use.typ == GLOBALVAR);
	const std::set<Tstring> &names = (global ? notes.globals : notes.locals[use.pass]);
	if (names.count(use.name) || notes.literals.count(use.name))
		continue;
	Tstring name = written(use);
	std::basic_ostringstream<_TCHAR> key;
	key << name;
	if (!global)
		key << _T(" ") << use.pass;
	if (!done.insert(key.str()).second)
		continue;

	Tstring similar = closest(use, names);
	std::_t_strstream gerrStr;
	gerrStr << _T("[Warning: ") << name << _T(" is read but never set in this ")
			  << (global ? _T("analyzer.") : _T("pass."));
	if (!similar.empty())
		{
		Use other = use;
		other.name = similar;
		gerrStr << _T(" Did you mean ") << written(other) << _T("?");
		}
	gerrStr << _T("]") << std::ends;
	if (console)
		std::_t_cerr << _T("Pass ") << use.pass << _T(" line ") << use.line
						 << _T(": ") << gerrStr.str() << std::endl;
	errOut(&gerrStr,true,use.pass,use.line);
	}
notes = Notes();
}
