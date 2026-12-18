#ifndef NLP_CS_INCLUDE_CONSH_ARG_H
#define NLP_CS_INCLUDE_CONSH_ARG_H

/****************************************
Copyright © 1995 by Conceptual Systems.
Copyright (c) 1995 by Conceptual Systems.
All rights reserved.
*****************************************/ 
/*******************************************************************************
*
*									ARG.H
*
* FILE:	conch.¹/arg.h
* SUBJ:	Declarations for command-line parsing.
* CR:	8/20/95 AM.
*
*******************************************************************************/
#include "prim/unicu.h"

// The words of one KB command, of any length (#861). Args are kept as
// offsets into it, since it moves as it grows.
#include <vector>
class ArgBuf
{
public:
	ArgBuf() : v_(1) {}
	operator _TCHAR *()		{ return &v_[0]; }
	void clear()				{ v_.assign(1, '\0'); }
	void add(_TCHAR ch)		{ v_.back() = ch; v_.push_back('\0'); }
	long size() const			{ return (long) v_.size() - 1; }
private:
	std::vector<_TCHAR> v_;	// Always ends with an extra '\0'.
};

extern LIBCONSH_API bool
arg_get(
	std::_t_istream *fp,			/* Stream to read from.				*/
	ALIST *alist,		// List manager.									// 08/14/02 AM.
	/*DU*/
	_TCHAR *cup,			/* Lookahead char.					*/
	ArgBuf &buf,			/* Buffer for placing arg.			*/
	LIST **args,
	LIST **end			/* Args to add to.					*/
	);
extern LIBCONSH_API bool
arg_get_comment(
	std::_t_istream *fp,			/* Stream to read from.				*/
	/*DU*/
	_TCHAR *cup			/* Lookahead char.					*/
	);
extern LIBCONSH_API bool
arg_get_block_comment(
	std::_t_istream *fp,			/* Stream to read from.				*/
	/*DU*/
	_TCHAR *cup,			/* Lookahead char.					*/
	bool &crossedEol		/* True if the comment spanned a newline.	*/
	);
extern LIBCONSH_API bool
arg_get_str(
	std::_t_istream *fp,			/* Stream to read from.			*/
	ALIST *alist,		// List manager.									// 08/14/02 AM.
	std::_t_ostream *out,																// 06/21/03 AM.
	/*DU*/
	int ci,
	_TCHAR *cup,			/* Lookahead char.				*/
	ArgBuf &buf,			/* Buffer for arg.				*/
	LIST **args,
	LIST **end		/* Args to add to.					*/
	);
extern LIBCONSH_API void
args_pp(
	LIST *args,
	std::_t_ostream *out,
	_TCHAR *buf
	);
extern LIBCONSH_API bool
args_read(
	std::_t_istream *fp,						/* Stream to read.			*/
	std::_t_ostream *out,						/* Stream to echo to.		*/
	bool silent_f,					/* True if not echoing.		*/
	ALIST *alist,		// List manager.									// 08/14/02 AM.
	ArgBuf &buf,					/* Buffer for args.			*/
	/*DU*/
	LIST **args						/* List of ptrs to args.	*/
	);

#endif // NLP_CS_INCLUDE_CONSH_ARG_H
