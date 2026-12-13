/* Unified modern host configuration for GCC 2.7.2 targeting Saturn (HP48/HP49G).
 * Supports Windows MSVC (x86 Win32 and x64 LLP64) and Linux (x86_64 LP64).
 */

#ifndef HP48XGCC_XM_HOST_H
#define HP48XGCC_XM_HOST_H

#define FALSE 0
#define TRUE 1

#define HOST_BITS_PER_CHAR     8
#define HOST_BITS_PER_SHORT    16
#define HOST_BITS_PER_INT      32
#define HOST_BITS_PER_LONGLONG 64

#if defined(_WIN64)
  /* Windows x64 (LLP64): long is 32 bits, pointers are 64 bits. */
  #define HOST_BITS_PER_LONG 32
  #define HOST_WIDE_INT long long
  #define HOST_BITS_PER_WIDE_INT 64
#elif defined(_WIN32)
  /* Windows x86 (ILP32) */
  #define HOST_BITS_PER_LONG 32
#elif defined(__LP64__) || defined(__x86_64__) || defined(__aarch64__)
  /* Modern 64-bit Linux/Unix (LP64) */
  #define HOST_BITS_PER_LONG 64
#else
  #define HOST_BITS_PER_LONG 32
#endif

#define SUCCESS_EXIT_CODE 0
#define FATAL_EXIT_CODE 33

#if defined(_WIN32)
  #include <stdlib.h>
  #include <string.h>
  #include <malloc.h>
  #include <io.h>
  #include <fcntl.h>
  #include <sys/stat.h>

  #ifndef USG
    #define USG 1
  #endif
  #ifndef ONLY_INT_FIELDS
    #define ONLY_INT_FIELDS 1
  #endif
  #ifndef USE_PROTOTYPES
    #define USE_PROTOTYPES 1
  #endif
  #ifndef HAVE_PUTENV
    #define HAVE_PUTENV 1
  #endif
  #ifndef HAVE_VPRINTF
    #define HAVE_VPRINTF 1
  #endif
  #ifndef HAVE_STRERROR
    #define HAVE_STRERROR 1
  #endif

  #define NO_SYS_SIGLIST 1
  #define bcmp(a,b,c) memcmp ((a), (b), (c))
  #define bcopy(a,b,c) memcpy ((b), (a), (c))
  #define bzero(a,b) memset ((a), 0, (b))
  #define index  strchr
  #define rindex strrchr
  #define kill(a,b) raise(b)

  #ifndef alloca
    #define alloca _alloca
  #endif

  #define OBJECT_SUFFIX ".o"
  #define EXECUTABLE_SUFFIX ".exe"
  #define PATH_SEPARATOR ';'
  #define DIR_SEPARATOR '\\'

  /* Windows UCRT _access() only permits 0 (F_OK), 2 (W_OK), 4 (R_OK), 6 (R|W).
     Passing X_OK == 1 triggers an immediate invalid-parameter crash on MSVC. */
  #ifndef R_OK
    #define R_OK 4
    #define W_OK 2
    #define X_OK 4
  #endif

  #ifndef S_IRUSR
    #define S_IRUSR 0000400
    #define S_IWUSR 0000200
    #define S_IXUSR 0000100
    #define S_IRGRP 0000040
    #define S_IWGRP 0000020
    #define S_IXGRP 0000010
    #define S_IROTH 0000004
    #define S_IWOTH 0000002
    #define S_IXOTH 0000001
    #define S_IRWXU (S_IRUSR | S_IWUSR | S_IXUSR)
  #endif
  #ifndef S_ISREG
    #define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
  #endif
  #ifndef S_ISDIR
    #define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
  #endif
#else
  /* Modern Linux / POSIX host */
  #include <stdlib.h>
  #include <string.h>

  #ifndef POSIX
    #define POSIX 1
  #endif
  #ifndef USG
    #define USG 1
  #endif
  #ifndef HAVE_VPRINTF
    #define HAVE_VPRINTF 1
  #endif
  #ifndef HAVE_PUTENV
    #define HAVE_PUTENV 1
  #endif
  #ifndef HAVE_STRERROR
    #define HAVE_STRERROR 1
  #endif
  #define NO_SYS_SIGLIST 1
  #define bcmp(a,b,c) memcmp ((a), (b), (c))
  #define bcopy(a,b,c) memcpy ((b), (a), (c))
  #define bzero(a,b) memset ((a), 0, (b))
  #define index  strchr
  #define rindex strrchr
#endif

/* Ensure our 64-bit-safe obstack.h (PTR_INT_TYPE = ptrdiff_t) is loaded
   before any upstream gcc-2.7.2/ file includes "obstack.h". */
#include "../../overrides/obstack.h"

/* Target machine description */
#include "tm.h"

#endif /* HP48XGCC_XM_HOST_H */
