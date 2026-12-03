// Scale.h - scale definitions and "snap to nearest allowed note" logic
#pragma once

#include <cmath>
#include <initializer_list>

namespace uz
{
constexpr unsigned bits (std::initializer_list<int> semitones)
{
    unsigned m = 0;
    for (int s : semitones)
        m |= 1u << s;
    return m;
}

struct ScaleDef
{
    const char* name;
    unsigned    mask; // bit i set -> (root + i semitones) is an allowed note
};

constexpr ScaleDef kScales[] = {
    { "Chromatic",              0xFFFu },
    { "Major",                  bits ({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "Natural Minor",          bits ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic Minor",         bits ({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "Melodic Minor",          bits ({ 0, 2, 3, 5, 7, 9, 11 }) },
    { "Major Pentatonic",       bits ({ 0, 2, 4, 7, 9 }) },
    { "Minor Pentatonic",       bits ({ 0, 3, 5, 7, 10 }) },
    { "Blues",                  bits ({ 0, 3, 5, 6, 7, 10 }) },
    { "Dorian",                 bits ({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "Phrygian",               bits ({ 0, 1, 3, 5, 7, 8, 10 }) },
    { "Lydian",                 bits ({ 0, 2, 4, 6, 7, 9, 11 }) },
    { "Mixolydian",             bits ({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "Phrygian Dominant (Hijaz)", bits ({ 0, 1, 4, 5, 7, 8, 10 }) },
};
constexpr int kNumScales = (int) (sizeof (kScales) / sizeof (kScales[0]));

inline const char* noteName (int pitchClass)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((pitchClass % 12) + 12) % 12];
}

inline bool isAllowed (int midiNote, int key, unsigned mask)
{
    const int rel = (((midiNote - key) % 12) + 12) % 12;
    return (mask & (1u << rel)) != 0;
}

/** Returns the allowed MIDI note nearest to `midi`.
    `prev` is the previously chosen note (or -1). A small hysteresis stops the target from
    flickering between two notes when the singer sits right between them. */
inline int quantize (float midi, int key, unsigned mask, int prev, float hysteresis)
{
    const int base = (int) std::floor (midi);
    int   best     = base;
    float bestDist = 1e9f;

    for (int n = base - 3; n <= base + 4; ++n)
    {
        if (! isAllowed (n, key, mask))
            continue;
        const float d = std::fabs (midi - (float) n);
        if (d < bestDist) { bestDist = d; best = n; }
    }

    if (prev >= 0 && prev != best && isAllowed (prev, key, mask))
        if (std::fabs (midi - (float) prev) <= bestDist + hysteresis)
            return prev;

    return best;
}

} // namespace uz
