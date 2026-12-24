// SPDX-License-Identifier: AGPL-3.0-only
// Computes the curve on its own thread (CONF-32). Only the latest request counts. The result is delivered
// on the message thread.
#pragma once

#include <functional>
#include <optional>

#include <juce_events/juce_events.h>

#include "ResponseModel.h"

namespace confine::ui
{

class ResponseWorker final : private juce::Thread, private juce::AsyncUpdater
{
public:
    using Render = std::function<ResponseData (const ResponseRequest&)>;
    explicit ResponseWorker (Render render = [] (const ResponseRequest& r) { return computeResponse (r); });
    ~ResponseWorker() override; // stops the thread; no callback afterwards

    std::function<void (const ResponseData&)> onResult; // set before the first request

    // Message thread. Returns at once.
    void request (const ResponseRequest&);

    // For tests, which have no message loop: waits for the thread to finish every request, then delivers on
    // the calling (message) thread what the loop would have delivered.
    bool waitUntilIdle (int timeoutMs);
    void deliverPending();

private:
    void run() override;
    void handleAsyncUpdate() override;

    const Render render_;
    juce::CriticalSection lock_;
    std::optional<ResponseRequest> pending_;
    std::optional<ResponseData> result_;
    juce::WaitableEvent idle_ { true }; // manual reset: set while nothing is left to compute
};

} // namespace confine::ui
