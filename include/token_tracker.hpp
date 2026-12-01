#ifndef TOKEN_TRACKER_HPP
#define TOKEN_TRACKER_HPP

#include <cstdint>
#include <vector>
#include <memory>
#include <algorithm>

namespace AgentScheduler {

// Represents an individual token transaction in the sliding window
struct TokenTransaction {
    double timestamp = 0.0; // In seconds
    uint32_t tokens = 0;
    uint32_t requests = 1;
};

// Continuous sliding-window rate limit tracker using a circular ring buffer.
// Enforces max_tpm (Tokens Per Minute) and max_rpm (Requests Per Minute)
// over a continuous rolling window of window_duration_sec (default 60.0s).
class SlidingWindowTokenTracker {
public:
    explicit SlidingWindowTokenTracker(
        size_t capacity = 16384,
        double window_duration_sec = 60.0,
        uint32_t max_tpm = 30000,
        uint32_t max_rpm = 500
    );

    // Attempts to acquire tokens at the given timestamp.
    // Returns true if within limits and records the transaction; false otherwise.
    bool try_acquire(double current_time_sec, uint32_t tokens, uint32_t requests = 1) noexcept;

    // Computes the exact continuous wait delay until enough tokens/requests expire to admit the task.
    // Returns 0.0 if already available immediately.
    // Returns -1.0 if the requested amount exceeds the absolute maximum capacity.
    double compute_time_to_availability(double current_time_sec, uint32_t tokens, uint32_t requests = 1) noexcept;

    // Get current window utilization
    uint32_t get_current_tokens(double current_time_sec) noexcept;
    uint32_t get_current_requests(double current_time_sec) noexcept;

    uint32_t max_tpm() const noexcept { return max_tpm_; }
    uint32_t max_rpm() const noexcept { return max_rpm_; }
    double window_duration_sec() const noexcept { return window_duration_sec_; }
    size_t capacity() const noexcept { return ring_capacity_; }

    void reset() noexcept;

private:
    void evict_expired(double current_time_sec) noexcept;

    size_t ring_capacity_;
    double window_duration_sec_;
    uint32_t max_tpm_;
    uint32_t max_rpm_;

    std::unique_ptr<TokenTransaction[]> buffer_;
    size_t head_ = 0;
    size_t tail_ = 0;
    uint32_t current_tokens_ = 0;
    uint32_t current_requests_ = 0;
};

} // namespace AgentScheduler

#endif // TOKEN_TRACKER_HPP

