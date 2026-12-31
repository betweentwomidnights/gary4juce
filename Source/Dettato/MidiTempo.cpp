// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

#include "MidiTempo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <regex>

namespace
{
    using midi_parts::Part;

    struct Attack { double time, weight; };

    double drumWeight(int key)
    {
        switch (key)
        {
            case 35: case 36: return 2.5;   // kick
            case 38: case 40: return 2.0;   // snare
            case 37: case 39: return 1.5;   // side stick, clap
            default: return 0.7;
        }
    }

    // Notes struck together make one attack, so a full chord does not drown the beat.
    std::vector<Attack> attacksOf(const std::vector<Part>& parts)
    {
        constexpr double together = 0.035;
        constexpr int bassBelow = 52;
        std::vector<Attack> all, merged;
        for (const auto& part : parts)
            for (const auto& note : part.notes)
                all.push_back({ note.onset, part.isDrum ? drumWeight(note.pitch) : note.pitch < bassBelow ? 1.4 : 1.0 });
        std::stable_sort(all.begin(), all.end(), [](const Attack& a, const Attack& b) { return a.time < b.time; });
        for (size_t first = 0; first < all.size();)
        {
            double weight = 0.0, moment = 0.0;
            auto last = first;
            for (; last < all.size() && all[last].time - all[first].time < together; ++last)
            {
                weight += all[last].weight;
                moment += all[last].weight * all[last].time;
            }
            merged.push_back({ moment / weight, std::sqrt(weight) });
            first = last;
        }
        return merged;
    }

    constexpr double kSlowest = 48.0, kFastest = 200.0, kResolution = 0.05;
    constexpr int kTempos = 3041;   // from kSlowest to kFastest
    double tempoAt(size_t i) { return kSlowest + kResolution * (double) i; }

    // How well the attacks agree with a pulse of so many to the beat, at each tempo: 1 if all fall on it.
    std::vector<double> agreement(const std::vector<Attack>& attacks, int division)
    {
        // Long songs are read in sections, because a small drift would cancel out over all of one.
        constexpr double section = 75.0;
        const double end = juce::jmax(0.001, attacks.back().time);
        const int sections = juce::jmax(1, (int) std::ceil(end / section));
        std::vector<double> result((size_t) kTempos), real, imaginary;
        for (int s = 0; s < sections; ++s)
        {
            real.assign((size_t) kTempos, 0.0);
            imaginary.assign((size_t) kTempos, 0.0);
            double total = 0.0;
            for (const auto& attack : attacks)
            {
                if (juce::jmin(sections - 1, (int) (attack.time / end * sections)) != s)
                    continue;
                total += attack.weight;
                const double turn = juce::MathConstants<double>::twoPi * division * attack.time / 60.0;
                const double stepRe = std::cos(turn * kResolution), stepIm = std::sin(turn * kResolution);
                double re = attack.weight * std::cos(turn * kSlowest), im = attack.weight * std::sin(turn * kSlowest);
                for (size_t i = 0; i < (size_t) kTempos; ++i)
                {
                    real[i] += re;
                    imaginary[i] += im;
                    const double next = re * stepRe - im * stepIm;
                    im = re * stepIm + im * stepRe;
                    re = next;
                }
            }
            if (total > 0.0)
                for (size_t i = 0; i < (size_t) kTempos; ++i)
                    result[i] += std::hypot(real[i], imaginary[i]) / total / sections;
        }
        return result;
    }
}

namespace midi_parts
{
    double tempoOf(const std::vector<Part>& parts)
    {
        const auto attacks = attacksOf(parts);
        if (attacks.size() < 8 || attacks.back().time - attacks.front().time < 3.0)
            return 0.0;

        // How much each clue counts. Chosen on renders and simple grooves whose tempo is known.
        // A plain eighth note groove can be heard as double speed if the beat itself counts for more.
        constexpr double likely = 100.0, unlikely = 0.921, fast = 1.0, tripletBeat = 0.526;
        constexpr double beatsWeight = 0.45, halvesWeight = 0.369, sixteenthsWeight = 0.441;
        const auto beats = agreement(attacks, 1);
        double best = 0.0, bestScore = -1.0e9;
        for (const bool triplets : { false, true })     // the beat divides in three, as in 6/8
        {
            const auto halves = agreement(attacks, triplets ? 3 : 2), sixteenths = agreement(attacks, triplets ? 6 : 4);
            for (size_t i = 0; i < beats.size(); ++i)
            {
                const double octaves = std::log2(tempoAt(i) / likely);
                const double score = beatsWeight * beats[i] + halvesWeight * halves[i] + sixteenthsWeight * sixteenths[i]
                    - unlikely * octaves * octaves - fast * juce::jmax(0.0, std::log2(tempoAt(i) / 140.0))
                    - (triplets ? tripletBeat : 0.0);
                if (score > bestScore)
                {
                    bestScore = score;
                    best = tempoAt(i);
                }
            }
        }
        // Songs are mostly at whole tempos, and the fit is no finer than this.
        const double whole = std::round(best);
        return std::abs(best - whole) < 0.11 ? whole : std::round(best * 10.0) / 10.0;
    }

    double requestedTempo(const juce::var& metadata)
    {
        const auto parameters = metadata.getProperty("parameters", {});
        const auto usable = [](double bpm) { return bpm >= 20.0 && bpm <= 400.0; };
        for (const auto& bpm : { parameters.getProperty("bpm", {}), parameters.getProperty("host_bpm", {}),
                                 parameters.getProperty("planning", {}).getProperty("bpm", {}) })
            if (usable((double) bpm))
                return (double) bpm;

        // yuey and ACE Music are sent a score, and jerry and sa3 are told in the prompt.
        const auto find = [&](const char* key, const char* pattern)
        {
            const auto text = parameters.getProperty(key, {}).toString().toStdString();
            const std::regex expression(pattern, std::regex::icase);
            double bpm = 0.0;
            for (std::sregex_iterator match(text.begin(), text.end(), expression), none; match != none; ++match)
                bpm = juce::String((*match)[1].str()).getDoubleValue();     // gary adds its own at the end
            return usable(bpm) ? bpm : 0.0;
        };
        if (const double bpm = find("abc", R"(Q:\s*1/4\s*=\s*(\d+(?:\.\d+)?))"); bpm > 0.0)
            return bpm;
        return find("prompt", R"((\d+(?:\.\d+)?)\s*bpm\b)");
    }

    double chooseTempo(double heard, double requested, double otherwise)
    {
        if (heard <= 0.0)
            return requested > 0.0 ? requested : otherwise;
        // Renders come out a little faster or slower than asked: up to 4% in those measured.
        for (const double octave : { 0.5, 1.0, 2.0 })
            if (requested > 0.0 && std::abs(heard * octave / requested - 1.0) < 0.04)
                return requested;
        return heard;
    }
}
