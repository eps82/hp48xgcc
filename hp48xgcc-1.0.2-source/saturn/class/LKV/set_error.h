#ifndef set_error_h
#define set_error_h

#pragma interface

// extern "C" int check_abort(void);
extern "C" void   set_error(const char * msg1, const char * msg2);
extern "C" void   add_error(const char * msg1, const char * msg2);
extern "C" char * get_error(void);
extern "C" int    test_error(void);
extern "C" void   disp_error(void);
extern "C" void   AutoDispOff(void);

#endif

