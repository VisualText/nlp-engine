/*******************************************************************************
Copyright (c) 2026 by VisualText.
All rights reserved.
********************************************************************************
*
* NAME:	FSTKBB.CPP
* FILE:	cs/libconsh/fstkbb.cpp
* SUBJ:	Transducers written by hand, as a *-morph.kbb file.
* NOTE:	Design: docs/design/morph-kbb.md. See consh/fst.h.
*
*******************************************************************************/

#include "StdAfx.h"
#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>
#include "consh/fst.h"

typedef std::vector<std::pair<std::string, std::string> > Pairs;

static const size_t MAXTOLD = 20;			// Mistakes reported for one file.
static const size_t CROWDED = 100;		// Arcs of a state before words' own forms share them.
static const size_t MAXLIST = 5000000;		// Readings when listing a transducer.

namespace {

struct Row							// An m01 line.
	{
	std::string end;				// What the form ends in, or the whole form.
	Pairs attrs;					// Its own, without end, form, guess and weight.
	bool none = false;			// Takes a form away.
	bool guess = false;
	bool lower = false;			// guess=lower.
	double weight = 0;
	long line = 0;
	};

struct Entry						// A class or a word.
	{
	std::string name;
	std::string root;				// Of a class: the ending that is replaced.
	bool hasRoot = false;
	std::string like;
	std::vector<std::string> classes;
	Pairs attrs;
	std::vector<Row> rows;
	double weight = 0;
	long line = 0;
	int state = 0;					// 0 not resolved, 1 at it, 2 done, 3 unusable.
	};

// The mistakes of one file.
struct Told
	{
	std::string file;
	std::vector<std::string> *list;
	size_t count = 0;
	void at(long line, const std::string &msg)
		{
		if (++count <= MAXTOLD)
			list->push_back(file + ", line " + std::to_string(line) + ": " + msg);
		}
	};

}

static std::vector<std::string> chars(const std::string &str)
{
std::vector<std::string> res;
for (size_t i = 0; i < str.size(); )
	{
	size_t from = i++;
	while (i < str.size() && ((unsigned char) str[i] & 0xC0) == 0x80)
		++i;
	res.push_back(str.substr(from, i - from));
	}
return res;
}

// The letters that both start with.
static std::string common(const std::string &one, const std::string &two)
{
size_t n = 0;
while (n < one.size() && n < two.size() && one[n] == two[n])
	++n;
while (n > 0 && n < one.size() && ((unsigned char) one[n] & 0xC0) == 0x80)
	--n;							// Not half a character.
return one.substr(0, n);
}

static bool endsWith(const std::string &str, const std::string &end)
{
return str.size() >= end.size() && !str.compare(str.size() - end.size(), end.size(), end);
}

// Attributes as a key, whatever order they were written in.
static std::string sorted(Pairs attrs)
{
std::sort(attrs.begin(), attrs.end());
std::string res;
for (const std::pair<std::string, std::string> &attr : attrs)
	res += attr.first + "=" + attr.second + "\1";
return res;
}

static const std::string *valueOf(const Pairs &attrs, const std::string &name)
{
for (const std::pair<std::string, std::string> &attr : attrs)
	if (attr.first == name)
		return &attr.second;
return 0;
}

// First ATTRS, then those of MORE that it hasn't got.
static Pairs joined(Pairs attrs, const Pairs &more)
{
size_t own = attrs.size();
for (const std::pair<std::string, std::string> &attr : more)
	if (!valueOf(Pairs(attrs.begin(), attrs.begin() + own), attr.first))
		attrs.push_back(attr);
return attrs;
}

/********************************************
* FN:		SPLITLINE
* SUBJ:	Split a .kbb line into its depth, name and attributes.
* RET:	False if malformed.
* NOTE:	As the KB reads them: attributes are separated by blanks or commas, a
*			value can be in double quotes or a [list], a backslash takes the next
*			character as it is, and # starts a comment.
********************************************/

static bool splitLine(const std::string &str, /*UP*/ size_t &depth, std::string &name, Pairs &attrs)
{
name.clear();
attrs.clear();
size_t p = 0;
while (p < str.size() && (str[p] == ' ' || str[p] == '\t'))
	++p;
depth = p;
bool open = false, colon = false;
for (; p < str.size() && (open || (str[p] != ':' && str[p] != '#')); ++p)
	if (str[p] == '"')
		open = !open;
	else
		{
		if (str[p] == '\\' && p + 1 < str.size())
			++p;
		name += str[p];
		}
colon = p < str.size() && str[p] == ':';
while (!name.empty() && (name[name.size() - 1] == ' ' || name[name.size() - 1] == '\t'))
	name.erase(name.size() - 1);
if (open || !colon)
	return !open;
++p;
for (;;)
	{
	while (p < str.size() && (str[p] == ' ' || str[p] == '\t' || str[p] == ','))
		++p;
	if (p == str.size() || str[p] == '#')
		return true;
	std::string attr, val;
	while (p < str.size() && str[p] != '=' && str[p] != ' ' && str[p] != '\t' && str[p] != ',' && str[p] != '#')
		attr += str[p++];
	if (attr.empty() || p == str.size() || str[p] != '=')
		return false;
	++p;
	bool list = p < str.size() && str[p] == '[';
	if (list)
		++p;
	for (;;)
		{
		val.clear();
		bool quoted = false;
		while (list && p < str.size() && (str[p] == ' ' || str[p] == ','))
			++p;
		for (open = false; p < str.size(); ++p)
			{
			if (str[p] == '"')
				{
				open = !open;
				quoted = true;
				continue;
				}
			if (!open && (str[p] == ' ' || str[p] == '\t' || str[p] == ',' || str[p] == '#' || (list && str[p] == ']')))
				break;
			if (str[p] == '\\' && p + 1 < str.size())
				++p;
			val += str[p];
			}
		if (open || (val.empty() && !quoted))
			return false;
		attrs.push_back(std::make_pair(attr, val));
		if (!list)
			break;
		while (p < str.size() && str[p] == ' ')
			++p;
		if (p == str.size())
			return false;
		if (str[p] == ']')
			{
			++p;
			break;
			}
		}
	}
}

/********************************************
* FN:		RESOLVE
* SUBJ:	Give a class the endings of the one it is like.
********************************************/

// Put ROWS over those of BASE: each replaces the ones with the same attributes.
static std::vector<Row> override(const std::vector<Row> &base, const std::vector<Row> &rows)
{
std::map<std::string, std::vector<const Row *> > mine;
for (const Row &row : rows)
	mine[sorted(row.attrs)].push_back(&row);
std::vector<Row> res;
std::set<std::string> done;
for (const Row &row : base)
	{
	std::string key = sorted(row.attrs);
	if (!mine.count(key))
		res.push_back(row);
	else if (done.insert(key).second)
		for (const Row *own : mine[key])
			if (!own->none)
				res.push_back(*own);
	}
for (const Row &row : rows)
	if (!row.none && !done.count(sorted(row.attrs)))
		res.push_back(row);
return res;
}

static bool resolve(Entry &cls, std::map<std::string, Entry> &classes, Told &told)
{
if (cls.state)
	{
	if (cls.state == 1)
		told.at(cls.line, "class " + cls.name + " is like itself");
	return cls.state == 2;
	}
cls.state = 1;
std::vector<Row> base;
if (!cls.like.empty())
	{
	std::map<std::string, Entry>::iterator it = classes.find(cls.like);
	if (it == classes.end())
		told.at(cls.line, "no class " + cls.like);
	if (it == classes.end() || !resolve(it->second, classes, told))
		{
		cls.state = 3;
		return false;
		}
	const Entry &from = it->second;
	if (!cls.hasRoot)
		cls.root = from.root;
	if (!endsWith(cls.root, from.root))
		{
		told.at(cls.line, "root=-" + cls.root + " has to end as in " + cls.like + ", root=-" + from.root);
		cls.state = 3;
		return false;
		}
	base = from.rows;
	for (Row &row : base)
		{
		row.end = cls.root.substr(0, cls.root.size() - from.root.size()) + row.end;
		row.guess = false;		// Or each class would add the same guess.
		}
	cls.attrs = joined(cls.attrs, from.attrs);
	}
cls.rows = override(base, cls.rows);
cls.state = 2;
return true;
}

/********************************************
* SUBJ:	Building the states.
********************************************/

int Fst::newState()
{
states_.push_back(State());
return (int) states_.size() - 1;
}

// A letter, or "" for none.
int Fst::letter(const std::string &ch)
{
std::map<std::string, int>::iterator it = symbolIds_.find(ch);
if (it != symbolIds_.end())
	return it->second;
Symbol sym;
sym.text = ch;
sym.special = ch.empty() ? EPSILON : NONE;
symbols_.push_back(sym);
return symbolIds_[ch] = (int) symbols_.size() - 1;
}

// One symbol for a whole set of attributes, which keeps paths short.
int Fst::tag(const std::vector<std::pair<std::string, std::string> > &attrs)
{
std::string key = "\1";			// So it can't be a letter.
for (const std::pair<std::string, std::string> &attr : attrs)
	key += attr.first + "=" + attr.second + "\1";
std::map<std::string, int>::iterator it = symbolIds_.find(key);
if (it != symbolIds_.end())
	return it->second;
Symbol sym;
sym.text = key;
sym.letters = false;
sym.attrs = attrs;
symbols_.push_back(sym);
return symbolIds_[key] = (int) symbols_.size() - 1;
}

// A path from FROM to the end: ROOT on the upper side, FORM on the lower.
void Fst::path(int from, const std::string &root, const std::string &form,
	const std::vector<std::pair<std::string, std::string> > &attrs, double weight)
{
std::vector<std::string> up = chars(root), low = chars(form);
for (size_t i = 0; i < (std::max)(up.size(), low.size()); ++i)
	{
	Arc arc;
	arc.upper = letter(i < up.size() ? up[i] : "");
	arc.lower = letter(i < low.size() ? low[i] : "");
	arc.weight = 0;
	arc.to = newState();
	states_[from].arcs.push_back(arc);
	from = arc.to;
	}
Arc arc;
arc.upper = tag(attrs);
arc.lower = letter("");
arc.weight = weight;
arc.to = END;
states_[from].arcs.push_back(arc);
}

/********************************************
* FN:		SHRINK
* SUBJ:	Make one state of those that lead to the same, as word ends often do.
* NOTE:	Arcs keep their order, so analyses do too. Not for a transducer with
*			a cycle.
********************************************/

void Fst::shrink()
{
struct Step { int state; size_t arc; };
std::vector<int> now(states_.size(), -1);		// Each state's new number.
std::vector<State> kept(2);							// The start and the end.
std::unordered_multimap<size_t, int> same;
kept[END] = states_[END];
now[END] = END;
std::vector<Step> todo(1, Step { 0, 0 });
while (!todo.empty())
	{
	int at = todo.back().state;
	State &st = states_[at];
	if (todo.back().arc < st.arcs.size())
		{
		int to = st.arcs[todo.back().arc++].to;
		if (now[to] < 0)
			todo.push_back(Step { to, 0 });
		continue;
		}
	todo.pop_back();
	size_t hash = st.arcs.size();
	for (Arc &arc : st.arcs)
		{
		arc.to = now[arc.to];
		for (size_t part : { (size_t) arc.upper, (size_t) arc.lower, (size_t) arc.to })
			hash = (hash ^ part) * 1099511628211ULL + (hash >> 29);
		}
	if (!at)
		{
		kept[0].arcs = st.arcs;
		break;
		}
	auto range = same.equal_range(hash);
	for (auto it = range.first; it != range.second && now[at] < 0; ++it)
		{
		const std::vector<Arc> &arcs = kept[it->second].arcs;
		if (std::equal(arcs.begin(), arcs.end(), st.arcs.begin(), st.arcs.end(),
				[](const Arc &a, const Arc &b) { return a.upper == b.upper && a.lower == b.lower
					&& a.to == b.to && a.weight == b.weight; }))
			now[at] = it->second;
		}
	if (now[at] < 0)
		{
		now[at] = (int) kept.size();
		kept.push_back(State());
		kept.back().arcs = st.arcs;
		same.insert(std::make_pair(hash, now[at]));
		}
	std::vector<Arc>().swap(st.arcs);
	}
kept.shrink_to_fit();
states_.swap(kept);
}

bool Fst::isKbb(const std::string &file)
{
std::filesystem::path path(file);
if (path.extension().string() != ".kbb" || !::endsWith(path.stem().string(), "-morph"))
	return false;
// Otherwise it is a KB file that happens to have such a name.
std::ifstream in(file.c_str(), std::ios::in | std::ios::binary);
std::string str, name;
while (std::getline(in, str))
	{
	if (!str.compare(0, 3, "\xEF\xBB\xBF"))
		str.erase(0, 3);
	while (!str.empty() && (str[str.size() - 1] == '\r' || str[str.size() - 1] == ' '))
		str.erase(str.size() - 1);
	Pairs attrs;
	size_t depth;
	if (splitLine(str, depth, name, attrs) && !name.empty())
		return !depth && name == "morphology";
	}
return false;
}

/********************************************
* FN:		LOADKBB
* SUBJ:	Read a *-morph.kbb file.
* NOTE:	Endings with guess=1 or guess=lower go in GUESSER. A line with a mistake is left
*			out and reported in MISTAKES; the rest is used.
*			The states: the letters of the words' stems, shared as a tree, then
*			those of a class, shared by its words. Each ending has a path of its
*			own there, so that endings come in the order of the file. A word's own
*			forms are in the tree as well. If they replace some of the class, the
*			word uses the endings before and after those, which are shared too.
********************************************/

bool Fst::loadKbb(const std::string &file, /*UP*/ Fst &guesser, std::vector<std::string> &mistakes)
{
std::ifstream in(file.c_str(), std::ios::in | std::ios::binary);
Told told;
told.file = file;
told.list = &mistakes;
file_ = guesser.file_ = file;
name_ = std::filesystem::path(file).stem().string();
guesser.name_ = name_ + "-guess";
guesser.guess_ = true;
if (!in)
	{
	mistakes.push_back(file + ": can't open it");
	return false;
	}

// Read the lines into classes and words.
std::map<std::string, Entry> classes;
std::deque<Entry> words;
Entry *at = 0;
enum { TOP, CLASSES, WORDS, OTHER } part = TOP;
size_t partDepth = 0, nameDepth = 0, depth;
bool inBlock = false, skip = false;
std::string str, name;
Pairs attrs;
long line = 0;
while (std::getline(in, str))
	{
	if (!line++ && !str.compare(0, 3, "\xEF\xBB\xBF"))
		str.erase(0, 3);
	if (!str.empty() && str[str.size() - 1] == '\r')
		str.erase(str.size() - 1);
	for (size_t p = 0; p < str.size(); ++p)		// Blank out /* comments */.
		{
		if (!inBlock && str[p] == '#')
			break;
		if (!inBlock && str[p] == '/' && p + 1 < str.size() && str[p + 1] == '*')
			inBlock = true;
		if (inBlock)
			{
			bool close = str[p] == '*' && p + 1 < str.size() && str[p + 1] == '/';
			str[p] = ' ';
			if (close)
				{
				str[p + 1] = ' ';
				inBlock = false;
				}
			}
		}
	if (!splitLine(str, depth, name, attrs))
		{
		told.at(line, "expected a name, a colon and attr=value pairs");
		if (part >= CLASSES && depth <= nameDepth)
			skip = true;
		continue;
		}
	if (name.empty())
		{
		if (!attrs.empty())
			told.at(line, "expected a name before the colon");
		continue;
		}
	if (!depth)
		{
		part = TOP;
		if (name != "morphology")
			told.at(line, "expected morphology, got " + name);
		partDepth = 0;
		continue;
		}
	if (part == TOP || depth <= partDepth)
		{
		part = name == "classes" ? CLASSES : name == "words" ? WORDS : OTHER;
		if (part == OTHER)
			told.at(line, "expected classes or words, got " + name);
		partDepth = depth;
		nameDepth = 0;
		at = 0;
		continue;
		}
	if (part == OTHER)
		continue;

	if (!nameDepth || depth <= nameDepth)			// A class or a word.
		{
		nameDepth = depth;
		skip = false;
		Entry entry;
		entry.name = name;
		entry.line = line;
		for (const std::pair<std::string, std::string> &attr : attrs)
			if (part == CLASSES && attr.first == "root")
				{
				if (attr.second[0] != '-')
					{
					told.at(line, "root= needs a hyphen before the ending, as in root=-ar");
					skip = true;
					}
				else
					entry.root = attr.second.substr(1);
				entry.hasRoot = true;
				}
			else if (part == CLASSES && attr.first == "like")
				entry.like = attr.second;
			else if (part == WORDS && attr.first == "class")
				entry.classes.push_back(attr.second);
			else if (attr.first == "weight")
				entry.weight = atof(attr.second.c_str());
			else
				entry.attrs.push_back(attr);
		if (skip)
			continue;
		if (part == WORDS)
			{
			words.push_back(entry);
			at = &words.back();
			}
		else if (classes.count(name))
			{
			told.at(line, "there is a class " + name + " already");
			skip = true;
			}
		else
			at = &(classes[name] = entry);
		continue;
		}
	if (skip || !at)
		continue;

	Row row;												// One of its forms.
	row.line = line;
	bool got = false;
	const std::string what = part == CLASSES ? "end" : "form";
	for (const std::pair<std::string, std::string> &attr : attrs)
		if (attr.first == what)
			{
			got = true;
			row.none = attr.second == "none";
			row.end = attr.second;
			}
		else if (attr.first == "guess" && part == CLASSES)
			{
			row.guess = attr.second != "0";
			row.lower = attr.second == "lower";
			}
		else if (attr.first == "weight")
			row.weight = atof(attr.second.c_str());
		else
			row.attrs.push_back(attr);
	if (!got || (part == CLASSES && !row.none && row.end[0] != '-'))
		{
		told.at(line, part == CLASSES ? "expected an ending, as in end=-ei" : "expected a form, as in form=foi");
		continue;
		}
	if (part == CLASSES && !row.none)
		row.end.erase(0, 1);
	at->rows.push_back(row);
	}
if (inBlock)
	told.at(line, "a /* comment isn't closed");

for (std::pair<const std::string, Entry> &cls : classes)
	resolve(cls.second, classes, told);

// The start, and the one final state.
newState();
newState();
states_[END].final = true;
std::map<std::string, int> starts;		// Of the classes, and parts of them.

// Follow letters from the start, adding what isn't there.
auto walk = [&](const std::string &letters)
	{
	int from = 0;
	for (const std::string &ch : chars(letters))
		{
		int sym = letter(ch);
		int next = 0;
		for (const Arc &arc : states_[from].arcs)
			if (arc.upper == sym && arc.lower == sym)
				{
				next = arc.to;
				break;
				}
		if (!next)
			{
			next = newState();
			states_[from].arcs.push_back(Arc { sym, sym, next, 0 });
			}
		from = next;
		}
	return from;
	};

// The same for a word with forms of its own. What is added for one word keeps its
// order: an arc that comes before those of the last path is not used again. It also
// comes after the other words there: after STEMLENGTH letters, arcs before FRESH aren't
// used. That is 0 where many words have come together, or looking up would be slow.
typedef std::vector<std::pair<int, size_t> > Trail;	// States and their arcs.
size_t stemLength = 0, fresh = 0;
auto follow = [&](const std::string &root, const std::string &form, /*DU*/ Trail &last)
	{
	std::vector<std::string> up = chars(root), low = chars(form);
	Trail trail;
	int from = 0;
	bool along = true;			// Still on the last path.
	for (size_t i = 0; i < (std::max)(up.size(), low.size()); ++i)
		{
		int upper = letter(i < up.size() ? up[i] : ""), lower = letter(i < low.size() ? low[i] : "");
		along = along && i < last.size() && last[i].first == from;
		size_t n = (std::max)(along ? last[i].second : 0, i == stemLength ? fresh : 0);
		while (n < states_[from].arcs.size()
				&& (states_[from].arcs[n].upper != upper || states_[from].arcs[n].lower != lower
					|| states_[from].arcs[n].to == END))
			++n;
		if (n == states_[from].arcs.size())
			{
			int next = newState();
			states_[from].arcs.push_back(Arc { upper, lower, next, 0 });
			}
		along = along && n == last[i].second;
		trail.push_back(std::make_pair(from, n));
		from = states_[from].arcs[n].to;
		}
	trail.push_back(std::make_pair(from, states_[from].arcs.size()));	// For the caller's arc.
	last.swap(trail);
	return from;
	};

// Get ready to add forms that all start with STEM.
auto begin = [&](const std::string &stem)
	{
	stemLength = chars(stem).size();
	fresh = states_[walk(stem)].arcs.size();
	if (fresh >= CROWDED)
		fresh = 0;
	};

// Add a word's own form.
auto own = [&](const std::string &root, const Row &row, const Pairs &attrs, double weight, /*DU*/ Trail &last)
	{
	int from = follow(root, row.end, last);
	states_[from].arcs.push_back(Arc { tag(joined(attrs, row.attrs)), letter(""), END, weight + row.weight });
	};

// The state where some of a class's endings start, shared by the words that have them.
// ATTRS are those of the word, if they go in place of some of the class.
auto shared = [&](const Entry &cls, size_t from, size_t to, const Pairs &attrs)
	{
	std::string key = cls.name + "\1" + std::to_string(from) + "\1" + std::to_string(to);
	for (const std::pair<std::string, std::string> &attr : attrs)
		key += "\1" + attr.first + "=" + attr.second;
	int &start = starts[key];
	if (!start)
		{
		start = newState();
		const Pairs all = joined(attrs, cls.attrs);
		for (size_t i = from; i < to; ++i)
			path(start, cls.root, cls.rows[i].end, joined(all, cls.rows[i].attrs), cls.rows[i].weight);
		}
	return start;
	};

for (; !words.empty(); words.pop_front())		// Each is freed when done.
	{
	const Entry &word = words.front();
	const std::string &root = word.name;
	std::vector<Entry *> usable;
	for (const std::string &id : word.classes)
		{
		std::map<std::string, Entry>::iterator it = classes.find(id);
		if (it == classes.end())
			told.at(word.line, "no class " + id);
		else if (it->second.state == 2 && !::endsWith(root, it->second.root))
			told.at(word.line, root + " doesn't end in -" + it->second.root + ", as class " + id + " says");
		else if (it->second.state == 2)
			usable.push_back(&it->second);
		}
	if (word.classes.empty() && word.rows.empty())
		told.at(word.line, root + " has no class and no forms");

	std::vector<bool> used(word.rows.size(), false);
	for (Entry *cls : usable)
		{
		std::string stem = root.substr(0, root.size() - cls->root.size());
		// Its own forms go in place of those of the class with the same attributes.
		const std::string *pos = valueOf(cls->attrs, "pos");
		std::vector<Row> mine;
		for (size_t i = 0; i < word.rows.size(); ++i)
			{
			Row row = word.rows[i];
			const std::string *its = valueOf(row.attrs, "pos");
			if (used[i] || (its && pos && *its != *pos))
				continue;
			used[i] = true;
			if (its && pos)
				for (size_t j = row.attrs.size(); j-- > 0; )
					if (row.attrs[j].first == "pos")
						row.attrs.erase(row.attrs.begin() + j);
			mine.push_back(row);
			}
		// Attributes of the word go in place of the same ones of the class.
		bool clash = false;
		for (const std::pair<std::string, std::string> &attr : word.attrs)
			{
			clash = clash || valueOf(cls->attrs, attr.first);
			for (size_t i = 0; i < cls->rows.size() && !mine.empty() && !clash; ++i)
				clash = valueOf(cls->rows[i].attrs, attr.first) != 0;
			}
		const Pairs none, &inside = clash ? word.attrs : none, &before = clash ? none : word.attrs;
		auto link = [&](int state, size_t from, size_t to)
			{
			int start = shared(*cls, from, to, inside);
			states_[state].arcs.push_back(Arc { before.empty() ? letter("") : tag(before), letter(""),
				start, word.weight });
			};
		if (mine.empty() && !clash)
			{
			link(walk(stem), 0, cls->rows.size());
			continue;
			}

		// The class's endings, without those that the word replaces, and the word's
		// own forms, all in the order of the file.
		const Pairs all = joined(word.attrs, cls->attrs);
		std::map<std::string, std::vector<const Row *> > byAttrs;
		for (const Row &row : mine)
			byAttrs[sorted(row.attrs)].push_back(&row);
		std::set<std::string> done;
		std::string start = stem;
		for (const Row &row : mine)
			if (!row.none)
				start = common(start, row.end);
		begin(start);
		Trail last;
		size_t from = 0;
		for (size_t i = 0; i <= cls->rows.size(); ++i)
			{
			std::string key = i < cls->rows.size() ? sorted(cls->rows[i].attrs) : "";
			if (i < cls->rows.size() && !byAttrs.count(key))
				continue;
			if (from < i)
				link(follow(stem, stem, last), from, i);
			from = i + 1;
			if (i < cls->rows.size() && done.insert(key).second)
				for (const Row *row : byAttrs[key])
					if (!row->none)
						own(root, *row, all, word.weight, last);
			}
		for (const Row &row : mine)
			if (!row.none && !done.count(sorted(row.attrs)))
				own(root, row, all, word.weight, last);
		}
	std::vector<Row> rest;
	std::string start = root;
	for (size_t i = 0; i < word.rows.size(); ++i)
		if (!used[i] && !word.rows[i].none)
			{
			rest.push_back(word.rows[i]);
			start = common(start, word.rows[i].end);
			}
	if (rest.empty())
		continue;
	begin(start);
	Trail last;
	for (const Row &row : rest)
		own(root, row, word.attrs, word.weight, last);
	}
shrink();

// The guesser: two letters or more, then an ending.
bool guesses = false;
for (std::pair<const std::string, Entry> &cls : classes)
	for (const Row &row : cls.second.rows)
		if (row.guess && cls.second.state == 2)
			{
			if (!guesses)
				{
				guesser.newState();
				guesser.newState();
				guesser.states_[END].final = true;
				guesser.newState();
				guesser.newState();
				guesses = true;
				}
			Pairs all = joined(cls.second.attrs, row.attrs);
			if (row.lower)
				all.push_back(std::make_pair(std::string("guess"), std::string("lower")));
			guesser.path(3, cls.second.root, row.end, all, row.weight);
			}
if (guesses)
	{
	Symbol any;
	any.special = IDENTITY;
	any.text = "@_IDENTITY_SYMBOL_@";
	size_t count = guesser.symbols_.size();
	guesser.symbols_.push_back(any);
	guesser.symbolIds_[any.text] = (int) count;
	for (int from : { 0, 2, 3 })
		for (size_t i = 0; i <= count; ++i)
			if (guesser.symbols_[i].letters && guesser.symbols_[i].special != EPSILON)
				guesser.states_[from].arcs.push_back(Arc { (int) i, (int) i, from == 0 ? 2 : 3, 0 });
	}
if (told.count > MAXTOLD)
	mistakes.push_back(file + ": " + std::to_string(told.count - MAXTOLD) + " more lines with a mistake");
return true;
}

/********************************************
* FN:		LISTALL
* SUBJ:	Get every reading of every word.
* RET:	False if they can't be listed; ERR says why.
********************************************/

bool Fst::listAll(/*UP*/ std::vector<Listed> &list, std::string &err) const
{
struct Step { int state; size_t arc; };
std::vector<Step> path;
std::vector<bool> on(states_.size(), false);
std::vector<const Arc *> taken;
if (states_.empty())
	return true;
path.push_back(Step { 0, 0 });
on[0] = true;
while (!path.empty())
	{
	Step &cur = path.back();
	const State &st = states_[cur.state];
	if (!cur.arc && st.final)
		{
		std::vector<std::pair<int, std::string> > out;
		Listed one;
		double weight = st.weight;
		for (const Arc *arc : taken)
			{
			const Symbol &upper = symbols_[arc->upper], &lower = symbols_[arc->lower];
			if (upper.special == NONE)
				out.push_back(std::make_pair(arc->upper, upper.text));
			if (lower.special == NONE)
				one.form += lower.text;
			weight += arc->weight;
			}
		Reading res = reading(out);
		for (const std::pair<std::string, std::string> &attr : res.attrs)
			if (attr.first == "root" && one.root.empty())
				one.root = attr.second;
			else
				one.attrs.push_back(attr);
		one.weight = weight;
		if (!one.form.empty())
			list.push_back(one);
		if (list.size() > MAXLIST)
			{
			err = file_ + ": too many readings to list";
			return false;
			}
		}
	if (cur.arc == st.arcs.size())
		{
		on[cur.state] = false;
		path.pop_back();
		if (!taken.empty())
			taken.pop_back();
		continue;
		}
	const Arc &arc = st.arcs[cur.arc++];
	if (symbols_[arc.upper].special == IDENTITY || symbols_[arc.lower].special == IDENTITY
			|| symbols_[arc.lower].special == UNKNOWN || on[arc.to])
		{
		err = file_ + ": it accepts endless words, so they can't be listed. Is it a guesser?";
		return false;
		}
	on[arc.to] = true;
	taken.push_back(&arc);
	path.push_back(Step { arc.to, 0 });
	}
return true;
}

// Write a value the way splitLine and the KB read it.
static std::string inQuotes(const std::string &str)
{
if (!str.empty() && str.find_first_of(" \t,#\"[]=:\\") == std::string::npos)
	return str;
std::string res = "\"";
for (char ch : str)
	{
	if (ch == '"' || ch == '\\')
		res += '\\';
	res += ch;
	}
return res + "\"";
}

static std::string escaped(const std::string &str)
{
std::string res;
for (char ch : str)
	{
	if (ch == ':' || ch == '#' || ch == '"' || ch == '\\')
		res += '\\';
	res += ch;
	}
return res;
}

/********************************************
* FN:		SAVEKBB
* SUBJ:	Write the transducer as a *-morph.kbb file.
* NOTE:	Words with the same endings make a class. A class, or a word whose
*			endings no other has, is written as the differences from the class
*			that leaves the least to write, if there is one.
********************************************/

bool Fst::saveKbb(const std::string &file, /*UP*/ std::string &err) const
{
std::vector<Listed> list;
if (!listAll(list, err))
	return false;

// The readings of each root and part of speech.
std::map<std::pair<std::string, std::string>, std::vector<size_t> > words;
for (size_t i = 0; i < list.size(); ++i)
	{
	const std::string *pos = valueOf(list[i].attrs, "pos");
	words[std::make_pair(list[i].root, pos ? *pos : std::string())].push_back(i);
	}

typedef std::vector<std::pair<std::string, std::string> > Ends;	// Attributes, ending.
struct Class
	{
	std::string pos, root, name;
	Ends ends;
	std::map<std::string, std::vector<std::string> > byAttrs;
	std::vector<std::string> words;
	};
std::map<std::string, Class> found;
for (const std::pair<const std::pair<std::string, std::string>, std::vector<size_t> > &word : words)
	{
	const std::string &root = word.first.first;
	size_t same = root.size();
	for (size_t i : word.second)
		{
		size_t n = 0;
		while (n < same && n < list[i].form.size() && root[n] == list[i].form[n])
			++n;
		same = n;
		}
	while (same && same < root.size() && ((unsigned char) root[same] & 0xC0) == 0x80)
		--same;
	// Within a set of attributes keep the order; the sets themselves are sorted.
	std::map<std::string, std::vector<std::pair<double, std::string> > > ends;
	for (size_t i : word.second)
		{
		std::string attrs;
		for (const std::pair<std::string, std::string> &attr : list[i].attrs)
			if (attr.first != "pos")
				attrs += " " + attr.first + "=" + inQuotes(attr.second);
		if (list[i].weight)
			{
			std::string num = std::to_string(list[i].weight);
			num.erase(num.find_last_not_of('0') + 1);
			if (num[num.size() - 1] == '.')
				num.erase(num.size() - 1);
			attrs += " weight=" + num;
			}
		ends[attrs].push_back(std::make_pair(list[i].weight, list[i].form.substr(same)));
		}
	Class cls;
	cls.pos = word.first.second;
	cls.root = root.substr(same);
	std::string key = cls.pos + "\1" + cls.root;
	for (std::pair<const std::string, std::vector<std::pair<double, std::string> > > &set : ends)
		{
		std::vector<std::string> &forms = cls.byAttrs[set.first];
		for (const std::pair<double, std::string> &end : set.second)
			if (std::find(forms.begin(), forms.end(), end.second) == forms.end())
				{
				forms.push_back(end.second);
				cls.ends.push_back(std::make_pair(set.first, end.second));
				key += "\1" + set.first + "\2" + end.second;
				}
		}
	Class &kept = found[key];
	if (kept.words.empty())
		kept = cls;
	kept.words.push_back(root);
	}

std::vector<Class *> order;
for (std::pair<const std::string, Class> &cls : found)
	order.push_back(&cls.second);
std::stable_sort(order.begin(), order.end(),
	[](const Class *a, const Class *b) { return a->words.size() > b->words.size(); });

std::ofstream out(file.c_str(), std::ios::out | std::ios::binary);
if (!out)
	{
	err = file + ": can't write it";
	return false;
	}
out << "morphology\n  classes\n";
std::map<std::string, std::string> lines;		// What to write for each word.
std::map<std::string, std::string> forms;
std::map<std::string, std::vector<const Class *> > written;		// By part of speech.
std::set<std::string> names;
for (Class *cls : order)
	{
	// The class it differs least from. A weight is part of the attributes here,
	// but not when the file is read, so weighted classes are written whole.
	const Class *like = 0;
	size_t cost = cls->ends.size();
	bool weighted = false;
	for (const std::pair<std::string, std::string> &end : cls->ends)
		weighted = weighted || end.first.find(" weight=") != std::string::npos;
	Ends diff;
	size_t tried = 0;
	if (!weighted)
		for (const Class *base : written[cls->pos])
			{
			if (!endsWith(cls->root, base->root) || ++tried > 300)
				continue;
			std::string more = cls->root.substr(0, cls->root.size() - base->root.size());
			Ends ends;
			bool can = true;
			for (const std::pair<const std::string, std::vector<std::string> > &set : cls->byAttrs)
				{
				std::map<std::string, std::vector<std::string> >::const_iterator it = base->byAttrs.find(set.first);
				bool equal = it != base->byAttrs.end() && it->second.size() == set.second.size();
				for (size_t i = 0; equal && i < set.second.size(); ++i)
					equal = more + it->second[i] == set.second[i];
				if (!equal)
					for (const std::string &end : set.second)
						ends.push_back(std::make_pair(set.first, end));
				}
			for (const std::pair<const std::string, std::vector<std::string> > &set : base->byAttrs)
				{
				can = can && set.first.find(" weight=") == std::string::npos;
				if (!cls->byAttrs.count(set.first))
					ends.push_back(std::make_pair(set.first, "\1"));
				}
			if (can && ends.size() < cost)
				{
				cost = ends.size();
				like = base;
				diff.swap(ends);
				}
			if (!cost)
				break;
			}

	if (cls->words.size() == 1)
		{
		// Whole forms, with the word.
		const std::string &root = cls->words[0];
		std::string stem = root.substr(0, root.size() - cls->root.size());
		if (like)
			lines[root] += std::string(" class=") + like->name;
		else
			lines[root];
		for (const std::pair<std::string, std::string> &end : like ? diff : cls->ends)
			forms[root] += std::string("\1form=") + (end.second == "\1" ? std::string("none") : inQuotes(stem + end.second))
				+ (cls->pos.empty() ? "" : " pos=" + inQuotes(cls->pos)) + end.first;
		continue;
		}

	std::string base = (cls->pos.empty() ? std::string("word") : cls->pos) + "-" + cls->root;
	if (cls->root.empty())
		{
		// The letter most of its words end in.
		std::map<std::string, size_t> ends;
		std::string last;
		for (const std::string &root : cls->words)
			{
			std::string ch = chars(root).back();
			if (++ends[ch] > ends[last])
				last = ch;
			}
		base += last;
		}
	for (char &ch : base)
		if (std::string(" \t,#\"[]=:\\'").find(ch) != std::string::npos)
			ch = '_';
	cls->name = base;
	for (int n = 2; !names.insert(cls->name).second; ++n)
		cls->name = base + "-" + std::to_string(n);
	out << "    " << cls->name << ":";
	if (like)
		out << " like=" << like->name;
	else if (!cls->pos.empty())
		out << " pos=" << inQuotes(cls->pos);
	out << " root=" << inQuotes("-" + cls->root) << "\n";
	int n = 0;
	for (const std::pair<std::string, std::string> &end : like ? diff : cls->ends)
		out << "      m" << (++n < 10 ? "0" : "") << n << ": end="
			<< (end.second == "\1" ? std::string("none") : inQuotes("-" + end.second)) << end.first << "\n";
	for (const std::string &root : cls->words)
		lines[root] += " class=" + cls->name;
	written[cls->pos].push_back(cls);
	}
out << "  words\n";
for (const std::pair<const std::string, std::string> &word : lines)
	{
	out << "    " << escaped(word.first) << ":" << word.second << "\n";
	const std::string &its = forms[word.first];
	int n = 0;
	for (size_t p = 0; p < its.size(); )
		{
		size_t q = its.find('\1', ++p);
		q = q == std::string::npos ? its.size() : q;
		out << "      m" << (++n < 10 ? "0" : "") << n << ": " << its.substr(p, q - p) << "\n";
		p = q;
		}
	}
out.close();
if (!out)
	{
	err = file + ": can't write it";
	return false;
	}
return true;
}

/********************************************
* FN:		SAVEATT
* SUBJ:	Write the transducer in AT&T format, one tag for each attribute.
********************************************/

bool Fst::saveAtt(const std::string &file, /*UP*/ std::string &err) const
{
std::ofstream out(file.c_str(), std::ios::out | std::ios::binary);
size_t extra = states_.size();
for (size_t from = 0; out && from < states_.size(); ++from)
	{
	for (const Arc &arc : states_[from].arcs)
		{
		const Symbol *side[2] = { &symbols_[arc.upper], &symbols_[arc.lower] };
		std::string text[2];
		for (int i = 0; i < 2; ++i)
			text[i] = side[i]->special == EPSILON ? "@0@" : side[i]->text == " " ? "@_SPACE_@"
				: side[i]->text == "\t" ? "@_TAB_@" : side[i]->text;
		// A chain of tags for a set of attributes.
		std::vector<std::string> up;
		if (side[0]->letters)
			up.push_back(text[0]);
		else
			for (const std::pair<std::string, std::string> &attr : side[0]->attrs)
				up.push_back("+" + attr.first + "=" + attr.second);
		if (up.empty())
			up.push_back("@0@");
		size_t at = from;
		for (size_t i = 0; i < up.size(); ++i)
			{
			size_t to = i + 1 == up.size() ? (size_t) arc.to : extra++;
			out << at << "\t" << to << "\t" << up[i] << "\t" << (i ? "@0@" : text[1]);
			if (!i && arc.weight)
				out << "\t" << arc.weight;
			out << "\n";
			at = to;
			}
		}
	if (states_[from].final)
		{
		out << from;
		if (states_[from].weight)
			out << "\t" << states_[from].weight;
		out << "\n";
		}
	}
out.close();
if (!out)
	{
	err = file + ": can't write it";
	return false;
	}
return true;
}

/********************************************
* FN:		CONVERT
* SUBJ:	Turn an .att into a *-morph.kbb, or back.
* NOTE:	The endings a .kbb marks with guess= go to a second .att.
********************************************/

bool Fst::convert(const std::string &from, const std::string &to, /*UP*/ std::vector<std::string> &told)
{
std::filesystem::path in(from), out(to);
std::string err;
Fst fst, guesser;
if (in.extension() == ".att" && out.extension() == ".kbb")
	{
	if (!::endsWith(out.stem().string(), "-morph"))
		{
		told.push_back(to + ": the name has to end in -morph.kbb");
		return false;
		}
	if (fst.load(from, err) && fst.saveKbb(to, err))
		return true;
	told.push_back(err);
	return false;
	}
if (in.extension() != ".kbb" || out.extension() != ".att")
	{
	told.push_back("expected an .att and a .kbb file");
	return false;
	}
if (!isKbb(from))
	{
	told.push_back(from + ": the name has to end in -morph.kbb and the first line has to be morphology");
	return false;
	}
if (!fst.loadKbb(from, guesser, told))
	return false;
bool ok = fst.saveAtt(to, err);
if (ok && guesser.states_.size())
	ok = guesser.saveAtt((out.parent_path() / (out.stem().string() + "-guess.att")).string(), err);
if (!ok)
	told.push_back(err);
return ok;
}
