// siddefs-fp.h, configured by hand from siddefs-fp.h.in for gcc / clang (groovecan has no autotools step)
#ifndef SIDDEFS_FP_H
#define SIDDEFS_FP_H
#if __cplusplus >= 202002L
#  ifndef HAVE_CXX20
#    define HAVE_CXX20
#  endif
#endif
#if __cplusplus >= 201703L
#  define LIKELY    [[ likely ]]
#  define UNLIKELY  [[ unlikely ]]
#  define MAYBE_UNUSED [[ maybe_unused ]]
#  ifndef HAVE_CXX17
#    define HAVE_CXX17
#  endif
#else
#  define LIKELY
#  define UNLIKELY
#  define MAYBE_UNUSED
#endif
#if __cplusplus >= 201402L
#  ifndef HAVE_CXX14
#    define HAVE_CXX14
#  endif
#endif
#define MAKE_UNIQUE(type, ...) std::make_unique<type>(__VA_ARGS__)
#ifndef HAVE_CXX11
#  define HAVE_CXX11
#endif
#define RESIDFP_BRANCH_HINTS 1
#define HAVE_BUILTIN_EXPECT 1
#define likely(x)      __builtin_expect(!!(x), 1)
#define unlikely(x)    __builtin_expect(!!(x), 0)
extern "C"
{
#ifndef __VERSION_CC__
extern const char* residfp_version_string;
#else
const char* residfp_version_string = "groovecan";
#endif
}
#define RESIDFP_INLINING 1
#define RESIDFP_INLINE inline
#endif // SIDDEFS_FP_H
