/*******************************************************************************
Copyright (c) 2026 by VisualText.
All rights reserved.
********************************************************************************
*
* NAME:	FST.CPP
* FILE:	cs/libconsh/fst.cpp
* SUBJ:	A finite-state transducer that gives the analyses of a word.
* NOTE:	See consh/fst.h.
*
*******************************************************************************/

#include "StdAfx.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include "consh/fst.h"

typedef std::vector<std::pair<std::string, std::string> > Pairs;

// A lookup that takes more steps than this, or finds more analyses, is cut off.
static const size_t MAXSTEPS = 100000;
static const size_t MAXREADINGS = 100;
static const size_t MAXFORMS = 1000;		// Of one root.

// Bytes in the UTF-8 character that starts with this one.
static size_t charLen(unsigned char ch)
{
return ch < 0x80 ? 1 : ch >= 0xF0 ? 4 : ch >= 0xE0 ? 3 : 2;
}

static bool oneChar(const std::string &str)
{
return !str.empty() && charLen((unsigned char) str[0]) >= str.size();
}

static bool endsWith(const std::string &str, const std::string &end)
{
return str.size() >= end.size()
	&& !str.compare(str.size() - end.size(), end.size(), end);
}

static std::string atLine(const std::string &file, long line, const std::string &msg)
{
return file + ", line " + std::to_string(line) + ": " + msg;
}

// Get a line without its line end, or the byte order mark some editors add.
static bool nextLine(std::istream &in, /*UP*/ std::string &str, long &line)
{
if (!std::getline(in, str))
	return false;
if (!line++ && !str.compare(0, 3, "\xEF\xBB\xBF"))
	str.erase(0, 3);
if (!str.empty() && str[str.size() - 1] == '\r')
	str.erase(str.size() - 1);
return true;
}

static bool number(const std::string &str, /*UP*/ long &num)
{
if (str.empty() || str.size() > 9 || str.find_first_not_of("0123456789") != std::string::npos)
	return false;
num = atol(str.c_str());
return true;
}

static bool decimal(const std::string &str, /*UP*/ double &num)
{
char *end = 0;
num = strtod(str.c_str(), &end);
return !str.empty() && end && !*end;
}

// Split a "+attr=value" tag. False if it is not one.
static bool pairTag(const std::string &text, /*UP*/ Pairs &attrs)
{
size_t eq = text.find('=');
if (text.size() < 4 || text[0] != '+' || eq == std::string::npos || eq < 2 || eq + 1 == text.size())
	return false;
attrs.push_back(std::make_pair(text.substr(1, eq - 1), text.substr(eq + 1)));
return true;
}

// The number of a symbol, added if new. -1 if it can't be used.
int Fst::symbol(const std::string &text, /*UP*/ std::string &err)
{
std::map<std::string, int>::iterator it = symbolIds_.find(text);
if (it != symbolIds_.end())
	return it->second;
Symbol sym;
sym.text = text;
if (text == "@0@" || text == "@_EPSILON_SYMBOL_@")
	sym.special = EPSILON;
else if (text == "@_IDENTITY_SYMBOL_@")
	sym.special = IDENTITY;
else if (text == "@_UNKNOWN_SYMBOL_@")
	sym.special = UNKNOWN;
else if (text == "@_SPACE_@")		// HFST. foma writes a blank as itself.
	sym.text = " ";
else if (text == "@_TAB_@")
	sym.text = "\t";
else if (text.empty())
	{
	err = "empty symbol";
	return -1;
	}
else if (text.size() > 2 && text[0] == '@' && text[text.size() - 1] == '@')
	{
	err = text.size() > 3 && text[2] == '.'
		? "flag diacritic " + text + " is not supported. Remove flags before exporting"
			" (foma: eliminate flags; HFST: hfst-eliminate-flags)"
		: "unknown special symbol " + text;
	return -1;
	}
int id = (int) symbols_.size();
symbols_.push_back(sym);
symbolIds_[text] = id;
return id;
}

int Fst::state(long num)
{
std::map<long, int>::iterator it = stateIds_.find(num);
if (it != stateIds_.end())
	return it->second;
int id = (int) states_.size();
states_.push_back(State());
stateIds_[num] = id;
return id;
}

/********************************************
* FN:		LOAD
* SUBJ:	Read a transducer.
* NOTE:	An arc is "from to upper lower [weight]", a final state "state
*			[weight]", separated by tabs. The first line's state is the start.
********************************************/

bool Fst::load(const std::string &file, /*UP*/ std::string &err)
{
std::filesystem::path path(file);
file_ = file;
name_ = path.stem().string();
guess_ = endsWith(name_, "-guess") || endsWith(name_, "_guess");

std::ifstream in(file.c_str(), std::ios::in | std::ios::binary);
if (!in)
	{
	err = file + ": can't open it";
	return false;
	}
std::string str, msg;
long line = 0;
bool final = false;
while (nextLine(in, str, line))
	{
	if (str.empty())
		continue;
	std::vector<std::string> f;
	for (size_t from = 0; ; )
		{
		size_t tab = str.find('\t', from);
		f.push_back(str.substr(from, tab == std::string::npos ? tab : tab - from));
		if (tab == std::string::npos)
			break;
		from = tab + 1;
		}
	long from, to;
	double weight = 0;
	if (!number(f[0], from))
		{
		err = atLine(file, line, "expected a state number. Is it in AT&T format?");
		return false;
		}
	if (f.size() <= 2)
		{
		if (f.size() == 2 && !f[1].empty() && !decimal(f[1], weight))
			{
			err = atLine(file, line, "expected a weight after the final state");
			return false;
			}
		State &st = states_[state(from)];
		st.final = final = true;
		st.weight = weight;
		continue;
		}
	if (f.size() < 4 || f.size() > 5 || !number(f[1], to)
			|| (f.size() == 5 && !decimal(f[4], weight)))
		{
		err = atLine(file, line, "expected: from, to, upper symbol, lower symbol, weight");
		return false;
		}
	Arc arc;
	arc.upper = symbol(f[2], msg);
	arc.lower = arc.upper < 0 ? -1 : symbol(f[3], msg);
	if (arc.lower >= 0 && symbols_[arc.upper].special == UNKNOWN)
		{
		msg = "\"any letter\" on the analysis side must be the letter in the word (foma: ?, not ?:x)";
		arc.lower = -1;
		}
	if (arc.lower >= 0 && symbols_[arc.upper].special == IDENTITY
			&& symbols_[arc.lower].special != IDENTITY)
		{
		msg = "an identity symbol must be on both sides";
		arc.lower = -1;
		}
	if (arc.lower < 0)
		{
		err = atLine(file, line, msg);
		return false;
		}
	symbols_[arc.lower].lower = true;
	arc.weight = weight;
	int src = state(from);			// Before the target, so the first is the start.
	arc.to = state(to);
	states_[src].arcs.push_back(arc);
	}
if (!final)
	{
	err = file + ": it has no final state, so it accepts no word";
	return false;
	}

if (!readTags(path.replace_extension(".tags").string(), err))
	return false;

// A symbol of several letters that is also used in words, such as a digraph,
// spells part of the root. Any other must be a tag we can translate.
std::string bad;
for (Symbol &sym : symbols_)
	{
	if (sym.special != NONE || !sym.letters || oneChar(sym.text))
		continue;
	if (pairTag(sym.text, sym.attrs))
		sym.letters = false;
	else if (!sym.lower)
		bad += (bad.empty() ? "" : " ") + sym.text;
	}
if (!bad.empty())
	{
	err = file + ": no translation in " + name_ + ".tags for: " + bad;
	return false;
	}
return true;
}

/********************************************
* FN:		READTAGS
* SUBJ:	Read the translations of a transducer's tags.
* NOTE:	A line is a tag and its attributes: "+1P person=1 number=plural". A
*			tag with none is ignored in analyses. "# ..." is a comment. Quote a
*			tag or value that has blanks, or is "#".
********************************************/

bool Fst::readTags(const std::string &file, /*UP*/ std::string &err)
{
std::error_code ec;
if (!std::filesystem::exists(file, ec))
	return true;
std::ifstream in(file.c_str(), std::ios::in | std::ios::binary);
std::string str;
long line = 0;
while (nextLine(in, str, line))
	{
	std::string tag;
	Pairs attrs;
	bool first = true;
	for (size_t p = str.find_first_not_of(" \t"); p != std::string::npos;
			p = str.find_first_not_of(" \t", p))
		{
		if (first && str[p] == '#' && (p + 1 == str.size() || str[p + 1] == ' ' || str[p + 1] == '\t'))
			break;
		std::string item;
		size_t eq = std::string::npos;
		bool open = false;
		for (; p < str.size() && (open || (str[p] != ' ' && str[p] != '\t')); ++p)
			{
			if (str[p] == '"')
				open = !open;
			else
				{
				if (str[p] == '=' && !open && eq == std::string::npos)
					eq = item.size();
				item += str[p];
				}
			}
		if (open || item.empty() || (!first && (eq == std::string::npos || !eq || eq + 1 == item.size())))
			{
			err = atLine(file, line, "expected a tag and attr=value pairs");
			return false;
			}
		if (first)
			tag = item;
		else
			attrs.push_back(std::make_pair(item.substr(0, eq), item.substr(eq + 1)));
		first = false;
		}
	// Tags the transducer doesn't use are fine: several can share a list.
	std::map<std::string, int>::iterator it = symbolIds_.find(tag);
	if (first || it == symbolIds_.end())
		continue;
	symbols_[it->second].letters = false;
	symbols_[it->second].attrs = attrs;
	}
return true;
}

// Make the output of a path into an analysis.
Fst::Reading Fst::reading(const std::vector<std::pair<int, std::string> > &out) const
{
Reading res;
std::string root;
Pairs rest;
bool hasRoot = false, hasGuess = false;
for (const std::pair<int, std::string> &item : out)
	{
	const Symbol &sym = symbols_[item.first];
	if (sym.letters)
		{
		root += item.second;
		continue;
		}
	for (const std::pair<std::string, std::string> &attr : sym.attrs)
		{
		hasRoot = hasRoot || attr.first == "root";
		if (guess_ && attr.first == "guess" && attr.second == "lower")
			{
			res.lower = true;			// It shows as guess=1, added below.
			continue;
			}
		(attr.first == "pos" ? res.attrs : rest).push_back(attr);
		hasGuess = hasGuess || attr.first == "guess";
		}
	}
if (!hasRoot && !root.empty())
	res.attrs.push_back(std::make_pair(std::string("root"), root));
res.attrs.insert(res.attrs.end(), rest.begin(), rest.end());
if (guess_ && !hasGuess)
	res.attrs.push_back(std::make_pair(std::string("guess"), std::string("1")));
return res;
}

/********************************************
* FN:		LOOKUP
* SUBJ:	Follow every path that spells the word, depth first.
* NOTE:	A path that comes back to a state without reading a letter is
*			dropped there: going around again only adds to the analysis.
********************************************/

bool Fst::lookup(const std::string &word, /*UP*/ std::vector<Reading> &list) const
{
if (states_.empty() || word.empty())
	return true;
struct Step { int state; size_t pos; int prev; int upper; size_t from; double weight; };
std::vector<Step> steps;
std::vector<int> todo;
steps.push_back(Step { 0, 0, -1, -1, 0, 0 });
todo.push_back(0);
std::vector<Reading> found;
std::map<Pairs, size_t> seen;		// Where in FOUND.
bool all = true;

while (!todo.empty())
	{
	int at = todo.back();
	todo.pop_back();
	const Step cur = steps[at];
	const State &st = states_[cur.state];
	if (cur.pos == word.size() && st.final)
		{
		std::vector<std::pair<int, std::string> > out;
		for (int i = at; steps[i].prev >= 0; i = steps[i].prev)
			{
			const Symbol &sym = symbols_[steps[i].upper];
			if (sym.special == IDENTITY)
				out.push_back(std::make_pair(steps[i].upper,
					word.substr(steps[i].from, steps[i].pos - steps[i].from)));
			else if (sym.special == NONE)
				out.push_back(std::make_pair(steps[i].upper, sym.text));
			}
		std::reverse(out.begin(), out.end());
		Reading res = reading(out);
		res.weight = cur.weight + st.weight;
		std::map<Pairs, size_t>::const_iterator had = seen.find(res.attrs);
		if (had != seen.end())
			found[had->second].weight = (std::min)(found[had->second].weight, res.weight);
		else if (!res.attrs.empty())
			{
			if (found.size() == MAXREADINGS)
				{
				all = false;
				break;
				}
			seen[res.attrs] = found.size();
			found.push_back(res);
			}
		}
	for (size_t n = st.arcs.size(); n-- > 0; )
		{
		const Arc &arc = st.arcs[n];
		const Symbol &sym = symbols_[arc.lower];
		size_t len = 0;
		if (sym.special == NONE)
			{
			len = sym.text.size();
			if (word.compare(cur.pos, len, sym.text))
				continue;
			}
		else if (sym.special != EPSILON)
			{
			// Any one letter that the transducer doesn't name.
			if (cur.pos == word.size())
				continue;
			len = (std::min)(charLen((unsigned char) word[cur.pos]), word.size() - cur.pos);
			std::map<std::string, int>::const_iterator it = symbolIds_.find(word.substr(cur.pos, len));
			if (it != symbolIds_.end())
				continue;
			}
		else
			{
			bool loop = false;
			for (int i = at; i >= 0 && steps[i].pos == cur.pos && !loop; i = steps[i].prev)
				loop = steps[i].state == arc.to;
			if (loop)
				continue;
			}
		if (steps.size() >= MAXSTEPS)
			{
			todo.clear();
			all = false;
			break;
			}
		steps.push_back(Step { arc.to, cur.pos + len, at, arc.upper, cur.pos, cur.weight + arc.weight });
		todo.push_back((int) steps.size() - 1);
		}
	}
std::stable_sort(found.begin(), found.end(),
	[](const Reading &a, const Reading &b) { return a.weight < b.weight; });
list.insert(list.end(), found.begin(), found.end());
return all;
}

/********************************************
* FN:		GENERATE
* SUBJ:	Follow every path whose analysis has this root, depth first.
* NOTE:	As in lookup, with the sides exchanged: letters on the upper side have
*			to spell the root, and the lower side is the form. Tags are free here;
*			the caller picks. A transducer that gives the root in a tag, instead
*			of letters, finds it only if the letters agree.
********************************************/

bool Fst::generate(const std::string &root, /*UP*/ std::vector<std::string> &forms,
	std::vector<Reading> &list) const
{
if (states_.empty() || root.empty())
	return true;
struct Step { int state; size_t pos; int prev; const Arc *arc; size_t from; double weight; };
std::vector<Step> steps;
std::vector<int> todo;
steps.push_back(Step { 0, 0, -1, 0, 0, 0 });
todo.push_back(0);
std::set<std::pair<std::string, Pairs> > seen;

while (!todo.empty())
	{
	int at = todo.back();
	todo.pop_back();
	const Step cur = steps[at];
	const State &st = states_[cur.state];
	if (cur.pos == root.size() && st.final)
		{
		std::vector<int> path;
		for (int i = at; steps[i].prev >= 0; i = steps[i].prev)
			path.push_back(i);
		std::reverse(path.begin(), path.end());
		std::vector<std::pair<int, std::string> > out;
		std::string form;
		for (int i : path)
			{
			const Symbol &upper = symbols_[steps[i].arc->upper], &lower = symbols_[steps[i].arc->lower];
			std::string letter = root.substr(steps[i].from, steps[i].pos - steps[i].from);
			if (upper.special != EPSILON)
				out.push_back(std::make_pair(steps[i].arc->upper,
					upper.special == IDENTITY ? letter : upper.text));
			if (lower.special == IDENTITY)
				form += letter;
			else if (lower.special == NONE)
				form += lower.text;
			}
		Reading res = reading(out);
		res.weight = cur.weight + st.weight;
		bool right = true;
		for (const std::pair<std::string, std::string> &attr : res.attrs)
			right = right && (attr.first != "root" || attr.second == root);
		if (right && !form.empty() && seen.insert(std::make_pair(form, res.attrs)).second)
			{
			if (seen.size() > MAXFORMS)
				return false;
			forms.push_back(form);
			list.push_back(res);
			}
		}
	for (size_t n = st.arcs.size(); n-- > 0; )
		{
		const Arc &arc = st.arcs[n];
		const Symbol &sym = symbols_[arc.upper];
		if (symbols_[arc.lower].special == UNKNOWN)
			continue;					// "Any other letter" can't be written.
		size_t len = 0;
		if (sym.special == IDENTITY)
			{
			// Any one letter that the transducer doesn't name.
			if (cur.pos == root.size())
				continue;
			len = (std::min)(charLen((unsigned char) root[cur.pos]), root.size() - cur.pos);
			if (symbolIds_.count(root.substr(cur.pos, len)))
				continue;
			}
		else if (sym.special == NONE && sym.letters)
			{
			len = sym.text.size();
			if (root.compare(cur.pos, len, sym.text))
				continue;
			}
		else
			{
			bool loop = false;
			for (int i = at; i >= 0 && steps[i].pos == cur.pos && !loop; i = steps[i].prev)
				loop = steps[i].state == arc.to;
			if (loop)
				continue;
			}
		if (steps.size() >= MAXSTEPS)
			return false;
		steps.push_back(Step { arc.to, cur.pos + len, at, &arc, cur.pos, cur.weight + arc.weight });
		todo.push_back((int) steps.size() - 1);
		}
	}
return true;
}
