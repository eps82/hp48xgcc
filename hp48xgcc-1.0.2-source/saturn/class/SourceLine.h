
#ifndef SourceLine_h
#define SourceLine_h

#pragma interface

#include <Str.h>

class SourceLine {

	int a_ext(const Str & x);
	int n_ext(const Str & x);

public:

	Str	label;
	Str	obc;
	int	alp_ext;
	int	num_ext;
	Str	para;
	int	binlen;
	bool	encoded;

	SourceLine (const Str & l, const Str & o, const Str & x, const Str & p) :
		label(l), obc(o), alp_ext(a_ext(x)), num_ext(n_ext(x)),
		para(p), binlen(0), encoded(false) { } ;
		
	SourceLine (void) : alp_ext(-1), num_ext(-1), binlen(0), encoded(false) { } ; 
	 	
};


#endif SourceLine_h

