#pragma once
#if defined(TGF_STATIC) || !defined(_WIN32)
#  define TGF_API
#elif defined(TGF_BUILDING)
#  define TGF_API __declspec(dllexport)
#else
#  define TGF_API __declspec(dllimport)
#endif
