/*******************************************************************************
*
* NAME:	VARCHECK.H
* FILE:	lite/varcheck.h
* CR:		01/01/27 DD.
* SUBJ:	Warn of variables that are read but never set.
* NOTE:	A misspelled variable has no value, and that is not an error, so the
*			analyzer just gives a wrong answer. While the pass files are parsed,
*			this notes each G and L variable and each place that can set one.
*			It changes nothing in the analyzer.
*			N, S and X are left alone: dictionaries and other passes set those.
*******************************************************************************/

#ifndef VARCHECK_H_
#define VARCHECK_H_

#include "ivar.h"

class RFASem;

class VarCheck
{
public:
	static void start();									// A new analyzer.
	static void seen(enum Ivartype, _TCHAR *name, long pass, long line);
	static void set(RFASem *, long pass);			// Assigned, ++ or --.
	static void setOutput(RFASem *, long pass);	// Left of <<.
	static void setLocal(_TCHAR *name, long pass);	// Parameter.
	static void argument(_TCHAR *fn, RFASem *, bool ref, long pass);
	static void report(bool console);				// Write the warnings.
};

#endif
