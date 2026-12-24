#pragma once
// outrun patch (j, 2026-12-17): the texture packs' and AI textures' log lines, through the game's log in the build
// (REXLOG) and to stderr in the stand-alone tests (tests/texture_packs_test.cpp).
#if defined(OUTRUN_TEXPACKS_STANDALONE)
#include <cstdio>
#include <format>
#define TEXLOG_INFO(...) std::fprintf(stderr, "I %s\n", std::format(__VA_ARGS__).c_str())
#define TEXLOG_WARN(...) std::fprintf(stderr, "W %s\n", std::format(__VA_ARGS__).c_str())
#define TEXLOG_ERROR(...) std::fprintf(stderr, "E %s\n", std::format(__VA_ARGS__).c_str())
#else
#include <rex/logging.h>
#define TEXLOG_INFO(...) REXLOG_INFO(__VA_ARGS__)
#define TEXLOG_WARN(...) REXLOG_WARN(__VA_ARGS__)
#define TEXLOG_ERROR(...) REXLOG_ERROR(__VA_ARGS__)
#endif
