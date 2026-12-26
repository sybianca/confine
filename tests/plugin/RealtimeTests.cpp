// SPDX-License-Identifier: AGPL-3.0-only
// CONF-25: processBlock neither allocates nor locks, and does not care about the block size (ADR 0014).
// operator new and delete are replaced for this whole test program; on macOS a small interposing
// library also sees the C allocator and the system locks.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <random>
#include <vector>

#include "ParamTable.h"
#include "PluginProcessor.h"

#if CONFINE_RT_INTERPOSE
 #include <os/lock.h>
 #include "rt_interpose.h"
#endif
#if defined(_WIN32)
 #include <malloc.h>
#endif

namespace
{
thread_local bool countingNew = false;
thread_local int newCalls = 0; // operator new and delete

void countNew() noexcept
{
    if (countingNew)
        ++newCalls;
}

void* allocate (std::size_t size) noexcept
{
    countNew();
    return std::malloc (size != 0 ? size : 1);
}

void* allocate (std::size_t size, std::align_val_t alignment) noexcept
{
    countNew();
    const auto align = static_cast<std::size_t> (alignment);
#if defined(_WIN32)
    return _aligned_malloc (size != 0 ? size : 1, align);
#else
    void* p = nullptr;
    return posix_memalign (&p, std::max (align, sizeof (void*)), size != 0 ? size : 1) == 0 ? p : nullptr;
#endif
}

void release (void* p) noexcept
{
    if (p != nullptr)
        countNew();
    std::free (p);
}

void release (void* p, std::align_val_t) noexcept
{
    if (p != nullptr)
        countNew();
#if defined(_WIN32)
    _aligned_free (p);
#else
    std::free (p);
#endif
}

void* orThrow (void* p)
{
    if (p == nullptr)
        throw std::bad_alloc();
    return p;
}

struct Calls
{
    int fromNew = 0, heap = 0, locks = 0;
};

// Runs `f` with the detectors armed. Nothing of Catch2 may run inside: it allocates.
template <typename F>
void watch (Calls& calls, F&& f)
{
    newCalls = 0;
#if CONFINE_RT_INTERPOSE
    confineRtArm();
#endif
    countingNew = true;
    f();
    countingNew = false;
#if CONFINE_RT_INTERPOSE
    confineRtDisarm();
    calls.heap += confineRtHeapCalls();
    calls.locks += confineRtLockCalls();
#endif
    calls.fromNew += newCalls;
}

void set (ConfineProcessor& p, const char* id, float v)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

struct Head final : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setBpm (bpm);
        return position;
    }
};

using Stereo = std::array<std::vector<float>, 2>;

Stereo noise (int length, float level)
{
    std::mt19937 rng (1);
    std::uniform_real_distribution<float> sample (-level, level);
    Stereo s;
    for (auto& channel : s)
    {
        channel.resize (static_cast<std::size_t> (length));
        for (auto& x : channel)
            x = sample (rng);
    }
    return s;
}

// processBlock in place on `n` samples of `s` from `start`, watched.
void block (ConfineProcessor& p, Stereo& s, int start, int n, Calls& calls)
{
    float* channels[] = { s[0].data() + start, s[1].data() + start };
    juce::AudioBuffer<float> buffer (channels, 2, n);
    juce::MidiBuffer midi;
    watch (calls, [&] { p.processBlock (buffer, midi); });
}

constexpr int kLargestBlock = 4096;
} // namespace

void* operator new (std::size_t n) { return orThrow (allocate (n)); }
void* operator new[] (std::size_t n) { return orThrow (allocate (n)); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { return allocate (n); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { return allocate (n); }
void* operator new (std::size_t n, std::align_val_t a) { return orThrow (allocate (n, a)); }
void* operator new[] (std::size_t n, std::align_val_t a) { return orThrow (allocate (n, a)); }
void* operator new (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return allocate (n, a); }
void* operator new[] (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return allocate (n, a); }
void operator delete (void* p) noexcept { release (p); }
void operator delete[] (void* p) noexcept { release (p); }
void operator delete (void* p, std::size_t) noexcept { release (p); }
void operator delete[] (void* p, std::size_t) noexcept { release (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { release (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { release (p); }
void operator delete (void* p, std::align_val_t a) noexcept { release (p, a); }
void operator delete[] (void* p, std::align_val_t a) noexcept { release (p, a); }
void operator delete (void* p, std::size_t, std::align_val_t a) noexcept { release (p, a); }
void operator delete[] (void* p, std::size_t, std::align_val_t a) noexcept { release (p, a); }
void operator delete (void* p, std::align_val_t a, const std::nothrow_t&) noexcept { release (p, a); }
void operator delete[] (void* p, std::align_val_t a, const std::nothrow_t&) noexcept { release (p, a); }

TEST_CASE ("the allocation and lock detector sees what it is meant to see")
{
    std::mutex mutex;
    Calls fromNew, fromMalloc, fromMutex;
    int* volatile kept = nullptr; // volatile: the compiler may not drop the pairs
    watch (fromNew, [&] { kept = new int (1); delete kept; });
    watch (fromMalloc, [&] { kept = static_cast<int*> (std::malloc (sizeof (int))); std::free (kept); });
    watch (fromMutex, [&] { const std::lock_guard<std::mutex> lock (mutex); });
    CHECK (fromNew.fromNew == 2);
#if CONFINE_RT_INTERPOSE
    CHECK (fromNew.heap >= 2);
    CHECK (fromMalloc.heap == 2);
    CHECK (fromMutex.locks >= 1); // taken inside libc++, not by our code
    os_unfair_lock unfair = OS_UNFAIR_LOCK_INIT;
    Calls fromUnfair;
    watch (fromUnfair, [&] { os_unfair_lock_lock (&unfair); os_unfair_lock_unlock (&unfair); });
    CHECK (fromUnfair.locks == 1);
#endif
}

TEST_CASE ("processBlock neither allocates nor locks while every setting moves")
{
    constexpr int kBlocks = 600;
    constexpr int kAnnouncedBlock = 64; // blocks far larger than this arrive below

    ConfineProcessor p;
    Head head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, kAnnouncedBlock);

    std::mt19937 rng (25);
    std::uniform_real_distribution<float> unit (0.0f, 1.0f);
    const auto chance = [&] (float probability) { return unit (rng) < probability; };

    const auto input = noise (kLargestBlock, 1.0f);
    auto work = input;
    Calls calls;
    bool finite = true;
    std::array<double, 2> outputEnergy {}, changeEnergy {};
    int hold = 0;
    for (int b = 0; b < kBlocks; ++b)
    {
        if (hold-- <= 0) // a few blocks on one setting, so that fades get to run
        {
            hold = static_cast<int> (rng() % 6u);
            for (const auto& info : confine::params::kAll)
                p.getAPVTS().getParameter (juce::String (info.id.data(), info.id.size()))->setValueNotifyingHost (unit (rng));
            set (p, "freeze", chance (0.2f) ? 1.0f : 0.0f);
            set (p, "bypass", chance (0.1f) ? 1.0f : 0.0f);
            if (chance (0.25f))
                set (p, "decay", 60.0f); // infinite: the ceiling comes in
            if (chance (0.5f))
                set (p, "size_sync", 0.0f);
            head.bpm = 40.0 + 200.0 * static_cast<double> (unit (rng));
        }
        const int n = b % 50 == 0 ? 0 : b % 50 == 1 ? 1 : b % 50 == 2 ? kLargestBlock
                                                        : 1 + static_cast<int> (rng() % kLargestBlock);
        work = input;
        block (p, work, 0, n, calls);
        watch (calls, [&] { finite = finite && p.getTailLengthSeconds() >= 0.0; }); // CLAP asks on the audio thread too
        for (std::size_t c = 0; c < work.size(); ++c)
            for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
            {
                const double sample = work[c][i];
                const double change = sample - input[c][i];
                outputEnergy[c] += sample * sample;
                changeEnergy[c] += change * change;
                finite = finite && std::isfinite (sample);
            }
    }
    CHECK (finite);
    for (std::size_t c = 0; c < work.size(); ++c)
    {
        CAPTURE (c);
        CHECK (outputEnergy[c] > 1.0);
        CHECK (changeEnergy[c] > 1.0);
    }
    CHECK (calls.fromNew == 0);
    CHECK (calls.heap == 0);
    CHECK (calls.locks == 0);
}

TEST_CASE ("processBlock neither allocates nor locks with a side-chain")
{
    ConfineProcessor p;
    REQUIRE (p.enableAllBuses());
    set (p, "duck", 100.0f);
    set (p, "duck_source", 1.0f);
    p.prepareToPlay (48000.0, 512);
    auto main = noise (512, 0.5f), side = noise (512, 0.5f);
    float* channels[] = { main[0].data(), main[1].data(), side[0].data(), side[1].data() };
    juce::AudioBuffer<float> buffer (channels, 4, 512);
    juce::MidiBuffer midi;
    Calls calls;
    watch (calls, [&] { p.processBlock (buffer, midi); });
    CHECK (calls.fromNew + calls.heap + calls.locks == 0);
}

TEST_CASE ("the output does not depend on the block sizes")
{
    constexpr int kLength = 48000;
    constexpr int kReferenceBlock = 128;
    const bool endless = GENERATE (false, true);
    CAPTURE (endless);

    const auto render = [&] (auto&& nextSize)
    {
        ConfineProcessor p;
        Head head;
        head.bpm = 97.0;
        p.setPlayHead (&head);
        for (const auto& [id, value] : { std::pair { "shape", endless ? 75.0f : -75.0f }, { "size_sync", 6.0f },
                                         { "pre_delay_sync", 3.0f }, { "density", 70.0f }, { "mod_depth", 50.0f },
                                         { "mod_rate", 3.0f }, { "low_cut", 200.0f }, { "high_cut", 6000.0f },
                                         { "width", 150.0f }, { "mix", 60.0f }, { "output", -3.0f },
                                         { "decay", endless ? 60.0f : 2.0f } })
            set (p, id, value);
        p.prepareToPlay (48000.0, kReferenceBlock);
        auto s = noise (kLength, 1.0f);
        Calls calls;
        for (int start = 0; start < kLength;)
        {
            const int n = std::min (nextSize(), kLength - start);
            block (p, s, start, n, calls);
            start += n;
        }
        CHECK (calls.fromNew + calls.heap + calls.locks == 0);
        return s;
    };

    const auto reference = render ([] { return kReferenceBlock; });
    // A silent render would compare equal whatever happened.
    CHECK (std::any_of (reference[0].end() - kReferenceBlock, reference[0].end(), [] (float x) { return std::abs (x) > 0.01f; }));
    std::mt19937 rng (4096);
    int count = 0;
    const auto varied = render ([&]
    {
        ++count;
        if (count <= 200)
            return 1;
        if (count % 7 == 0)
            return 0;
        if (count % 7 == 1)
            return kLargestBlock;
        return 1 + static_cast<int> (rng() % kLargestBlock);
    });
    for (std::size_t c = 0; c < 2; ++c)
    {
        CAPTURE (c);
        CHECK (std::memcmp (reference[c].data(), varied[c].data(), kLength * sizeof (float)) == 0);
    }
}
