#pragma once
#include "tgf/export.h"

namespace tgf {
[[noreturn]] TGF_API void assert_fail(const char* expr, const char* file, int line) noexcept;
}

#if !defined(TGF_ENABLE_ASSERTS)
#  if defined(NDEBUG)
#    define TGF_ENABLE_ASSERTS 0
#  else
#    define TGF_ENABLE_ASSERTS 1
#  endif
#endif

#if TGF_ENABLE_ASSERTS
#  define TGF_ASSERT(x) ((x) ? static_cast<void>(0) : ::tgf::assert_fail(#x, __FILE__, __LINE__))
#else
#  define TGF_ASSERT(x) static_cast<void>(sizeof(!(x)))
#endif
