"""Source edits for patches/stereo-downmix.patch (GitHub issue #15).

Shared by tools/Build-StereoDownmixRuntime.py (Windows relink) and anyone
regenerating the patch. Each edit must match exactly once, so a changed SDK
source stops the build instead of being patched blindly.
"""

OLD_STEREO_X86_START = 'inline void sequential_6_BE_to_interleaved_2_LE(float* output, const float* input,\n                                                size_t ch_sample_count) {\n  assert_true(ch_sample_count % 4 == 0);'

NEW_STEREO = '''// [OutRun] 5.1 -> stereo downmix (GitHub issue #15). The original code
// scaled everything by 0.4 (fronts about -8 dB, centre about -14 dB), so
// stereo output was much quieter than 5.1, and the non-x86 copy swapped the
// surrounds. Standard downmix instead: L = FL + 0.707 C + 0.707 SL,
// R = FR + 0.707 C + 0.707 SR, LFE dropped (as most 5.1 -> 2.0 downmixes do).
// A soft limiter keeps the louder sum from clipping: samples up to 0.8 pass
// unchanged, above that they bend smoothly towards 1.0.
inline float stereo_soft_limit(float x) {
  const float a = std::fabs(x);
  if (!(a > 0.8f)) {
    return x;
  }
  return std::copysign(0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f), x);
}

inline void sequential_6_BE_to_interleaved_2_LE(float* output, const float* input,
                                                size_t ch_sample_count) {
  // Default 5.1 channel mapping is fl, fr, fc, lfe, sl, sr
  // https://docs.microsoft.com/en-us/windows/win32/xaudio2/xaudio2-default-channel-mapping
  constexpr float kMinus3dB = 0.70710678f;
  for (size_t sample = 0; sample < ch_sample_count; sample++) {
    const float fl = rex::byte_swap(input[0 * ch_sample_count + sample]);
    const float fr = rex::byte_swap(input[1 * ch_sample_count + sample]);
    const float fc = rex::byte_swap(input[2 * ch_sample_count + sample]);
    const float sl = rex::byte_swap(input[4 * ch_sample_count + sample]);
    const float sr = rex::byte_swap(input[5 * ch_sample_count + sample]);
    const float center = kMinus3dB * fc;
    output[sample * 2] = stereo_soft_limit(fl + center + kMinus3dB * sl);
    output[sample * 2 + 1] = stereo_soft_limit(fr + center + kMinus3dB * sr);
  }
}

'''


def _cut(text, start, end, what):
    """Remove text from `start` (inclusive) to `end` (exclusive); both must occur once."""
    if text.count(start) != 1 or text.count(end) != 1:
        raise RuntimeError('Unrecognized source around ' + what)
    a = text.index(start)
    b = text.index(end, a)
    return text[:a] + text[b:]


def _once(text, old, new, what):
    if text.count(old) != 1:
        raise RuntimeError('Unrecognized source around ' + what)
    return text.replace(old, new)


def patch_conversion_h(src):
    src = _once(src, '#include <cstdint>\n', '#include <cmath>\n#include <cstdint>\n', 'conversion.h includes')
    # x86 SSE version: from its signature up to '#else'.
    src = _cut(src, OLD_STEREO_X86_START, '#else\n', 'x86 stereo downmix')
    # Scalar (non-x86) version: from its signature up to '#endif'.
    scalar_start = ('inline void sequential_6_BE_to_interleaved_2_LE(float* output, const float* input,\n'
                    '                                                size_t ch_sample_count) {\n'
                    '  // Default 5.1 channel mapping is fl, fr, fc, lf, bl, br')
    src = _cut(src, scalar_start, '#endif\n', 'scalar stereo downmix')
    # One shared scalar version after the #endif.
    src = _once(src, '#endif\n\n}  // namespace rex::audio::conversion',
                '#endif\n\n' + NEW_STEREO + '}  // namespace rex::audio::conversion', 'conversion.h end')
    return src


def patch_sdl_audio_driver(src):
    # One log line so player logs show which output path is in use.
    return _once(src, '''  if (!SDL_ResumeAudioDevice(sdl_device)) {''',
                 '''  REXAPU_INFO("SDL audio output: {} Hz, {} channel(s){}", desired_spec.freq,
              sdl_device_channels_,
              sdl_device_channels_ == 2 ? " (5.1 -> stereo downmix)" : "");

  if (!SDL_ResumeAudioDevice(sdl_device)) {''', 'sdl_audio_driver resume')
