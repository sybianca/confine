// SPDX-License-Identifier: AGPL-3.0-only
#include "ResponseWorker.h"

#include <utility>

namespace confine::ui
{

ResponseWorker::ResponseWorker (Render render) : juce::Thread ("Confine curve"), render_ (std::move (render))
{
    idle_.signal();
}

ResponseWorker::~ResponseWorker()
{
    stopThread (-1);
    cancelPendingUpdate();
}

void ResponseWorker::request (const ResponseRequest& r)
{
    {
        const juce::ScopedLock lock (lock_);
        pending_ = r;
        idle_.reset();
    }
    if (! isThreadRunning())
        startThread();
    notify();
}

bool ResponseWorker::waitUntilIdle (int timeoutMs) { return idle_.wait (timeoutMs); }
void ResponseWorker::deliverPending() { handleUpdateNowIfNeeded(); }

void ResponseWorker::run()
{
    while (! threadShouldExit())
    {
        std::optional<ResponseRequest> next;
        {
            const juce::ScopedLock lock (lock_);
            next = std::exchange (pending_, std::nullopt);
            if (! next)
                idle_.signal();
        }
        if (! next)
        {
            wait (-1);
            continue;
        }
        // Delivered even when a newer request has arrived meanwhile: a long drag must keep moving the curve.
        const auto data = render_ (*next);
        {
            const juce::ScopedLock lock (lock_);
            result_ = data;
        }
        triggerAsyncUpdate();
    }
}

void ResponseWorker::handleAsyncUpdate()
{
    std::optional<ResponseData> data;
    {
        const juce::ScopedLock lock (lock_);
        data = std::exchange (result_, std::nullopt);
    }
    if (data && onResult)
        onResult (*data);
}

} // namespace confine::ui
