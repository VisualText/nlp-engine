/*******************************************************************************
Copyright (c) 2026 by VisualText.
All rights reserved.
********************************************************************************
*
* NAME:	FST.H
* FILE:	consh/fst.h
* SUBJ:	A finite-state transducer that gives the analyses of a word.
* NOTE:	Reads the AT&T text format (.att) that foma and HFST write. Knows
*			nothing of the KB; CG::morphWord makes concepts of its analyses.
*			Design: docs/design/fst.md.
*
*******************************************************************************/

#ifndef FST_H_
#define FST_H_

#include <map>
#include <string>
#include <utility>
#include <vector>

class Fst
{
public:
	// One analysis: attr=value pairs, pos first, then root.
	struct Reading
		{
		std::vector<std::pair<std::string, std::string> > attrs;
		double weight = 0;
		bool lower = false;			// A guess=lower: not for a word with a capital.
		};

	// Read FILE, and the .tags file of the same name if there is one. False if it
	// can't be used; ERR says why.
	bool load(const std::string &file, /*UP*/ std::string &err);

	// Whether a file is such a transducer written as a .kbb, and not KB data.
	static bool isKbb(const std::string &file);

	// Read one. Its guess= endings go in GUESSER, which has no states if there
	// are none. Lines with a mistake are left out and reported in MISTAKES.
	bool loadKbb(const std::string &file, /*UP*/ Fst &guesser, std::vector<std::string> &mistakes);

	// Turn an .att file into a *-morph.kbb, or back. TOLD gets any messages.
	static bool convert(const std::string &from, const std::string &to,
		/*UP*/ std::vector<std::string> &told);

	bool empty() const { return states_.empty(); }

	// Add WORD's analyses to LIST, lowest weight first. False if it gave up
	// before trying everything; what it had found by then is in LIST.
	bool lookup(const std::string &word, /*UP*/ std::vector<Reading> &list) const;

	// The other way: every form of the word with this root, in FORMS, as many
	// readings in LIST. In the order of the file. False if it gave up.
	bool generate(const std::string &root, /*UP*/ std::vector<std::string> &forms,
		std::vector<Reading> &list) const;

	const std::string &name() const { return name_; }	// pt-verbs
	const std::string &file() const { return file_; }
	bool guesser() const { return guess_; }		// Named *-guess or *_guess.
	bool complained = false;							// Its limit was reported.

private:
	enum Special { NONE, EPSILON, IDENTITY, UNKNOWN };
	struct Symbol
		{
		std::string text;
		Special special = NONE;
		bool lower = false;			// On the word side of some arc.
		bool letters = true;			// Spells part of the root. Else a tag.
		std::vector<std::pair<std::string, std::string> > attrs;	// A tag's.
		};
	struct Arc { int upper, lower, to; double weight; };
	struct State { std::vector<Arc> arcs; bool final = false; double weight = 0; };

	struct Listed
		{
		std::string form, root;
		std::vector<std::pair<std::string, std::string> > attrs;	// Without root.
		double weight = 0;
		};
	enum { END = 1 };				// The final state of one read from a .kbb.

	// In fstkbb.cpp.
	int newState();
	int letter(const std::string &ch);
	int tag(const std::vector<std::pair<std::string, std::string> > &attrs);
	void path(int from, const std::string &root, const std::string &form,
		const std::vector<std::pair<std::string, std::string> > &attrs, double weight);
	void shrink();
	bool listAll(/*UP*/ std::vector<Listed> &list, std::string &err) const;
	bool saveKbb(const std::string &file, /*UP*/ std::string &err) const;
	bool saveAtt(const std::string &file, /*UP*/ std::string &err) const;

	int symbol(const std::string &text, /*UP*/ std::string &err);
	int state(long num);
	bool readTags(const std::string &file, /*UP*/ std::string &err);
	Reading reading(const std::vector<std::pair<int, std::string> > &out) const;

	std::string name_, file_;
	bool guess_ = false;
	std::vector<Symbol> symbols_;
	std::map<std::string, int> symbolIds_;
	std::vector<State> states_;
	std::map<long, int> stateIds_;
};

#endif
