/*******************************************************************************
Copyright (c) 2001-2010 by Text Analysis International, Inc.
All rights reserved.
********************************************************************************
*
* NAME:	DYN.H
* FILE:	c:\lite\dyn.h
* CR:		01/29/99 AM.
* SUBJ:	Explicit loading of dynamic link libraries (DLL).
* NOTE:	To enable VisualText (GUI) to load new analyzers at will, each
*			with its own user.dll for extending the Lite Library functionality.
*
*******************************************************************************/

#ifndef LITE_DYN_H_
#define LITE_DYN_H_

//#include "lite/delt.h"

class Parse;
class Iarg;
class Auser;		// 02/13/01 AM.
class NLP;			// 01/23/02 AM.

// NLP-ENGINE-516: HINSTANCE typedef on Linux. Same shape as the typedef in
// prim/dyn.h and lite/nlp.h — guarded so all three are duplicate-safe. On
// Windows HINSTANCE comes from <windows.h> via StdAfx.h.
#ifdef LINUX
#ifndef NLP_HINSTANCE_TYPEDEF_
#define NLP_HINSTANCE_TYPEDEF_
typedef void *HINSTANCE;
#endif
#endif

//extern void load_dll();
// NLP-ENGINE-516: call_runAnalyzer is cross-platform — uses GetProcAddress
// on Windows and dlsym on Linux/macOS. load_dll/unload_dll prototypes come
// from include/Api/prim/dyn.h (also cross-platform).
bool call_runAnalyzer(
	HINSTANCE hLibrary,
	Parse *parse
	);

// The compiled library's run_callee(), which callanalyzer() runs it by, or 0 if
// the library was generated before there was one (#833).
typedef bool (*CALLEEFN)(Parse *parse);
CALLEEFN find_runCallee(HINSTANCE hLibrary);

// The compiled library's run_callee_table(): table i of the analyzer's kb/user
// tables as they were when it was compiled, or 0 if the library was generated
// before it carried them. Returns the table's length, or -1 past the last one.
// data comes back 0 for a lazy *full file, which stays on disk.
typedef long (*CALLEETABLEFN)(long i, const char **name, const unsigned char **data);
CALLEETABLEFN find_runCalleeTable(HINSTANCE hLibrary);

#ifndef LINUX
// Legacy lite-side prototypes for the Windows user.dll path. load_dll /
// unload_dll are duplicated here from prim/dyn.h; the user-extension
// helpers below are Windows-only.
HINSTANCE load_dll(_TCHAR *path);

bool call_ucodeAction(
	HINSTANCE hLibrary,
	_TCHAR *func,
	Delt<Iarg> *args,
	Auser *auser
//	Parse *parse
	);
bool call_ucodeAlgo(															// 02/27/01 AM.
	HINSTANCE hLibrary,
	Parse *parse,
	_TCHAR *name
	);
bool call_ucodeIni(															// 01/23/02 AM.
	HINSTANCE hLibrary,
	NLP *nlp
	);
bool call_ucodeFin(															// 01/23/02 AM.
	HINSTANCE hLibrary,
	NLP *nlp
	);

void unload_dll(HINSTANCE hLibrary);
#endif

#endif
