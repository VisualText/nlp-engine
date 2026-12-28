/*******************************************************************************
Copyright (c) 2026 by VisualText.
All rights reserved.
********************************************************************************
*
* NAME:	READINGS.H
* FILE:	lite/readings.h
* SUBJ:	The readings (complete analyses) of a word's node.
*
*******************************************************************************/

#ifndef READINGS_H_
#define READINGS_H_

#include <string>
#include <utility>
#include <vector>
#include "my_tchar.h"

class Pn;
class Parse;
struct con;

class Readings
{
public:
	// The node's readings, in dictionary order. Empty if it has none.
	static void of(Pn *pn, /*UP*/ std::vector<struct con *> &list);

	// Whether one reading has every value in COND, eg "pos=verb vform=past".
	static bool fits(struct con *reading, const _TCHAR *cond);

	// Whether any reading, or every reading, of a node fits.
	static bool any(Pn *pn, const _TCHAR *cond);
	static bool all(Pn *pn, const _TCHAR *cond);

	// Whether any reading gives a part of speech.
	static bool havePos(Pn *pn);

	// Whether COND is one or more attr=value pairs.
	static bool wellFormed(const _TCHAR *cond);

	// Split COND into its pairs. False if malformed. An empty one has none.
	static bool pairs(const _TCHAR *cond,
		/*UP*/ std::vector<std::pair<std::string, std::string> > &list);

	// Drop the readings that don't fit (KEEP) or that do. Returns how many are
	// left, or 0 and no change if none would be.
	static long narrow(Pn *pn, const _TCHAR *cond, bool keep, Parse *parse);

	// Give a node the readings of a word that a transducer analyzed (see
	// CG::morphWord), as the tokenizer does for a word in a .dict and .kbb. What the
	// dictionary put on the node stays.
	static void put(Pn *pn, struct con *word, Parse *parse);
};

#endif
