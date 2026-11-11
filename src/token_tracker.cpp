#include "token_tracker.hpp"

namespace AgentScheduler {

SlidingWindowTokenTracker::SlidingWindowTokenTracker(
    size_t capacity,
    double window_duration_sec,
    uint32_t max_tpm,
    uint32_t max_rpm
) : ring_capacity_(capacity > 0 ? capacity : 16384),
    window_duration_sec_(window_duration_sec > 0.0 ? window_duration_sec : 60.0),
    max_tpm_(max_tpm),
    max_rpm_(max_rpm),
    head_(0),
    tail_(0),
    current_tokens_(0),
    current_requests_(0) {
    buffer_ = std::make_unique<TokenTransaction[]>(ring_capacity_);
}

void SlidingWindowTokenTracker::evict_expired(double current_time_sec) noexcept {
    double cutoff = current_time_sec - window_duration_sec_;
    size_t h = head_;
    while (h < tail_ && buffer_[h % ring_capacity_].timestamp <= cutoff) {
        current_tokens_ -= buffer_[h % ring_capacity_].tokens;
        current_requests_ -= buffer_[h % ring_capacity_].requests;
        h++;
    }
    head_ = h;
}

bool SlidingWindowTokenTracker::try_acquire(double current_time_sec, uint32_t tokens, uint32_t requests) noexcept {
    evict_expired(current_time_sec);

    if (current_tokens_ + tokens <= max_tpm_ && current_requests_ + requests <= max_rpm_) {
        // Enqueue transaction
        size_t t = tail_;
        buffer_[t % ring_capacity_] = TokenTransaction{current_time_sec, tokens, requests};
        tail_ = t + 1;
        current_tokens_ += tokens;
        current_requests_ += requests;
        return true;
    }
    return false;
}

double SlidingWindowTokenTracker::compute_time_to_availability(
    double current_time_sec,
    uint32_t tokens,
    uint32_t requests
) noexcept {
    evict_expired(current_time_sec);

    if (tokens > max_tpm_ || requests > max_rpm_) {
        return -1.0; // Impossible to satisfy
    }

    if (current_tokens_ + tokens <= max_tpm_ && current_requests_ + requests <= max_rpm_) {
        return 0.0; // Ready immediately
    }

    uint32_t running_tokens = current_tokens_;
    uint32_t running_requests = current_requests_;
    size_t h = head_;

    while (h < tail_) {
        running_tokens -= buffer_[h % ring_capacity_].tokens;
        running_requests -= buffer_[h % ring_capacity_].requests;

        if (running_tokens + tokens <= max_tpm_ && running_requests + requests <= max_rpm_) {
            double expiration_time = buffer_[h % ring_capacity_].timestamp + window_duration_sec_;
            double delay = expiration_time - current_time_sec;
            return (delay > 0.0) ? delay : 0.0;
        }
        h++;
    }

    return window_duration_sec_;
}

uint32_t SlidingWindowTokenTracker::get_current_tokens(double current_time_sec) noexcept {
    evict_expired(current_time_sec);
    return current_tokens_;
}

uint32_t SlidingWindowTokenTracker::get_current_requests(double current_time_sec) noexcept {
    evict_expired(current_time_sec);
    return current_requests_;
}

void SlidingWindowTokenTracker::reset() noexcept {
    head_ = 0;
    tail_ = 0;
    current_tokens_ = 0;
    current_requests_ = 0;
}

} // namespace AgentScheduler

