// SPDX-License-Identifier: MIT
// SENTRIX - Stress Test Simulator
// Comprehensive testing tool for real-world scenario simulation

#include <sentrix/sentrix.hpp>
#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <csignal>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <random>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <optional>
#include <variant>
#include <filesystem>
#include <numeric>
#include <algorithm>
#include <cmath>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    using socket_t = SOCKET;
    #define INVALID_SOCK INVALID_SOCKET
    #define CLOSE_SOCKET closesocket
    #define SOCK_ERROR SOCKET_ERROR
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <netinet/tcp.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <fcntl.h>
    using socket_t = int;
    #define INVALID_SOCK (-1)
    #define CLOSE_SOCKET close
    #define SOCK_ERROR (-1)
#endif

using namespace sentrix;
using namespace sentrix::logging;
using namespace sentrix::codec;

// ============================================================================
// Memory Tracking Utilities
// ============================================================================

#ifdef _WIN32
#include <psapi.h>
#pragma comment(lib, "psapi.lib")

struct MemoryInfo {
    size_t current_rss_kb = 0;      // Resident Set Size (physical memory)
    size_t peak_rss_kb = 0;         // Peak RSS
    size_t virtual_kb = 0;          // Virtual memory size

    static MemoryInfo current() {
        MemoryInfo info;
        PROCESS_MEMORY_COUNTERS_EX pmc;
        if (GetProcessMemoryInfo(GetCurrentProcess(),
                                  reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                                  sizeof(pmc))) {
            info.current_rss_kb = pmc.WorkingSetSize / 1024;
            info.peak_rss_kb = pmc.PeakWorkingSetSize / 1024;
            info.virtual_kb = pmc.PrivateUsage / 1024;
        }
        return info;
    }
};

#else
#include <sys/resource.h>
#include <fstream>

struct MemoryInfo {
    size_t current_rss_kb = 0;
    size_t peak_rss_kb = 0;
    size_t virtual_kb = 0;

    static MemoryInfo current() {
        MemoryInfo info;

        // Get peak RSS from rusage
        struct rusage usage;
        if (getrusage(RUSAGE_SELF, &usage) == 0) {
            info.peak_rss_kb = static_cast<size_t>(usage.ru_maxrss);
#ifdef __APPLE__
            info.peak_rss_kb /= 1024;  // macOS reports in bytes
#endif
        }

        // Get current RSS and virtual from /proc/self/statm (Linux)
        std::ifstream statm("/proc/self/statm");
        if (statm) {
            size_t virt_pages, rss_pages;
            statm >> virt_pages >> rss_pages;
            size_t page_size = static_cast<size_t>(sysconf(_SC_PAGESIZE));
            info.current_rss_kb = (rss_pages * page_size) / 1024;
            info.virtual_kb = (virt_pages * page_size) / 1024;
        }

        return info;
    }
};
#endif

// ============================================================================
// Performance Metrics Tracking
// ============================================================================

class LatencyTracker {
public:
    void record(double latency_us) {
        std::lock_guard<std::mutex> lock(mutex_);
        latencies_.push_back(latency_us);

        // Keep bounded to prevent memory explosion in long runs
        if (latencies_.size() > max_samples_) {
            // Compact: keep percentile-representative samples
            compact();
        }
    }

    struct Stats {
        size_t count = 0;
        double min_us = 0;
        double max_us = 0;
        double mean_us = 0;
        double median_us = 0;
        double p50_us = 0;
        double p90_us = 0;
        double p95_us = 0;
        double p99_us = 0;
        double stddev_us = 0;
    };

    Stats compute() const {
        std::lock_guard<std::mutex> lock(mutex_);
        Stats stats;
        if (latencies_.empty()) return stats;

        std::vector<double> sorted = latencies_;
        std::sort(sorted.begin(), sorted.end());

        stats.count = sorted.size();
        stats.min_us = sorted.front();
        stats.max_us = sorted.back();

        double sum = std::accumulate(sorted.begin(), sorted.end(), 0.0);
        stats.mean_us = sum / stats.count;

        stats.median_us = sorted[stats.count / 2];
        stats.p50_us = sorted[static_cast<size_t>(stats.count * 0.50)];
        stats.p90_us = sorted[static_cast<size_t>(stats.count * 0.90)];
        stats.p95_us = sorted[static_cast<size_t>(stats.count * 0.95)];
        stats.p99_us = sorted[std::min(static_cast<size_t>(stats.count * 0.99), stats.count - 1)];

        double sq_sum = 0;
        for (double v : sorted) {
            sq_sum += (v - stats.mean_us) * (v - stats.mean_us);
        }
        stats.stddev_us = std::sqrt(sq_sum / stats.count);

        return stats;
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        latencies_.clear();
    }

private:
    void compact() {
        // Keep every Nth sample to reduce memory while preserving distribution
        std::vector<double> compacted;
        compacted.reserve(max_samples_ / 2);
        for (size_t i = 0; i < latencies_.size(); i += 2) {
            compacted.push_back(latencies_[i]);
        }
        latencies_ = std::move(compacted);
    }

    mutable std::mutex mutex_;
    std::vector<double> latencies_;
    size_t max_samples_ = 1000000;  // 1M samples max
};

class PerformanceMetrics {
public:
    // Track callback processing latency (time spent in onMessage handler)
    void recordProcessingLatency(double latency_us) {
        processing_latency_.record(latency_us);
    }

    // Track end-to-end latency (from send timestamp to receive)
    void recordEndToEndLatency(double latency_us) {
        e2e_latency_.record(latency_us);
    }

    // Track message receive for throughput calculation
    void recordMessageReceived() {
        std::lock_guard<std::mutex> lock(throughput_mutex_);
        auto now = std::chrono::steady_clock::now();

        // Initialize timing on first message
        if (!first_message_time_.has_value()) {
            first_message_time_ = now;
            window_start_time_ = now;  // Start window timing from first message
        }
        last_message_time_ = now;
        messages_in_window_++;

        // Sample throughput every 100ms
        auto window_duration = std::chrono::duration<double>(now - window_start_time_).count();
        if (window_duration >= 0.1) {  // 100ms window
            double msgs_per_sec = messages_in_window_ / window_duration;
            throughput_samples_.push_back(msgs_per_sec);
            if (throughput_samples_.size() > 10000) {
                throughput_samples_.erase(throughput_samples_.begin());
            }
            messages_in_window_ = 0;
            window_start_time_ = now;
        }
    }

    // Get receive-only duration (first message to last message)
    double getReceiveDurationSeconds() const {
        std::lock_guard<std::mutex> lock(throughput_mutex_);
        if (!first_message_time_.has_value() || !last_message_time_.has_value()) {
            return 0.0;
        }
        return std::chrono::duration<double>(*last_message_time_ - *first_message_time_).count();
    }

    // Update memory snapshot
    void updateMemory() {
        auto mem = MemoryInfo::current();
        std::lock_guard<std::mutex> lock(memory_mutex_);
        current_memory_ = mem;
        if (mem.current_rss_kb > peak_rss_kb_) {
            peak_rss_kb_ = mem.current_rss_kb;
        }
        memory_samples_.push_back(mem.current_rss_kb);
        if (memory_samples_.size() > 1000) {
            memory_samples_.erase(memory_samples_.begin());
        }
    }

    void printReport(uint64_t total_received) const {
        std::cout << "\n============================================\n";
        std::cout << "  Performance Metrics\n";
        std::cout << "============================================\n";

        // Processing latency (time spent in callback)
        auto proc_stats = processing_latency_.compute();
        if (proc_stats.count > 0) {
            std::cout << "\n--- Callback Processing Latency ---\n";
            std::cout << std::fixed << std::setprecision(2);
            std::cout << "  Samples:  " << proc_stats.count << "\n";
            std::cout << "  Min:      " << proc_stats.min_us << " us\n";
            std::cout << "  Mean:     " << proc_stats.mean_us << " us\n";
            std::cout << "  Median:   " << proc_stats.median_us << " us\n";
            std::cout << "  P90:      " << proc_stats.p90_us << " us\n";
            std::cout << "  P95:      " << proc_stats.p95_us << " us\n";
            std::cout << "  P99:      " << proc_stats.p99_us << " us\n";
            std::cout << "  Max:      " << proc_stats.max_us << " us\n";
            std::cout << "  StdDev:   " << proc_stats.stddev_us << " us\n";
        }

        // End-to-end latency
        auto e2e_stats = e2e_latency_.compute();
        if (e2e_stats.count > 0) {
            std::cout << "\n--- End-to-End Latency ---\n";
            std::cout << std::fixed << std::setprecision(2);
            std::cout << "  Samples:  " << e2e_stats.count << "\n";
            std::cout << "  Min:      " << e2e_stats.min_us << " us\n";
            std::cout << "  Mean:     " << e2e_stats.mean_us << " us\n";
            std::cout << "  Median:   " << e2e_stats.median_us << " us\n";
            std::cout << "  P90:      " << e2e_stats.p90_us << " us\n";
            std::cout << "  P95:      " << e2e_stats.p95_us << " us\n";
            std::cout << "  P99:      " << e2e_stats.p99_us << " us\n";
            std::cout << "  Max:      " << e2e_stats.max_us << " us\n";
        }

        // Throughput
        {
            std::lock_guard<std::mutex> lock(throughput_mutex_);

            // Calculate actual receive throughput from first to last message
            double recv_duration = getReceiveDurationSeconds_locked();
            if (recv_duration > 0 && total_received > 1) {
                std::cout << "\n--- Receive Throughput ---\n";
                std::cout << std::fixed << std::setprecision(1);
                std::cout << "  Receive window:    " << recv_duration << " sec\n";
                std::cout << "  Overall:           " << (total_received / recv_duration) << " msg/sec\n";
            }

            if (!throughput_samples_.empty()) {
                double sum = std::accumulate(throughput_samples_.begin(),
                                              throughput_samples_.end(), 0.0);
                double avg = sum / throughput_samples_.size();
                double max_tp = *std::max_element(throughput_samples_.begin(),
                                                   throughput_samples_.end());
                double min_tp = *std::min_element(throughput_samples_.begin(),
                                                   throughput_samples_.end());

                std::cout << "  Window samples:    " << throughput_samples_.size() << "\n";
                std::cout << "  Avg (windowed):    " << avg << " msg/sec\n";
                std::cout << "  Peak (windowed):   " << max_tp << " msg/sec\n";
                std::cout << "  Min (windowed):    " << min_tp << " msg/sec\n";
            }
        }

        // Memory
        {
            std::lock_guard<std::mutex> lock(memory_mutex_);
            std::cout << "\n--- Memory Usage ---\n";
            std::cout << "  Current RSS:  " << current_memory_.current_rss_kb / 1024.0
                      << " MB\n";
            std::cout << "  Peak RSS:     " << peak_rss_kb_ / 1024.0 << " MB\n";
            std::cout << "  Virtual:      " << current_memory_.virtual_kb / 1024.0
                      << " MB\n";

            if (!memory_samples_.empty()) {
                double sum = std::accumulate(memory_samples_.begin(),
                                              memory_samples_.end(), 0.0);
                double avg = sum / memory_samples_.size();
                std::cout << "  Avg RSS:      " << avg / 1024.0 << " MB\n";
            }
        }
    }

    // Get current memory for periodic reporting
    MemoryInfo getCurrentMemory() const {
        std::lock_guard<std::mutex> lock(memory_mutex_);
        return current_memory_;
    }

    size_t getPeakRssKb() const {
        std::lock_guard<std::mutex> lock(memory_mutex_);
        return peak_rss_kb_;
    }

private:
    // Must hold throughput_mutex_ when calling
    double getReceiveDurationSeconds_locked() const {
        if (!first_message_time_.has_value() || !last_message_time_.has_value()) {
            return 0.0;
        }
        return std::chrono::duration<double>(*last_message_time_ - *first_message_time_).count();
    }

    LatencyTracker processing_latency_;
    LatencyTracker e2e_latency_;

    mutable std::mutex throughput_mutex_;
    std::vector<double> throughput_samples_;
    std::optional<std::chrono::steady_clock::time_point> first_message_time_;
    std::optional<std::chrono::steady_clock::time_point> last_message_time_;
    std::chrono::steady_clock::time_point window_start_time_ = std::chrono::steady_clock::now();
    uint64_t messages_in_window_ = 0;

    mutable std::mutex memory_mutex_;
    MemoryInfo current_memory_;
    size_t peak_rss_kb_ = 0;
    std::vector<size_t> memory_samples_;
};

// Global performance metrics instance
PerformanceMetrics g_perf_metrics;

// ============================================================================
// Global State
// ============================================================================

std::atomic<bool> g_running{true};
std::atomic<uint64_t> g_messages_sent{0};
std::atomic<uint64_t> g_messages_received{0};
std::atomic<uint64_t> g_errors_detected{0};
std::atomic<uint64_t> g_connection_drops{0};
std::atomic<uint64_t> g_encoding_failures{0};
std::atomic<uint64_t> g_integrity_failures{0};
std::atomic<uint64_t> g_integrity_passes{0};
std::atomic<uint64_t> g_roundtrip_passes{0};    // Round-trip encode/decode verification
std::atomic<uint64_t> g_roundtrip_failures{0};  // Round-trip encode/decode failures
std::atomic<uint64_t> g_messages_corrupted{0};  // Messages intentionally corrupted

void signalHandler(int) {
    g_running = false;
}

// ============================================================================
// Generated Message Metadata - For integrity verification
// ============================================================================

// Complexity level for message generation (forward declaration)
enum class MessageComplexity {
    Simple,      // Basic mandatory fields only
    Complex,     // Additional optional fields
    VeryComplex  // Many fields, edge cases
};

inline const char* complexityToString(MessageComplexity c) {
    switch (c) {
        case MessageComplexity::Simple: return "";
        case MessageComplexity::Complex: return "[COMPLEX]";
        case MessageComplexity::VeryComplex: return "[VERY_COMPLEX]";
        default: return "";
    }
}

struct GeneratedMessageInfo {
    uint64_t sequence_id;
    uint8_t category;
    uint64_t sac;
    uint64_t sic;
    std::optional<double> time_of_day;
    std::optional<uint64_t> mode3a;
    std::optional<double> flight_level;
    std::optional<uint64_t> icao_address;
    std::optional<std::string> callsign;
    std::optional<uint64_t> track_number;
    std::optional<double> latitude;
    std::optional<double> longitude;
    std::optional<double> rho;
    std::optional<double> theta;
    MessageComplexity complexity = MessageComplexity::Simple;
};

// Thread-safe verification queue with best-match finding.
// Supports out-of-order message processing (parallel threads).
// Uses multiple fields for matching to handle parallel processing ordering issues.
class MessageVerificationQueue {
public:
    // Set the maximum queue size (should be at least as large as total messages to send)
    void setMaxSize(size_t max_size) {
        std::lock_guard<std::mutex> lock(mutex_);
        max_size_ = max_size;
    }

    void push(GeneratedMessageInfo info) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (total_size_ >= max_size_) {  // Limit total queue size
            dropped_count_++;
            return;
        }
        entries_[info.category].push_back(std::move(info));
        total_size_++;
    }

    size_t droppedCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return dropped_count_;
    }

    // Find and remove the best matching expected message for the decoded fields.
    // Uses all available fields for matching, with scores to find best match.
    // This handles parallel processing where messages may be verified out of order.
    std::optional<GeneratedMessageInfo> findBestMatch(
        uint8_t cat,
        uint64_t sac, uint64_t sic,
        std::optional<uint64_t> mode3a,
        std::optional<double> flight_level) {

        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(cat);
        if (it == entries_.end() || it->second.empty()) {
            return std::nullopt;
        }

        // Find the entry with highest match score
        int best_score = -1;
        size_t best_idx = 0;
        const double FL_TOLERANCE = 0.01;

        for (size_t i = 0; i < it->second.size(); ++i) {
            const auto& e = it->second[i];
            int score = 0;

            // SAC/SIC match (high value since usually unique per source)
            if (e.sac == sac && e.sic == sic) score += 10;

            // Mode3A match (medium value)
            if (mode3a && e.mode3a && *mode3a == *e.mode3a) score += 5;

            // FL match (lower value due to precision issues)
            if (flight_level && e.flight_level &&
                std::abs(*flight_level - *e.flight_level) < FL_TOLERANCE) score += 3;

            if (score > best_score) {
                best_score = score;
                best_idx = i;
            }
        }

        // If no good match found, fall back to first entry (FIFO-like)
        auto result = std::move(it->second[best_idx]);
        it->second.erase(it->second.begin() + static_cast<ptrdiff_t>(best_idx));
        total_size_--;

        if (it->second.empty()) {
            entries_.erase(it);
        }
        return result;
    }

    // Simple FIFO pop (for backward compatibility)
    std::optional<GeneratedMessageInfo> tryPop(uint8_t cat) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(cat);
        if (it == entries_.end() || it->second.empty()) {
            return std::nullopt;
        }

        auto info = std::move(it->second.front());
        it->second.erase(it->second.begin());
        total_size_--;

        if (it->second.empty()) {
            entries_.erase(it);
        }
        return info;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return total_size_;
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<uint8_t, std::vector<GeneratedMessageInfo>> entries_;
    size_t total_size_ = 0;
    size_t max_size_ = 200000;  // Default large enough for most tests
    size_t dropped_count_ = 0;
};

MessageVerificationQueue g_verification_queue;

// ============================================================================
// Simulation Configuration
// ============================================================================

struct SimulationConfig {
    // Network settings
    std::string host = "127.0.0.1";
    uint16_t port = 18600;

    // Message generation
    uint32_t messages_per_second = 10;
    uint32_t total_messages = 0;  // 0 = unlimited
    uint64_t random_seed = 0;     // 0 = use random_device, non-zero = reproducible

    // Failure injection rates (0.0 - 1.0)
    double connection_drop_rate = 0.0;
    double truncated_message_rate = 0.0;
    double corrupt_data_rate = 0.0;
    double invalid_category_rate = 0.0;
    double invalid_length_rate = 0.0;

    // Category weights (relative frequency, must be >= 0)
    double cat007_weight = 0.25;
    double cat021_weight = 0.25;
    double cat048_weight = 0.25;
    double cat253_weight = 0.25;

    // Test modes
    bool happy_path_only = false;
    bool verbose = false;
    bool run_server = true;
    bool run_client = true;
    bool verify_integrity = true;  // Verify encode/decode integrity
    bool use_field_api = true;     // Use field-based encoding (MessageBuilder API)

    // Timing
    uint32_t reconnect_delay_ms = 1000;
    uint32_t connection_drop_duration_ms = 2000;

    // Custom spec file support
    std::string custom_spec_file;           // Path to custom spec file (empty = use built-in)
    spec::SpecFormat custom_spec_format = spec::SpecFormat::Auto;  // Format detection
    double custom_spec_weight = 0.0;        // Weight for custom spec messages (0 = disabled)
    bool use_all_spec_categories = false;   // Use all categories from spec file (not just first)
    std::vector<uint8_t> spec_categories;   // Specific categories to use from spec (empty = all)
};

// ============================================================================
// Utility Functions
// ============================================================================

std::string categoryName(uint8_t cat) {
    switch (cat) {
        case 7: return "CAT007 (Directed Interrogation)";
        case 21: return "CAT021 (ADS-B)";
        case 48: return "CAT048 (Monoradar)";
        case 253: return "CAT253 (Service)";
        default: return "CAT" + std::to_string(cat);
    }
}

std::string formatCategory(uint8_t cat) {
    std::ostringstream oss;
    oss << "CAT" << std::setw(3) << std::setfill('0') << static_cast<int>(cat);
    return oss.str();
}

// ============================================================================
// Message Generators - Creates comprehensive test messages for each category
// ============================================================================

class MessageGenerator {
public:
    // Complexity level for message generation
    enum class ComplexityLevel {
        Simple,      // Basic mandatory fields only
        Complex,     // Additional optional fields
        VeryComplex  // Compound items, repetitive items, edge cases
    };

    explicit MessageGenerator(uint64_t seed = 0)
        : rng_(seed != 0 ? seed : std::random_device{}()) {}

    // Generate a CAT048 message with comprehensive field coverage
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCat048Message(ComplexityLevel level = ComplexityLevel::Simple) {
        MessageBuilder builder(cat(48));
        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = 48;
        info.complexity = static_cast<MessageComplexity>(level);

        // Mandatory: Data Source Identifier (I010)
        info.sac = randomUint(1, 255);
        info.sic = randomUint(1, 255);
        builder.setField(di(10), "SAC", info.sac);
        builder.setField(di(10), "SIC", info.sic);

        // Time of Day (I140)
        info.time_of_day = randomDouble(0.0, 86400.0);
        builder.setField(di(140), "ToD", *info.time_of_day);

        // Target Report Descriptor (I020) - Extended field
        builder.setField(di(20), "TYP", randomUint(0, 5));
        builder.setField(di(20), "SIM", randomBool(0.1));
        builder.setField(di(20), "RDP", randomBool());
        builder.setField(di(20), "SPI", randomBool(0.1));
        builder.setField(di(20), "RAB", randomBool());

        // Measured Position (I040)
        info.rho = randomDouble(5.0, 200.0);
        info.theta = randomDouble(0.0, 360.0);
        builder.setField(di(40), "RHO", *info.rho);
        builder.setField(di(40), "THETA", *info.theta);

        // Mode-3/A Code (I070)
        info.mode3a = randomUint(0, 07777);
        builder.setField(di(70), "V", false);
        builder.setField(di(70), "G", false);
        builder.setField(di(70), "L", randomBool());
        builder.setField(di(70), "MODE3A", *info.mode3a);

        // Flight Level (I090) - Signed field (pre-quantize to 0.25 resolution)
        info.flight_level = std::round(randomDouble(-5.0, 450.0) / 0.25) * 0.25;
        builder.setField(di(90), "V", false);
        builder.setField(di(90), "G", false);
        builder.setField(di(90), "FL", *info.flight_level);

        // Aircraft Address (I220)
        info.icao_address = randomUint(0x000001, 0xFFFFFF);
        builder.setField(di(220), "ADDRESS", *info.icao_address);

        // Aircraft Identification (I240)
        info.callsign = randomCallsign();
        builder.setField(di(240), "IDENT", *info.callsign);

        // Track Number (I161)
        info.track_number = randomUint(1, 4095);
        builder.setField(di(161), "TRN", *info.track_number);

        if (level >= ComplexityLevel::Complex) {
            // Calculated Position (I042) - Signed Cartesian
            builder.setField(di(42), "X", randomDouble(-200.0, 200.0));
            builder.setField(di(42), "Y", randomDouble(-200.0, 200.0));

            // Track Velocity (I200)
            builder.setField(di(200), "GSP", randomDouble(0.0, 1.5));
            builder.setField(di(200), "HDG", randomDouble(0.0, 360.0));

            // Track Status (I170) - Extended field
            builder.setField(di(170), "CNF", randomBool());
            builder.setField(di(170), "RAD", randomUint(0, 2));
            builder.setField(di(170), "DOU", randomBool(0.1));
            builder.setField(di(170), "MAH", randomBool(0.2));
            builder.setField(di(170), "CDM", randomUint(0, 3));

            // Track Quality (I210) - 4 bytes
            builder.setField(di(210), "SIGX", randomUint(1, 127));
            builder.setField(di(210), "SIGY", randomUint(1, 127));
            builder.setField(di(210), "SIGV", randomUint(1, 127));
            builder.setField(di(210), "SIGH", randomUint(1, 127));

            // Communications/ACAS (I230)
            builder.setField(di(230), "COM", randomUint(1, 4));
            builder.setField(di(230), "STAT", randomUint(0, 4));
            builder.setField(di(230), "SI", randomBool());
            builder.setField(di(230), "MSSC", true);
            builder.setField(di(230), "ARC", true);
            builder.setField(di(230), "AIC", true);
            builder.setField(di(230), "B1A", randomBool());

            // Warning/Error Conditions (I030) - Extended
            builder.setField(di(30), "WE", randomUint(0, 127));

            // Mode-C Code and Confidence (I100)
            builder.setField(di(100), "V", false);
            builder.setField(di(100), "G", false);
            builder.setField(di(100), "MODEC", randomUint(0, 4095));
            builder.setField(di(100), "QC", randomUint(0, 4095));

            // Height from 3D Radar (I110) - Signed
            builder.setField(di(110), "3DH", randomDouble(-500.0, 60000.0));
        }

        if (level == ComplexityLevel::VeryComplex) {
            // ===== ADDITIONAL FIXED ITEMS =====

            // I080 - Mode-3/A Code Confidence Indicator
            builder.setField(di(80), "QA", randomUint(0, 4095));

            // Mode-1 Code (I055) - 1 byte
            builder.setField(di(55), "V", false);
            builder.setField(di(55), "G", false);
            builder.setField(di(55), "L", randomBool());
            builder.setField(di(55), "MODE1", randomUint(0, 31));

            // Mode-2 Code (I050) - 2 bytes
            builder.setField(di(50), "V", false);
            builder.setField(di(50), "G", false);
            builder.setField(di(50), "L", randomBool());
            builder.setField(di(50), "MODE2", randomUint(0, 07777));

            // Mode-1 Confidence (I065)
            builder.setField(di(65), "QA1", randomUint(0, 31));

            // Mode-2 Confidence (I060)
            builder.setField(di(60), "QA2", randomUint(0, 4095));

            // ACAS Resolution Advisory (I260) - 7 bytes raw
            std::vector<uint8_t> acas_ra(7);
            for (auto& b : acas_ra) b = static_cast<uint8_t>(randomUint(0, 255));
            builder.setField(di(260), "ACASRA", acas_ra);

            // ===== REPETITIVE ITEM TEST: Mode S MB Data (I250) =====
            // I250 is a repetitive item containing Mode S Comm-B data
            // Format: REP(1 byte) + [MBDATA(7 bytes) + BDS1(4 bits) + BDS2(4 bits)] * REP
            // Use the MessageBuilder API instead of raw_data construction
            {
                size_t rep_count = randomUint(1, 3);
                builder.setRepetitionCount(di(250), rep_count);

                for (size_t r = 0; r < rep_count; ++r) {
                    // MBDATA - 7 bytes (56 bits of Mode S Comm-B message)
                    std::vector<uint8_t> mbdata(7);
                    for (auto& b : mbdata) b = static_cast<uint8_t>(randomUint(0, 255));
                    builder.setRepetition(di(250), r, "MBDATA", mbdata);

                    // BDS1 and BDS2 (4 bits each)
                    builder.setRepetition(di(250), r, "BDS1", static_cast<uint64_t>(randomUint(0, 15)));
                    builder.setRepetition(di(250), r, "BDS2", static_cast<uint64_t>(randomUint(0, 15)));
                }
            }

            // ===== EDGE CASE VALUES =====
            // Use boundary values occasionally (10% chance per field)
            // Update info when changing tracked fields to ensure verification passes
            if (randomBool(0.1)) {
                // Max Mode-3/A
                info.mode3a = 07777;
                builder.setField(di(70), "MODE3A", static_cast<uint64_t>(*info.mode3a));
            }
            if (randomBool(0.1)) {
                // Max flight level (pre-quantize to 0.25)
                info.flight_level = std::round(1500.0 / 0.25) * 0.25;
                builder.setField(di(90), "FL", *info.flight_level);
            }
            if (randomBool(0.1)) {
                // Negative flight level (below sea level, pre-quantize)
                info.flight_level = std::round(-10.0 / 0.25) * 0.25;
                builder.setField(di(90), "FL", *info.flight_level);
            }
            if (randomBool(0.1)) {
                // Max range (RHO)
                info.rho = 255.996;
                builder.setField(di(40), "RHO", *info.rho);
            }
            if (randomBool(0.1)) {
                // Max track number
                info.track_number = 4095;
                builder.setField(di(161), "TRN", static_cast<uint64_t>(*info.track_number));
            }
            if (randomBool(0.1)) {
                // Full ICAO address space
                info.icao_address = 0xFFFFFF;
                builder.setField(di(220), "ADDRESS", static_cast<uint64_t>(*info.icao_address));
            }
        }

        return {encodeMessage(builder), info};
    }

    // Generate a CAT021 message (ADS-B) with comprehensive coverage
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCat021Message(ComplexityLevel level = ComplexityLevel::Simple) {
        MessageBuilder builder(cat(21));
        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = 21;
        info.complexity = static_cast<MessageComplexity>(level);

        // Mandatory: Data Source Identifier (I010)
        info.sac = randomUint(1, 255);
        info.sic = randomUint(1, 255);
        builder.setField(di(10), "SAC", info.sac);
        builder.setField(di(10), "SIC", info.sic);

        // Target Report Descriptor (I040) - Extended
        builder.setField(di(40), "ATP", randomUint(0, 3));
        builder.setField(di(40), "ARC", randomUint(0, 2));
        builder.setField(di(40), "RC", randomBool());
        builder.setField(di(40), "RAB", randomBool());

        // Track Number (I161)
        info.track_number = randomUint(1, 4095);
        builder.setField(di(161), "TN", *info.track_number);

        // Time of Applicability for Position (I071)
        info.time_of_day = randomDouble(0.0, 86400.0);
        builder.setField(di(71), "ToAP", *info.time_of_day);

        // Position in WGS-84 (I130) - Signed lat/lon
        info.latitude = randomDouble(-89.0, 89.0);
        info.longitude = randomDouble(-179.0, 179.0);
        builder.setField(di(130), "LAT", *info.latitude);
        builder.setField(di(130), "LON", *info.longitude);

        // Target Address (I080)
        info.icao_address = randomUint(0x000001, 0xFFFFFF);
        builder.setField(di(80), "TA", *info.icao_address);

        // Flight Level (I145) - Signed (pre-quantize to 0.25 resolution)
        info.flight_level = std::round(randomDouble(-5.0, 450.0) / 0.25) * 0.25;
        builder.setField(di(145), "FL", *info.flight_level);

        // Target Identification (I170)
        info.callsign = randomCallsign();
        builder.setField(di(170), "TID", *info.callsign);

        // Mode 3/A (I070)
        info.mode3a = randomUint(0, 07777);
        builder.setField(di(70), "MODE3A", *info.mode3a);

        if (level >= ComplexityLevel::Complex) {
            // High-Resolution Position (I131) - Signed, 32-bit
            builder.setField(di(131), "LAT", randomDouble(-89.0, 89.0));
            builder.setField(di(131), "LON", randomDouble(-179.0, 179.0));

            // Time fields
            builder.setField(di(72), "ToAV", randomDouble(0.0, 86400.0));
            builder.setField(di(73), "ToMRP", randomDouble(0.0, 86400.0));
            builder.setField(di(75), "ToMRV", randomDouble(0.0, 86400.0));
            builder.setField(di(77), "ToRT", randomDouble(0.0, 86400.0));

            // Geometric Height (I140) - Signed
            builder.setField(di(140), "GH", randomDouble(-1000.0, 50000.0));

            // Air Speed (I150)
            builder.setField(di(150), "IM", randomBool());
            builder.setField(di(150), "AS", randomUint(100, 500));

            // True Airspeed (I151)
            builder.setField(di(151), "RE", false);
            builder.setField(di(151), "TAS", randomUint(100, 550));

            // Magnetic Heading (I152)
            builder.setField(di(152), "MH", randomDouble(0.0, 360.0));

            // Barometric Vertical Rate (I155) - Signed
            builder.setField(di(155), "RE", false);
            builder.setField(di(155), "BVR", randomDouble(-4000.0, 4000.0));

            // Geometric Vertical Rate (I157) - Signed
            builder.setField(di(157), "RE", false);
            builder.setField(di(157), "GVR", randomDouble(-4000.0, 4000.0));

            // Ground Vector (I160)
            builder.setField(di(160), "RE", false);
            builder.setField(di(160), "GS", randomDouble(50.0, 550.0));
            builder.setField(di(160), "TA", randomDouble(0.0, 360.0));

            // Roll Angle (I230) - Signed
            builder.setField(di(230), "RA", randomDouble(-45.0, 45.0));

            // Selected Altitude (I146) - Signed
            builder.setField(di(146), "SAS", true);
            builder.setField(di(146), "Source", randomUint(0, 2));
            builder.setField(di(146), "Alt", randomDouble(1000.0, 45000.0));

            // Final State Selected Altitude (I148) - Signed
            builder.setField(di(148), "MV", randomBool());
            builder.setField(di(148), "AH", randomBool());
            builder.setField(di(148), "AM", randomBool());
            builder.setField(di(148), "Alt", randomDouble(1000.0, 45000.0));

            // Quality Indicators (I090) - Extended
            builder.setField(di(90), "NUCr_NACv", randomUint(0, 7));
            builder.setField(di(90), "NUCp_NIC", randomUint(0, 15));

            // MOPS Version (I210)
            builder.setField(di(210), "VNS", false);
            builder.setField(di(210), "VN", randomUint(0, 2));
            builder.setField(di(210), "LTT", randomUint(1, 3));

            // Emitter Category (I020)
            builder.setField(di(20), "ECAT", randomUint(1, 20));

            // Receiver ID (I400)
            builder.setField(di(400), "RID", randomUint(1, 16));

            // Track Angle Rate (I165) - Signed
            builder.setField(di(165), "TAR", randomDouble(-10.0, 10.0));
        }

        if (level == ComplexityLevel::VeryComplex) {
            // ===== ADDITIONAL FIXED ITEMS =====

            // I200 - Target Status (additional flags)
            builder.setField(di(200), "ICF", randomBool(0.1));
            builder.setField(di(200), "LNAV", randomBool(0.8));
            builder.setField(di(200), "ME", randomBool(0.01));
            builder.setField(di(200), "PS", randomUint(0, 7));
            builder.setField(di(200), "SS", randomUint(0, 3));

            // I271 - Surface Capabilities and Characteristics (Extended)
            builder.setField(di(271), "POA", randomBool(0.5));
            builder.setField(di(271), "CDTIS", randomBool(0.8));
            builder.setField(di(271), "B2LOW", randomBool(0.1));
            builder.setField(di(271), "RAS", randomBool(0.9));
            builder.setField(di(271), "IDENT", randomBool(0.05));

            // I132 - Message Amplitude (Signed)
            builder.setField(di(132), "MAM", static_cast<int64_t>(randomUint(0, 127)) - 64);

            // I015 - Service Identification
            builder.setField(di(15), "SID", randomUint(1, 255));

            // ACAS Resolution Advisory (I260) - 7 bytes raw
            std::vector<uint8_t> acas_ra(7);
            for (auto& b : acas_ra) b = static_cast<uint8_t>(randomUint(0, 255));
            builder.setField(di(260), "ACASRA", acas_ra);

            // High-precision time fields (I074, I076)
            builder.setField(di(74), "FSI", randomUint(0, 3));
            builder.setField(di(74), "ToMRP_HP", randomDouble(0.0, 1.0));
            builder.setField(di(76), "FSI", randomUint(0, 3));
            builder.setField(di(76), "ToMRV_HP", randomDouble(0.0, 1.0));

            // ===== EDGE CASE VALUES =====
            // Use boundary values occasionally (10% chance per field)
            // Update info when changing tracked fields to ensure verification passes
            if (randomBool(0.1)) {
                // Extreme latitude (near pole)
                info.latitude = 89.9999;
                builder.setField(di(130), "LAT", *info.latitude);
            }
            if (randomBool(0.1)) {
                // Date line crossing (near 180 degrees)
                info.longitude = 179.9999;
                builder.setField(di(130), "LON", *info.longitude);
            }
            if (randomBool(0.1)) {
                // Negative latitude (southern hemisphere)
                info.latitude = -89.9999;
                builder.setField(di(130), "LAT", *info.latitude);
            }
            if (randomBool(0.1)) {
                // Negative longitude (western hemisphere)
                info.longitude = -179.9999;
                builder.setField(di(130), "LON", *info.longitude);
            }
            if (randomBool(0.1)) {
                // Very high altitude (pre-quantize to 0.25)
                info.flight_level = std::round(600.0 / 0.25) * 0.25;
                builder.setField(di(145), "FL", *info.flight_level);
            }
            if (randomBool(0.1)) {
                // Negative geometric height (below sea level)
                builder.setField(di(140), "GH", -1000.0);
            }
            if (randomBool(0.1)) {
                // Maximum descent rate
                builder.setField(di(155), "BVR", -6000.0);
            }
            if (randomBool(0.1)) {
                // Maximum climb rate
                builder.setField(di(155), "BVR", 6000.0);
            }
            if (randomBool(0.1)) {
                // Maximum roll angle
                builder.setField(di(230), "RA", 60.0);
            }
            if (randomBool(0.1)) {
                // Negative roll angle (roll left)
                builder.setField(di(230), "RA", -60.0);
            }
            if (randomBool(0.1)) {
                // Max track number
                info.track_number = 4095;
                builder.setField(di(161), "TN", static_cast<uint64_t>(*info.track_number));
            }
            if (randomBool(0.1)) {
                // Full ICAO address space
                info.icao_address = 0xFFFFFF;
                builder.setField(di(80), "TA", static_cast<uint64_t>(*info.icao_address));
            }
        }

        return {encodeMessage(builder), info};
    }

    // Generate a CAT007 message (Directed Interrogation)
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCat007Message(ComplexityLevel level = ComplexityLevel::Simple) {
        MessageBuilder builder(cat(7));
        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = 7;
        info.complexity = static_cast<MessageComplexity>(level);

        // Data Source Identifier (I010)
        info.sac = randomUint(1, 255);
        info.sic = randomUint(1, 255);
        builder.setField(di(10), "SAC", info.sac);
        builder.setField(di(10), "SIC", info.sic);

        // Data Destination Identifier (I025)
        builder.setField(di(25), "SAC", randomUint(1, 255));
        builder.setField(di(25), "SIC", randomUint(1, 255));

        // Message Type (I410) - determines uplink/downlink
        uint64_t mt = (level >= ComplexityLevel::Complex) ? randomUint(5, 8) : randomUint(0, 4);  // Uplink for complex
        builder.setField(di(410), "MT", mt);

        // Time of Day (I140)
        info.time_of_day = randomDouble(0.0, 86400.0);
        builder.setField(di(140), "ToD", *info.time_of_day);

        // Request Number (I400)
        builder.setField(di(400), "PRI", randomBool(0.3));
        builder.setField(di(400), "RN", randomUint(1, 32767));

        // Target Report Type (I020) - Extended
        builder.setField(di(20), "TYP", randomUint(0, 5));
        builder.setField(di(20), "SIM", randomBool(0.1));
        builder.setField(di(20), "RDP", randomBool());
        builder.setField(di(20), "SPI", randomBool(0.1));
        builder.setField(di(20), "RAB", randomBool());

        // Measured Position (I040)
        info.rho = randomDouble(5.0, 200.0);
        info.theta = randomDouble(0.0, 360.0);
        builder.setField(di(40), "RHO", *info.rho);
        builder.setField(di(40), "THETA", *info.theta);

        // Mode-3/A Code (I070)
        info.mode3a = randomUint(0, 07777);
        builder.setField(di(70), "V", false);
        builder.setField(di(70), "G", false);
        builder.setField(di(70), "L", randomBool());
        builder.setField(di(70), "MODE3A", *info.mode3a);

        // Flight Level (I090) - Signed (pre-quantize to 0.25 resolution)
        info.flight_level = std::round(randomDouble(-5.0, 450.0) / 0.25) * 0.25;
        builder.setField(di(90), "V", false);
        builder.setField(di(90), "G", false);
        builder.setField(di(90), "FL", *info.flight_level);

        if (level >= ComplexityLevel::Complex) {
            // Aircraft Address (I220)
            info.icao_address = randomUint(0x000001, 0xFFFFFF);
            builder.setField(di(220), "ADDRESS", *info.icao_address);

            // Aircraft Identification (I240)
            info.callsign = randomCallsign();
            builder.setField(di(240), "IDENT", *info.callsign);

            // Track Number (I161)
            info.track_number = randomUint(1, 4095);
            builder.setField(di(161), "TRN", *info.track_number);

            // Calculated Position (I042) - Signed Cartesian
            builder.setField(di(42), "X", randomDouble(-200.0, 200.0));
            builder.setField(di(42), "Y", randomDouble(-200.0, 200.0));

            // Track Velocity (I200)
            builder.setField(di(200), "GSP", randomDouble(0.0, 0.4));
            builder.setField(di(200), "HDG", randomDouble(0.0, 360.0));

            // Track Status (I170) - Extended
            builder.setField(di(170), "CNF", randomBool());
            builder.setField(di(170), "RAD", randomUint(0, 2));
            builder.setField(di(170), "DOU", randomBool(0.1));
            builder.setField(di(170), "MAH", randomBool());
            builder.setField(di(170), "CDM", randomUint(0, 3));

            // Track Quality (I210) - 4 bytes
            builder.setField(di(210), "SIGX", randomUint(1, 127));
            builder.setField(di(210), "SIGY", randomUint(1, 127));
            builder.setField(di(210), "SIGV", randomUint(1, 127));
            builder.setField(di(210), "SIGH", randomUint(1, 127));

            // Communications/ACAS (I230)
            builder.setField(di(230), "COM", randomUint(1, 4));
            builder.setField(di(230), "STAT", randomUint(0, 4));
            builder.setField(di(230), "SI", randomBool());
            builder.setField(di(230), "MSSC", true);
            builder.setField(di(230), "ARC", true);
            builder.setField(di(230), "AIC", true);
            builder.setField(di(230), "B1A", randomBool());

            // Interrogation Window (I420) - for uplink messages (MT >= 5)
            if (mt >= 5) {
                builder.setField(di(420), "RS", randomDouble(0.0, 50.0));
                builder.setField(di(420), "RE", randomDouble(100.0, 256.0));
                builder.setField(di(420), "TS", randomDouble(0.0, 180.0));
                builder.setField(di(420), "TE", randomDouble(180.0, 360.0));
            }

            // Height from 3D Radar (I110) - Signed
            builder.setField(di(110), "3DH", randomDouble(-500.0, 60000.0));

            // Warning/Error Conditions (I030) - Extended
            builder.setField(di(30), "WE", randomUint(0, 63));
        }

        if (level == ComplexityLevel::VeryComplex) {
            // ===== EDGE CASE VALUES =====
            // Use boundary values occasionally (10% chance per field)
            // Update info when changing tracked fields to ensure verification passes
            if (randomBool(0.1)) {
                // Max range
                info.rho = 255.996;
                builder.setField(di(40), "RHO", *info.rho);
            }
            if (randomBool(0.1)) {
                // Max Mode-3/A
                info.mode3a = 07777;
                builder.setField(di(70), "MODE3A", static_cast<uint64_t>(*info.mode3a));
            }
            if (randomBool(0.1)) {
                // Very high altitude (pre-quantize to 0.25)
                info.flight_level = std::round(1260.0 / 0.25) * 0.25;
                builder.setField(di(90), "FL", *info.flight_level);
            }
            if (randomBool(0.1)) {
                // Negative flight level (pre-quantize to 0.25)
                info.flight_level = std::round(-12.0 / 0.25) * 0.25;
                builder.setField(di(90), "FL", *info.flight_level);
            }
            if (randomBool(0.1)) {
                // Max 3D height
                builder.setField(di(110), "3DH", 100000.0);
            }
        }

        return {encodeMessage(builder), info};
    }

    // Generate a CAT253 message (Service Messages)
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCat253Message(ComplexityLevel level = ComplexityLevel::Simple) {
        MessageBuilder builder(cat(253));
        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = 253;
        info.complexity = static_cast<MessageComplexity>(level);

        // Message Type (I000)
        uint64_t mt = (level >= ComplexityLevel::Complex) ? 3 : 1;  // ServiceStatistics for complex, ServiceStatus for simple
        builder.setField(di(0), "MT", mt);

        // Data Source Identifier (I010)
        info.sac = randomUint(1, 255);
        info.sic = randomUint(1, 255);
        builder.setField(di(10), "SAC", info.sac);
        builder.setField(di(10), "SIC", info.sic);

        // Service Identifier (I015)
        builder.setField(di(15), "SID", randomUint(1, 255));

        // Service Status (I020)
        builder.setField(di(20), "OP", randomBool(0.95));
        builder.setField(di(20), "DG", randomBool(0.05));
        builder.setField(di(20), "MN", randomBool(0.02));
        builder.setField(di(20), "STATUS", randomUint(0, 7));

        // Time Stamp (I030)
        auto now = std::chrono::system_clock::now();
        auto epoch = now.time_since_epoch();
        uint32_t ts = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::seconds>(epoch).count()
        );
        builder.setField(di(30), "TS", static_cast<uint64_t>(ts));

        // Sequence Number (I040)
        builder.setField(di(40), "SN", static_cast<uint64_t>(info.sequence_id % 65536));

        return {encodeMessage(builder), info};
    }

    // Set a custom codec loaded from a spec file
    bool setCustomCodec(std::shared_ptr<spec::GenericCodec> codec) {
        custom_codec_ = std::move(codec);
        return custom_codec_ != nullptr;
    }

    // Check if custom codec is available
    bool hasCustomCodec() const {
        return custom_codec_ != nullptr;
    }

    // Get custom codec category
    uint8_t customCategory() const {
        return custom_codec_ ? value(custom_codec_->category()) : 0;
    }

    // Generate a message using the custom codec spec
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCustomMessage() {
        if (!custom_codec_) {
            return {{}, {}};
        }

        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = value(custom_codec_->category());
        info.complexity = MessageComplexity::Simple;

        MessageBuilder builder(custom_codec_->category());

        // Get available items from the spec
        const auto& spec_doc = custom_codec_->spec();

        // Always try to set I010 (Data Source ID) if available
        if (spec_doc.hasItem(10)) {
            info.sac = randomUint(1, 255);
            info.sic = randomUint(1, 255);
            builder.setField(di(10), "SAC", info.sac);
            builder.setField(di(10), "SIC", info.sic);
        }

        // Try to set common optional items if present in the spec
        if (spec_doc.hasItem(20)) {
            // Time-like field - generate a time value
            info.time_of_day = randomDouble(0.0, 86400.0);
            builder.setField(di(20), "ToD", *info.time_of_day);
        }

        if (spec_doc.hasItem(30)) {
            // Position-like field
            info.latitude = randomDouble(-89.0, 89.0);
            info.longitude = randomDouble(-179.0, 179.0);
            builder.setField(di(30), "LAT", *info.latitude);
            builder.setField(di(30), "LON", *info.longitude);
        }

        if (spec_doc.hasItem(40)) {
            // Mode 3/A-like field
            info.mode3a = randomUint(0, 07777);
            builder.setField(di(40), "CODE", *info.mode3a);
        }

        if (spec_doc.hasItem(50)) {
            // Flight level-like field
            info.flight_level = std::round(randomDouble(-5.0, 450.0) / 0.25) * 0.25;
            builder.setField(di(50), "FL", *info.flight_level);
        }

        if (spec_doc.hasItem(60)) {
            // Aircraft address-like field
            info.icao_address = randomUint(0x000001, 0xFFFFFF);
            builder.setField(di(60), "ADDRESS", *info.icao_address);
        }

        return {encodeMessageWithCodec(builder, custom_codec_.get()), info};
    }

    // Add multiple spec codecs (for use_all_spec_categories mode)
    void addSpecCodec(std::shared_ptr<spec::GenericCodec> codec) {
        if (codec) {
            spec_codecs_.push_back(codec);
            spec_codec_categories_.push_back(value(codec->category()));
        }
    }

    // Check if we have spec codecs loaded
    bool hasSpecCodecs() const {
        return !spec_codecs_.empty();
    }

    // Get number of spec codecs
    size_t specCodecCount() const {
        return spec_codecs_.size();
    }

    // Get all spec codec categories
    const std::vector<uint8_t>& specCategories() const {
        return spec_codec_categories_;
    }

    // Find a spec codec by category number
    spec::GenericCodec* findSpecCodec(uint8_t category) {
        for (auto& codec : spec_codecs_) {
            if (value(codec->category()) == category) {
                return codec.get();
            }
        }
        return nullptr;
    }

    // Generate a message using a random spec codec
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateSpecMessage() {
        if (spec_codecs_.empty()) {
            return {{}, {}};
        }

        // Try multiple codecs in case some have problematic conditional UAPs
        size_t attempts = std::min(spec_codecs_.size(), static_cast<size_t>(5));
        for (size_t i = 0; i < attempts; ++i) {
            size_t idx = randomUint(0, spec_codecs_.size() - 1);
            auto& codec = spec_codecs_[idx];
            auto result = generateMessageForSpec(*codec);
            if (!result.first.empty()) {
                return result;
            }
        }
        return {{}, {}};
    }

    // Check if a spec has conditional UAPs that require special handling
    // Categories with ItemEquals conditions need UAP-aware message generation
    bool hasProblematicConditionalUaps(const spec::SpecDocument& spec_doc) const {
        for (const auto& cuap : spec_doc.conditional_uaps) {
            if (cuap.condition.type == spec::UapCondition::Type::ItemEquals) {
                // Check if different UAPs have different item structures
                // This is problematic because the simulator generates using default UAP
                // but the decoder might select a different UAP based on field values
                return true;
            }
            if (cuap.condition.type == spec::UapCondition::Type::ByteEquals) {
                // ByteEquals can also cause issues if the byte position overlaps with FSPEC
                // or item data that we're randomly generating
                return true;
            }
        }
        return false;
    }

    // Generate a message for a specific spec
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateMessageForSpec(spec::GenericCodec& codec) {
        // Special handling for CAT253 with conditional variations
        if (value(codec.category()) == 253) {
            return generateCat253ConditionalMessage(codec);
        }

        const auto& spec_doc = codec.spec();

        // Skip categories with problematic conditional UAPs
        // These need special handling like CAT253 to ensure generated messages
        // match the UAP structure used for encoding
        // For now, skip these categories entirely - they need UAP-aware generation
        if (hasProblematicConditionalUaps(spec_doc)) {
            // Return empty to indicate this category should be skipped
            // The caller will pick another category
            return {{}, {}};
        }

        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = value(codec.category());
        info.complexity = MessageComplexity::Simple;

        MessageBuilder builder(codec.category());

        // First pass: identify which items we can safely populate
        // We only populate items that have a known, valid structure
        std::vector<std::pair<uint16_t, const spec::DataItemSpec*>> items_to_populate;

        for (const auto& uap_entry : spec_doc.uap) {
            if (!uap_entry.item.has_value()) continue;
            if (uap_entry.is_spare) continue;

            uint16_t item_num = *uap_entry.item;
            const auto* item_spec = spec_doc.getItem(item_num);
            if (!item_spec) continue;

            // Skip special items (SP, RE)
            if (item_num >= 65533) continue;

            // Skip optional items randomly (only populate ~40% of optional items)
            if (!item_spec->mandatory && randomDouble(0.0, 1.0) > 0.4) {
                continue;
            }

            // Validate that the item can be properly generated
            const auto& var = item_spec->variation;
            bool can_generate = false;

            switch (var.type) {
                case spec::VariationType::Element: {
                    // Element items: use bit_size if available, else sum fields
                    // Also check that there are non-spare fields to generate
                    size_t total_bits = var.bit_size;
                    size_t non_spare_bits = 0;
                    if (total_bits == 0 || !var.fields.empty()) {
                        // Need to check fields for actual content
                        total_bits = 0;
                        for (const auto& f : var.fields) {
                            total_bits += f.bit_size;
                            if (!f.is_spare && !f.is_fx) {
                                non_spare_bits += f.bit_size;
                            }
                        }
                    }
                    // Can generate if: Element with bit_size and no fields, OR has non-spare fields
                    can_generate = (var.fields.empty() && var.bit_size > 0) ||
                                   (total_bits > 0 && non_spare_bits > 0);
                    break;
                }
                case spec::VariationType::Group: {
                    // Group items sum field bit sizes - must have non-spare content
                    size_t total_bits = 0;
                    size_t non_spare_bits = 0;
                    for (const auto& f : var.fields) {
                        total_bits += f.bit_size;
                        if (!f.is_spare && !f.is_fx) {
                            non_spare_bits += f.bit_size;
                        }
                    }
                    can_generate = (total_bits > 0 && non_spare_bits > 0);
                    break;
                }
                case spec::VariationType::Extended: {
                    // Extended items: check primary fields for non-spare content
                    size_t primary_bits = var.bit_size;
                    size_t non_spare_bits = 0;
                    if (primary_bits == 0 || !var.fields.empty()) {
                        primary_bits = 0;
                        for (const auto& f : var.fields) {
                            primary_bits += f.bit_size;
                            if (!f.is_spare && !f.is_fx) {
                                non_spare_bits += f.bit_size;
                            }
                        }
                    }
                    // Can generate if: bit_size with no fields, OR has non-spare fields
                    can_generate = (var.fields.empty() && var.bit_size > 0) ||
                                   (primary_bits > 0 && non_spare_bits > 0);
                    break;
                }
                case spec::VariationType::Repetitive: {
                    // Check if we can determine item size (either from spec or fields)
                    size_t item_bits = var.repetitive_item_size;
                    if (item_bits == 0 && var.repeated_item) {
                        for (const auto& f : var.repeated_item->fields) {
                            item_bits += f.bit_size;
                        }
                    }
                    can_generate = (var.repeated_item && item_bits > 0);
                    break;
                }
                case spec::VariationType::Compound:
                    can_generate = !var.subfields.empty();
                    break;
                case spec::VariationType::Explicit:
                    can_generate = true;  // Always can generate explicit
                    break;
            }

            if (can_generate) {
                items_to_populate.emplace_back(item_num, item_spec);
            }
        }

        // Second pass: populate validated items
        for (const auto& [item_num, item_spec] : items_to_populate) {
            populateItemFromSpec(builder, di(item_num), *item_spec, info);
        }

        return {encodeMessageWithCodec(builder, &codec), info};
    }

    // Generate a simple message for categories with complex specs
    // Only populates mandatory Element/Group items to ensure valid encoding
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateSimpleSpecMessage(spec::GenericCodec& codec) {
        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = value(codec.category());
        info.complexity = MessageComplexity::Simple;

        MessageBuilder builder(codec.category());
        const auto& spec_doc = codec.spec();

        // Only populate mandatory Element/Group items with simple structures
        for (const auto& uap_entry : spec_doc.uap) {
            if (!uap_entry.item.has_value()) continue;
            if (uap_entry.is_spare) continue;

            uint16_t item_num = *uap_entry.item;
            if (item_num >= 65533) continue;  // Skip SP/RE

            const auto* item_spec = spec_doc.getItem(item_num);
            if (!item_spec) continue;

            // Only populate mandatory items
            if (!item_spec->mandatory) continue;

            const auto& var = item_spec->variation;

            // Only handle simple Element/Group with non-zero size
            if (var.type != spec::VariationType::Element &&
                var.type != spec::VariationType::Group) {
                continue;
            }

            size_t total_bits = 0;
            for (const auto& f : var.fields) total_bits += f.bit_size;
            if (total_bits == 0) continue;

            populateElementOrGroup(builder, di(item_num), var, info);
        }

        return {encodeMessageWithCodec(builder, &codec), info};
    }

    // Generate a CAT253 message with conditional variations
    // This demonstrates how conditional item structures change based on control fields
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateCat253ConditionalMessage(
        spec::GenericCodec& codec) {

        GeneratedMessageInfo info{};
        info.sequence_id = ++sequence_counter_;
        info.category = 253;

        const auto& spec_doc = codec.spec();

        // Randomly select MsgType (0-3) which controls I100 structure
        uint64_t msg_type = randomUint(0, 3);

        // Randomly select Flags (0-7) which controls I200 structure
        // Values: 0=default, 1=ExtData, 2=AltData, 3-5=Combined, 6-7=default
        uint64_t flags = randomUint(0, 7);

        // Determine complexity based on selections
        if (msg_type == 3 || (flags >= 3 && flags <= 5)) {
            info.complexity = MessageComplexity::VeryComplex;
        } else if (msg_type >= 1 || flags >= 1) {
            info.complexity = MessageComplexity::Complex;
        } else {
            info.complexity = MessageComplexity::Simple;
        }

        // Build raw message directly for precise control over conditional structures
        std::vector<uint8_t> message;

        // Calculate FSPEC: I010(FRN1), I020(FRN2), I030(FRN3), I040(FRN4), I100(FRN5), I110(FRN6), I200(FRN8), I210(FRN9)
        // FSPEC byte 1: bits 7-0 = FRN1-FRN7,FX
        // FSPEC byte 2: bits 7-0 = FRN8-FRN14,FX
        uint8_t fspec1 = 0;
        uint8_t fspec2 = 0;

        // Always include I010 (FRN1, bit 7) and I020 (FRN2, bit 6)
        fspec1 |= 0xC0;  // bits 7,6 set

        // Include I030 (FRN3, bit 5) - Service ID
        fspec1 |= 0x20;

        // Randomly include I040 (FRN4, bit 4) - Timestamp
        bool include_i040 = randomBool(0.7);
        if (include_i040) fspec1 |= 0x10;

        // Always include I100 (FRN5, bit 3) - Conditional payload
        fspec1 |= 0x08;

        // Randomly include I110 (FRN6, bit 2) - Sequence number
        bool include_i110 = randomBool(0.5);
        if (include_i110) fspec1 |= 0x04;

        // Need second FSPEC byte for I200/I210
        bool include_i200 = randomBool(0.6);
        bool include_i210 = randomBool(0.4);

        bool need_fspec2 = include_i200 || include_i210;
        if (need_fspec2) {
            fspec1 |= 0x01;  // Set FX bit
            if (include_i200) fspec2 |= 0x80;  // FRN8, bit 7
            if (include_i210) fspec2 |= 0x40;  // FRN9, bit 6
        }

        // Write FSPEC
        message.push_back(fspec1);
        if (need_fspec2) {
            message.push_back(fspec2);
        }

        // I010: SAC/SIC (2 bytes)
        info.sac = randomUint(1, 255);
        info.sic = randomUint(1, 255);
        message.push_back(static_cast<uint8_t>(info.sac));
        message.push_back(static_cast<uint8_t>(info.sic));

        // I020: MsgType (4 bits) + Flags (4 bits) = 1 byte
        uint8_t i020_byte = static_cast<uint8_t>((msg_type << 4) | (flags & 0x0F));
        message.push_back(i020_byte);

        // I030: Service ID (1 byte)
        message.push_back(static_cast<uint8_t>(randomUint(1, 255)));

        // I040: Timestamp (3 bytes) - if included
        if (include_i040) {
            auto now = std::chrono::system_clock::now();
            auto midnight = std::chrono::floor<std::chrono::days>(now);
            auto since_midnight = now - midnight;
            uint32_t tod_raw = static_cast<uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(since_midnight).count() / 7.8125
            );
            tod_raw &= 0xFFFFFF;  // 24 bits
            message.push_back(static_cast<uint8_t>(tod_raw >> 16));
            message.push_back(static_cast<uint8_t>(tod_raw >> 8));
            message.push_back(static_cast<uint8_t>(tod_raw));
        }

        // I100: Conditional payload based on MsgType
        switch (msg_type) {
            case 0:  // Simple Status - 2 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // Status
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // Spare
                break;
            case 1:  // Extended Status - 4 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ExtStatus high
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ExtStatus low
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ExtCode high
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ExtCode low
                break;
            case 2:  // Alert Message - 6 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 3)));     // AlertLevel (0-3)
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // AlertCode high
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // AlertCode low
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // AlertData byte 1
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // AlertData byte 2
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // AlertData byte 3
                break;
            case 3:  // Detailed Report - 8 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ReportType
                for (int i = 0; i < 7; ++i) {
                    message.push_back(static_cast<uint8_t>(randomUint(0, 255)));  // ReportData (7 bytes)
                }
                break;
        }

        // I110: Sequence Number (2 bytes) - if included
        if (include_i110) {
            uint16_t seq = static_cast<uint16_t>(info.sequence_id % 65536);
            message.push_back(static_cast<uint8_t>(seq >> 8));
            message.push_back(static_cast<uint8_t>(seq));
        }

        // I200: Conditional extended data based on Flags - if included
        if (include_i200) {
            if (flags == 1) {
                // ExtData format - 4 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
            } else if (flags == 2) {
                // AltData format - 4 bytes
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
            } else if (flags >= 3 && flags <= 5) {
                // Combined format - 6 bytes
                for (int i = 0; i < 6; ++i) {
                    message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
                }
            } else {
                // Default format - 1 byte
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
            }
        }

        // I210: Optional Metadata (4 bytes) - if included
        if (include_i210) {
            for (int i = 0; i < 4; ++i) {
                message.push_back(static_cast<uint8_t>(randomUint(0, 255)));
            }
        }

        // Wrap in ASTERIX data block format
        std::vector<uint8_t> block;
        block.push_back(253);  // Category
        uint16_t length = static_cast<uint16_t>(3 + message.size());  // Cat + Len(2) + data
        block.push_back(static_cast<uint8_t>(length >> 8));
        block.push_back(static_cast<uint8_t>(length));
        block.insert(block.end(), message.begin(), message.end());

        // === ROUND-TRIP VERIFICATION ===
        // Verify our hand-crafted bytes can be decoded and re-encoded correctly
        // This tests the GenericCodec's decoder AND encoder for conditional variations
        auto ast_block_opt = framing::DataBlock::fromBytes(block);
        if (!ast_block_opt) {
            g_encoding_failures++;
            std::cout << "[CAT253 COND] Failed to create DataBlock from raw bytes\n";
            return {std::move(block), info};
        }
        auto ast_block = std::move(*ast_block_opt);

        auto decode_result = codec.decodeBlock(ast_block);
        if (!decode_result) {
            g_encoding_failures++;
            std::cout << "[CAT253 COND] Decode verification failed: " << decode_result.error().message() << "\n";
            return {ast_block.takeData(), info};
        }

        // Re-encode the decoded message using GenericCodec's encoder
        if (!decode_result->empty()) {
            auto encode_result = codec.encodeBlock(std::span(decode_result->data(), decode_result->size()));
            if (!encode_result) {
                g_encoding_failures++;
                std::cout << "[CAT253 COND] Re-encode verification failed: " << encode_result.error().message() << "\n";
                return {ast_block.takeData(), info};
            }

            // Compare original vs re-encoded (should match for correct round-trip)
            auto original_data = ast_block.data();
            auto reencoded_data = encode_result->data();
            if (original_data.size() != reencoded_data.size() ||
                !std::equal(original_data.begin(), original_data.end(), reencoded_data.begin())) {
                g_roundtrip_failures++;
                std::cout << "[CAT253 COND] Round-trip mismatch! Original size=" << original_data.size()
                          << ", re-encoded size=" << reencoded_data.size() << "\n";
            } else {
                g_roundtrip_passes++;
            }

            // Return the re-encoded data (proves encoder works)
            return {encode_result->takeData(), info};
        }

        return {ast_block.takeData(), info};
    }

    // Generate a message of random category
    std::pair<std::vector<uint8_t>, GeneratedMessageInfo> generateRandomMessage(
        const SimulationConfig& config) {

        // If using all spec categories mode, only generate from spec codecs
        if (config.use_all_spec_categories && hasSpecCodecs()) {
            return generateSpecMessage();
        }

        double total = config.cat007_weight + config.cat021_weight +
                       config.cat048_weight + config.cat253_weight + config.custom_spec_weight;
        double r = randomDouble(0.0, total);

        // 30% simple, 40% complex, 30% very complex
        ComplexityLevel level = ComplexityLevel::Simple;
        double complexity_roll = randomDouble(0.0, 1.0);
        if (complexity_roll < 0.30) {
            level = ComplexityLevel::Simple;
        } else if (complexity_roll < 0.70) {
            level = ComplexityLevel::Complex;
        } else {
            level = ComplexityLevel::VeryComplex;
        }

        double cumulative = 0.0;

        // Check custom spec first if enabled
        if (config.custom_spec_weight > 0 && hasCustomCodec()) {
            cumulative += config.custom_spec_weight;
            if (r < cumulative) {
                return generateCustomMessage();
            }
        }

        cumulative += config.cat007_weight;
        if (r < cumulative) {
            return generateCat007Message(level);
        }

        cumulative += config.cat021_weight;
        if (r < cumulative) {
            // Use spec-based generation if available (handles Extended items properly)
            if (auto* codec = findSpecCodec(21)) {
                return generateMessageForSpec(*codec);
            }
            return generateCat021Message(level);
        }

        cumulative += config.cat048_weight;
        if (r < cumulative) {
            // Use spec-based generation if available (handles Extended items properly)
            if (auto* codec = findSpecCodec(48)) {
                return generateMessageForSpec(*codec);
            }
            return generateCat048Message(level);
        }

        return generateCat253Message(level);
    }

private:
    std::vector<uint8_t> encodeMessage(MessageBuilder& builder) {
        auto result = builder.build();
        if (!result) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] Build failed: " << result.error().message() << "\n";
            return {};
        }

        auto& registry = CategoryRegistry::instance();
        auto* codec = registry.getCodec(result->category());
        if (!codec) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] No codec for category " << static_cast<int>(value(result->category())) << "\n";
            return {};
        }

        auto encoded = codec->encodeBlock(std::span(&*result, 1));
        if (!encoded) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] Encode failed for CAT" << static_cast<int>(value(result->category()))
                      << ": " << encoded.error().message() << "\n";
            return {};
        }

        return encoded->takeData();
    }

    std::vector<uint8_t> encodeMessageWithCodec(MessageBuilder& builder, spec::GenericCodec* codec) {
        auto result = builder.build();
        if (!result) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] Build failed: " << result.error().message() << "\n";
            return {};
        }

        if (!codec) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] No custom codec available\n";
            return {};
        }

        auto encoded = codec->encodeBlock(std::span(&*result, 1));
        if (!encoded) {
            g_encoding_failures++;
            std::cout << "[ENCODE ERROR] Encode failed for custom CAT"
                      << static_cast<int>(value(result->category()))
                      << ": " << encoded.error().message() << "\n";
            return {};
        }

        // Validate encoded message by decoding it with the REGISTRY's codec
        // (simulates what the client will do)
        auto& registry = CategoryRegistry::instance();
        auto* registry_codec = registry.getCodec(result->category());
        if (registry_codec) {
            auto decoded = registry_codec->decodeBlock(*encoded);
            if (!decoded) {
                g_encoding_failures++;
                std::cout << "[ENCODE ERROR] Self-validation failed for CAT"
                          << static_cast<int>(value(result->category()))
                          << ": " << decoded.error().message() << "\n";
                return {};
            }
        }

        return encoded->takeData();
    }

    // Write a field value to a byte buffer at the given bit offset (MSB first / big-endian)
    void writeFieldToBuffer(std::vector<uint8_t>& buffer, size_t bit_offset,
                            uint16_t bit_size, uint64_t value) {
        if (bit_size == 0 || bit_offset + bit_size > buffer.size() * 8) return;

        // Write bits MSB first (big-endian bit ordering within bytes)
        for (uint16_t i = 0; i < bit_size; ++i) {
            size_t abs_bit = bit_offset + i;
            size_t byte_idx = abs_bit / 8;
            size_t bit_in_byte = 7 - (abs_bit % 8);  // MSB first within byte

            // Extract bit from value (MSB first)
            bool bit = (value >> (bit_size - 1 - i)) & 1;

            if (bit) {
                buffer[byte_idx] |= static_cast<uint8_t>(1 << bit_in_byte);
            }
        }
    }

    // Populate an item based on its spec definition
    void populateItemFromSpec(MessageBuilder& builder, DataItemNumber item_num,
                              const spec::DataItemSpec& item_spec,
                              GeneratedMessageInfo& info) {
        // Skip special items (SP=65534, RE=65533) - these require special handling
        uint16_t item_val = value(item_num);
        if (item_val >= 65533) {
            return;  // Skip SP and RE items
        }

        const auto& var = item_spec.variation;

        // Handle different variation types
        switch (var.type) {
            case spec::VariationType::Element:
            case spec::VariationType::Group:
                // Use setField API for Element/Group items
                populateElementOrGroup(builder, item_num, var, info);
                break;

            case spec::VariationType::Extended:
                // Extended items use setField API for fields
                populateExtendedItem(builder, item_num, var, info);
                break;

            case spec::VariationType::Repetitive:
                // Use MessageBuilder API for repetitive items
                // Skip items without valid repetitive structure
                if (!var.repeated_item) {
                    break;  // Skip invalid repetitive items
                }
                {
                    // Generate 1-3 repetitions
                    size_t rep_count = randomUint(1, 3);
                    builder.setRepetitionCount(item_num, rep_count);

                    // Generate each repetition using the field API
                    for (size_t rep = 0; rep < rep_count; ++rep) {
                        for (const auto& field : var.repeated_item->fields) {
                            if (field.is_spare || field.is_fx) {
                                continue;
                            }

                            if (field.bit_size > 0 && field.bit_size <= 64) {
                                uint64_t max_val = (field.bit_size == 64)
                                    ? UINT64_MAX
                                    : ((1ULL << field.bit_size) - 1);
                                uint64_t field_val = randomUint(0, max_val);
                                builder.setRepetition(item_num, rep, field.name, field_val);

                                // Track common field values for verification
                                if (rep == 0) {
                                    trackFieldValue(field.name, static_cast<double>(field_val), info);
                                }
                            }
                        }
                    }
                }
                break;

            case spec::VariationType::Compound:
                // Compound items use setSubfield API for sub-item fields
                populateCompoundItem(builder, item_num, var, info);
                break;

            case spec::VariationType::Explicit:
                // Explicit items have a length prefix followed by data
                populateExplicitItem(builder, item_num, var, info);
                break;
        }
    }

    // Populate a single field based on its content type
    void populateField(MessageBuilder& builder, DataItemNumber item_num,
                       const spec::FieldSpec& field, GeneratedMessageInfo& info) {
        if (field.name.empty()) return;

        const auto& content = field.content;

        // Generate value based on content type
        switch (content.type) {
            case spec::ContentType::Unsigned:
            case spec::ContentType::Raw: {
                uint64_t max_val = (1ULL << std::min<uint16_t>(field.bit_size, 63)) - 1;
                uint64_t val = randomUint(0, max_val);
                builder.setField(item_num, field.name, val);

                // Track common field names for verification
                trackFieldValue(field.name, val, info);
                break;
            }

            case spec::ContentType::Signed: {
                int64_t max_val = (1LL << (std::min<uint16_t>(field.bit_size, 63) - 1)) - 1;
                int64_t min_val = -(1LL << (std::min<uint16_t>(field.bit_size, 63) - 1));
                // Use proper signed distribution - randomUint with casts doesn't work for negatives
                std::uniform_int_distribution<int64_t> dist(min_val, max_val);
                int64_t val = dist(rng_);
                builder.setField(item_num, field.name, val);
                break;
            }

            case spec::ContentType::Quantity: {
                double min_val = content.min_value.value_or(-1000.0);
                double max_val = content.max_value.value_or(1000.0);
                double val = randomDouble(min_val, max_val);

                // Quantize to LSB resolution
                if (content.lsb != 0.0 && content.lsb != 1.0) {
                    val = std::round(val / content.lsb) * content.lsb;
                }

                builder.setField(item_num, field.name, val);
                trackFieldValue(field.name, val, info);
                break;
            }

            case spec::ContentType::Table: {
                if (!content.table_values.empty()) {
                    size_t idx = randomUint(0, content.table_values.size() - 1);
                    int64_t val = content.table_values[idx].first;
                    builder.setField(item_num, field.name, static_cast<uint64_t>(val));
                }
                break;
            }

            case spec::ContentType::String:
            case spec::ContentType::StringICAO: {
                std::string val = randomCallsign();
                builder.setField(item_num, field.name, val);
                trackFieldValue(field.name, val, info);
                break;
            }

            case spec::ContentType::StringOctal: {
                // Generate octal string (Mode 3/A code format)
                uint64_t code = randomUint(0, 07777);
                builder.setField(item_num, field.name, code);
                trackFieldValue(field.name, code, info);
                break;
            }

            default:
                // For other types, generate raw uint value
                if (field.bit_size > 0) {
                    uint64_t max_val = (1ULL << std::min<uint16_t>(field.bit_size, 63)) - 1;
                    builder.setField(item_num, field.name, randomUint(0, max_val));
                }
                break;
        }
    }

    // Track field values for integrity verification
    void trackFieldValue(const std::string& name, uint64_t val, GeneratedMessageInfo& info) {
        // Map common ASTERIX field names to our verification structure
        if (name == "SAC") info.sac = val;
        else if (name == "SIC") info.sic = val;
        else if (name == "MODE3A" || name == "Mode3A" || name == "CODE") info.mode3a = val;
        else if (name == "ADDRESS" || name == "ADDR" || name == "AA") info.icao_address = val;
        else if (name == "TN" || name == "TRACK" || name == "TrackNumber") info.track_number = val;
    }

    // Populate an Element or Group item using the field API
    void populateElementOrGroup(MessageBuilder& builder, DataItemNumber item_num,
                                 const spec::ItemVariation& var, GeneratedMessageInfo& info) {
        // If no fields defined, skip this item
        if (var.fields.empty()) {
            return;
        }

        // Populate each field using the helper
        for (const auto& field : var.fields) {
            populateSingleField(builder, item_num, field, info);
        }
    }

    // Helper to populate a single field with proper handling for Quantity types
    void populateSingleField(MessageBuilder& builder, DataItemNumber item_num,
                              const spec::FieldSpec& field, GeneratedMessageInfo& info) {
        if (field.is_spare || field.is_fx) return;
        if (field.bit_size == 0 || field.bit_size > 64) return;

        // For Quantity fields, generate engineering values
        if (field.content.type == spec::ContentType::Quantity) {
            double lsb = field.content.lsb != 0.0 ? field.content.lsb : 1.0;
            double max_eng, min_eng;
            if (field.content.is_signed) {
                int64_t max_raw = (1LL << (field.bit_size - 1)) - 1;
                int64_t min_raw = -(1LL << (field.bit_size - 1));
                max_eng = max_raw * lsb;
                min_eng = min_raw * lsb;
            } else {
                uint64_t max_raw = (field.bit_size == 64) ? UINT64_MAX : ((1ULL << field.bit_size) - 1);
                max_eng = max_raw * lsb;
                min_eng = 0.0;
            }
            if (field.content.min_value) min_eng = std::max(min_eng, *field.content.min_value);
            if (field.content.max_value) max_eng = std::min(max_eng, *field.content.max_value);

            double eng_val = randomDouble(min_eng, max_eng);
            eng_val = std::round(eng_val / lsb) * lsb;
            builder.setField(item_num, field.name, eng_val);
            trackFieldValue(field.name, eng_val, info);
        }
        // For non-Quantity fields, generate raw bit values
        else {
            uint64_t max_val = (field.bit_size == 64)
                ? UINT64_MAX
                : ((1ULL << field.bit_size) - 1);
            uint64_t field_val = randomUint(0, max_val);
            builder.setField(item_num, field.name, field_val);
            if (!field.name.empty()) {
                trackFieldValue(field.name, static_cast<double>(field_val), info);
            }
        }
    }

    // Populate an Extended item using the field API
    // The encoder handles FX bits automatically based on which fields are populated
    void populateExtendedItem(MessageBuilder& builder, DataItemNumber item_num,
                               const spec::ItemVariation& var, GeneratedMessageInfo& info) {
        // If no fields defined, skip this item
        if (var.fields.empty()) {
            return;
        }

        // Populate primary fields (skip FX and spare fields)
        for (const auto& field : var.fields) {
            populateSingleField(builder, item_num, field, info);
        }

        // Decide how many extension octets to include (0-2 for simplicity)
        size_t num_extensions = 0;
        if (!var.extensions.empty()) {
            num_extensions = randomUint(0, std::min(size_t(2), var.extensions.size()));
        }

        // Populate extension fields
        for (size_t ext_idx = 0; ext_idx < num_extensions; ++ext_idx) {
            if (ext_idx >= var.extensions.size()) break;
            const auto& ext_group = var.extensions[ext_idx];

            for (const auto& field : ext_group) {
                populateSingleField(builder, item_num, field, info);
            }
        }
    }

    // Populate an Explicit item using the value API
    void populateExplicitItem(MessageBuilder& builder, DataItemNumber item_num,
                               const spec::ItemVariation& /*var*/, GeneratedMessageInfo& /*info*/) {
        // Explicit items have format: [length:8bits] + [data:length bytes]
        // The encoder adds the length byte automatically from the value's size
        // Generate random payload of 1-16 bytes
        size_t payload_len = randomUint(1, 16);

        std::vector<uint8_t> payload_data;
        payload_data.reserve(payload_len);

        // Generate random payload
        for (size_t i = 0; i < payload_len; ++i) {
            payload_data.push_back(static_cast<uint8_t>(randomUint(0, 255)));
        }

        // Add item with value (encoder will add length prefix)
        codec::ParsedDataItem exp_item;
        exp_item.number = item_num;
        exp_item.value = FieldValue(std::move(payload_data));
        builder.addItem(std::move(exp_item));
    }

    // Populate a compound item using the setSubfield API
    // This tests the API-based encoding for compound items
    void populateCompoundItem(MessageBuilder& builder, DataItemNumber item_num,
                               const spec::ItemVariation& var, GeneratedMessageInfo& /*info*/) {
        if (var.subfields.empty()) return;

        // Determine how many subfields to include (at least 1, up to all)
        size_t max_subfields = var.subfields.size();
        size_t num_to_include = randomUint(1, std::min(max_subfields, size_t(4)));

        // Build a set of subfield indices to include
        // Focus on Element/Group subfields as they're well-supported by the API
        std::vector<size_t> subfield_indices;
        for (size_t i = 0; i < max_subfields && subfield_indices.size() < num_to_include; ++i) {
            if (!var.subfields[i].variation) continue;

            // Only include Element/Group subfields for API-based encoding
            // Complex subfield types (Extended, Repetitive, Compound) are harder to populate via API
            auto sf_type = var.subfields[i].variation->type;
            if (sf_type == spec::VariationType::Element || sf_type == spec::VariationType::Group) {
                if (randomBool(0.6) || subfield_indices.empty()) {
                    subfield_indices.push_back(i);
                }
            }
        }

        // Ensure at least one subfield - fall back to first Element/Group
        if (subfield_indices.empty()) {
            for (size_t i = 0; i < max_subfields; ++i) {
                if (!var.subfields[i].variation) continue;
                auto sf_type = var.subfields[i].variation->type;
                if (sf_type == spec::VariationType::Element || sf_type == spec::VariationType::Group) {
                    subfield_indices.push_back(i);
                    break;
                }
            }
        }

        // If no suitable subfields found, skip this compound item
        if (subfield_indices.empty()) return;

        // Populate each selected subfield using setSubfield API
        for (size_t sf_idx : subfield_indices) {
            const auto& subfield = var.subfields[sf_idx];
            if (!subfield.variation) continue;

            // Set field values within this subfield
            for (const auto& field : subfield.variation->fields) {
                if (field.is_spare || field.is_fx) continue;

                // Generate random value for this field
                uint64_t field_val = 0;
                if (field.bit_size > 0 && field.bit_size <= 64) {
                    uint64_t max_val = (field.bit_size == 64)
                        ? UINT64_MAX
                        : ((1ULL << field.bit_size) - 1);
                    field_val = randomUint(0, max_val);
                }

                // Use setSubfield API: setSubfield(item_num, subfield_name, field_name, value)
                builder.setSubfield(item_num, subfield.name, field.name, field_val);
            }
        }
    }

    void trackFieldValue(const std::string& name, double val, GeneratedMessageInfo& info) {
        if (name == "ToD" || name == "TimeOfDay" || name == "TIME") info.time_of_day = val;
        else if (name == "FL" || name == "FlightLevel") info.flight_level = val;
        else if (name == "LAT" || name == "Latitude") info.latitude = val;
        else if (name == "LON" || name == "Longitude") info.longitude = val;
        else if (name == "RHO" || name == "Rho") info.rho = val;
        else if (name == "THETA" || name == "Theta") info.theta = val;
    }

    void trackFieldValue(const std::string& name, const std::string& val, GeneratedMessageInfo& info) {
        if (name == "IDENT" || name == "Callsign" || name == "CS" || name == "TI") info.callsign = val;
    }

    uint64_t randomUint(uint64_t min, uint64_t max) {
        std::uniform_int_distribution<uint64_t> dist(min, max);
        return dist(rng_);
    }

    double randomDouble(double min, double max) {
        std::uniform_real_distribution<double> dist(min, max);
        return dist(rng_);
    }

    bool randomBool(double probability = 0.5) {
        std::uniform_real_distribution<double> dist(0.0, 1.0);
        return dist(rng_) < probability;
    }

    std::string randomCallsign() {
        static const char* airlines[] = {"UAL", "DAL", "AAL", "SWA", "BAW", "AFR", "DLH", "KLM"};
        static const size_t num_airlines = sizeof(airlines) / sizeof(airlines[0]);

        std::string cs = airlines[randomUint(0, num_airlines - 1)];
        cs += std::to_string(randomUint(1, 9999));
        while (cs.length() < 8) cs += ' ';
        return cs.substr(0, 8);
    }

    std::mt19937_64 rng_;
    std::atomic<uint64_t> sequence_counter_{0};
    std::shared_ptr<spec::GenericCodec> custom_codec_;

    // Multi-category spec support
    std::vector<std::shared_ptr<spec::GenericCodec>> spec_codecs_;
    std::vector<uint8_t> spec_codec_categories_;  // For fast category lookup
};

// ============================================================================
// Failure Injector
// ============================================================================

class FailureInjector {
public:
    explicit FailureInjector(uint64_t seed = 0)
        : rng_(seed != 0 ? seed : std::random_device{}()) {}

    // Returns true if the corruption type will break stream framing
    std::vector<uint8_t> inject(std::vector<uint8_t> data, const SimulationConfig& config,
                                 bool& was_corrupted, bool& needs_reconnect) {
        was_corrupted = false;
        needs_reconnect = false;
        if (config.happy_path_only || data.empty()) {
            return data;
        }

        // Truncation requires at least 5 bytes (keep 3-byte header + at least partial data)
        // This breaks stream framing - parser will wait for more data
        if (data.size() > 4 && shouldApply(config.truncated_message_rate)) {
            size_t new_size = randomSize(3, data.size() - 1);
            data.resize(new_size);
            was_corrupted = true;
            needs_reconnect = true;  // Stream desync - need to reconnect
            if (config.verbose) {
                std::cout << "[INJECT] Truncated to " << new_size << " bytes (will reconnect)\n";
            }
        }

        // Corruption of data bytes (non-destructive - doesn't break framing)
        if (!needs_reconnect && data.size() > 3 && shouldApply(config.corrupt_data_rate)) {
            size_t pos = randomSize(3, data.size() - 1);  // Skip header
            data[pos] ^= 0xFF;
            was_corrupted = true;
            if (config.verbose) {
                std::cout << "[INJECT] Corrupted byte at position " << pos << "\n";
            }
        }

        // Invalid category (non-destructive - message can be skipped)
        if (!needs_reconnect && shouldApply(config.invalid_category_rate)) {
            data[0] = static_cast<uint8_t>(randomSize(100, 200));
            was_corrupted = true;
            if (config.verbose) {
                std::cout << "[INJECT] Invalid category: " << static_cast<int>(data[0]) << "\n";
            }
        }

        // Invalid length breaks stream framing - parser will wait for wrong number of bytes
        if (!needs_reconnect && shouldApply(config.invalid_length_rate) && data.size() >= 3) {
            uint16_t wrong_len = static_cast<uint16_t>(randomSize(1000, 5000));
            data[1] = static_cast<uint8_t>(wrong_len >> 8);
            data[2] = static_cast<uint8_t>(wrong_len & 0xFF);
            was_corrupted = true;
            needs_reconnect = true;  // Stream desync - need to reconnect
            if (config.verbose) {
                std::cout << "[INJECT] Invalid length: " << wrong_len << " (will reconnect)\n";
            }
        }

        return data;
    }

    // Overload for backwards compatibility
    std::vector<uint8_t> inject(std::vector<uint8_t> data, const SimulationConfig& config,
                                 bool& was_corrupted) {
        bool needs_reconnect = false;
        return inject(std::move(data), config, was_corrupted, needs_reconnect);
    }

    bool shouldDropConnection(const SimulationConfig& config) {
        return !config.happy_path_only && shouldApply(config.connection_drop_rate);
    }

private:
    bool shouldApply(double rate) {
        std::uniform_real_distribution<double> dist(0.0, 1.0);
        return dist(rng_) < rate;
    }

    size_t randomSize(size_t min, size_t max) {
        std::uniform_int_distribution<size_t> dist(min, max);
        return dist(rng_);
    }

    std::mt19937_64 rng_;
};

// ============================================================================
// TCP Test Server
// ============================================================================

class TestServer {
public:
    TestServer(const SimulationConfig& config) : config_(config) {}

    void setCustomCodec(std::shared_ptr<spec::GenericCodec> codec) {
        custom_codec_ = std::move(codec);
    }

    void addSpecCodec(std::shared_ptr<spec::GenericCodec> codec) {
        if (codec) {
            spec_codecs_.push_back(codec);
        }
    }

    bool start() {
#ifdef _WIN32
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            std::cerr << "WSAStartup failed\n";
            return false;
        }
#endif

        server_socket_ = socket(AF_INET, SOCK_STREAM, 0);
        if (server_socket_ == INVALID_SOCK) {
            std::cerr << "Failed to create server socket\n";
            return false;
        }

        int opt = 1;
#ifdef _WIN32
        setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
        setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

        // Set large send buffer for high throughput
        int sndbuf = 1048576;  // 1MB
#ifdef _WIN32
        setsockopt(server_socket_, SOL_SOCKET, SO_SNDBUF,
                   reinterpret_cast<const char*>(&sndbuf), sizeof(sndbuf));
#else
        setsockopt(server_socket_, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
#endif

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(config_.port);

        if (bind(server_socket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCK_ERROR) {
            std::cerr << "Failed to bind to port " << config_.port << "\n";
            CLOSE_SOCKET(server_socket_);
            return false;
        }

        if (listen(server_socket_, 5) == SOCK_ERROR) {
            std::cerr << "Failed to listen\n";
            CLOSE_SOCKET(server_socket_);
            return false;
        }

        // Set non-blocking mode once at startup
#ifdef _WIN32
        u_long mode = 1;
        ioctlsocket(server_socket_, FIONBIO, &mode);
#else
        int flags = fcntl(server_socket_, F_GETFL, 0);
        fcntl(server_socket_, F_SETFL, flags | O_NONBLOCK);
#endif

        std::cout << "[SERVER] Listening on port " << config_.port << "\n";
        server_thread_ = std::thread(&TestServer::serverLoop, this);
        return true;
    }

    void stop() {
        running_ = false;
        if (server_socket_ != INVALID_SOCK) {
            CLOSE_SOCKET(server_socket_);
            server_socket_ = INVALID_SOCK;
        }
        if (server_thread_.joinable()) {
            server_thread_.join();
        }
#ifdef _WIN32
        WSACleanup();
#endif
    }

private:
    void serverLoop() {
        while (running_ && g_running) {
            sockaddr_in client_addr{};
            socklen_t client_len = sizeof(client_addr);
            socket_t client = accept(server_socket_,
                                     reinterpret_cast<sockaddr*>(&client_addr),
                                     &client_len);

            if (client == INVALID_SOCK) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            // Set large send buffer on accepted client socket
            int sndbuf = 1048576;  // 1MB
#ifdef _WIN32
            setsockopt(client, SOL_SOCKET, SO_SNDBUF,
                       reinterpret_cast<const char*>(&sndbuf), sizeof(sndbuf));
#else
            setsockopt(client, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
#endif

            char client_ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
            std::cout << "[SERVER] Client connected from " << client_ip << "\n";

            handleClient(client);

            CLOSE_SOCKET(client);
            std::cout << "[SERVER] Client disconnected\n";
        }
    }

    void handleClient(socket_t client) {
        // Use different seeds for generator and injector to get different sequences
        MessageGenerator generator(config_.random_seed);
        FailureInjector injector(config_.random_seed != 0 ? config_.random_seed + 1 : 0);

        // Set custom codec if available
        if (custom_codec_) {
            generator.setCustomCodec(custom_codec_);
        }

        // Add spec codecs for multi-category mode
        for (auto& codec : spec_codecs_) {
            generator.addSpecCodec(codec);
        }

        auto interval = std::chrono::milliseconds(1000 / std::max(1u, config_.messages_per_second));
        auto last_send = std::chrono::steady_clock::now();

        while (running_ && g_running) {
            // Check global counter to ensure we stop at exactly the target count
            if (config_.total_messages > 0 && g_messages_sent.load() >= config_.total_messages) {
                std::cout << "[SERVER] Sent " << g_messages_sent.load() << " messages\n";

                // Grace period to allow TCP buffers to drain before closing
                // This prevents data loss when client is still processing
                std::this_thread::sleep_for(std::chrono::seconds(3));

                running_ = false;  // Stop accepting new connections too
                break;
            }

            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_send);
            if (elapsed < interval) {
                std::this_thread::sleep_for(interval - elapsed);
            }
            last_send = std::chrono::steady_clock::now();

            if (injector.shouldDropConnection(config_)) {
                std::cout << "[SERVER] Simulating connection drop\n";
                g_connection_drops++;
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(config_.connection_drop_duration_ms));
                break;
            }

            auto [data, info] = generator.generateRandomMessage(config_);
            if (data.empty()) {
                continue;
            }

            // Log what we're sending
            if (config_.verbose) {
                std::cout << "[SERVER] Sending " << formatCategory(info.category)
                          << " SAC=" << info.sac << " SIC=" << info.sic;
                std::cout << " " << complexityToString(info.complexity);
                if (info.mode3a) std::cout << " Mode3A=" << std::oct << *info.mode3a << std::dec;
                if (info.flight_level) std::cout << " FL=" << std::fixed << std::setprecision(1) << *info.flight_level;
                if (info.callsign) std::cout << " CS=" << *info.callsign;
                if (info.icao_address) std::cout << " ICAO=" << std::hex << *info.icao_address << std::dec;
                std::cout << "\n";
            }

            bool was_corrupted = false;
            bool needs_reconnect = false;
            data = injector.inject(std::move(data), config_, was_corrupted, needs_reconnect);

            if (was_corrupted) {
                g_messages_corrupted++;
            }

            // Only queue for verification if not corrupted
            if (config_.verify_integrity && !was_corrupted) {
                g_verification_queue.push(info);
            }

            int sent = send(client, reinterpret_cast<const char*>(data.data()),
                           static_cast<int>(data.size()), 0);
            if (sent <= 0) {
                std::cout << "[SERVER] Send failed\n";
                break;
            }

            g_messages_sent++;

            // Force connection drop after stream-destructive corruption
            // This allows the TCP stream to resync
            if (needs_reconnect) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));  // Let data arrive
                std::cout << "[SERVER] Forcing reconnect after stream corruption\n";
                g_connection_drops++;  // Count this as a connection drop
                break;  // Close this connection, client will reconnect
            }
        }
    }

    SimulationConfig config_;
    socket_t server_socket_ = INVALID_SOCK;
    std::thread server_thread_;
    std::atomic<bool> running_{true};
    std::shared_ptr<spec::GenericCodec> custom_codec_;
    std::vector<std::shared_ptr<spec::GenericCodec>> spec_codecs_;
};

// ============================================================================
// Test Client Handler
// ============================================================================

class TestHandler : public IMessageHandler {
public:
    explicit TestHandler(const SimulationConfig& config) : config_(config) {
    }

    void onMessage(const codec::Message& message) override {
        auto callback_start = std::chrono::steady_clock::now();

        g_messages_received++;
        g_perf_metrics.recordMessageReceived();

        uint8_t cat_num = static_cast<uint8_t>(value(message.category()));
        category_counts_[cat_num]++;

        // Extract key fields
        uint64_t sac = 0, sic = 0;
        if (auto* di010 = message.getItem(di(10))) {
            if (auto s = di010->get<uint64_t>("SAC")) sac = *s;
            if (auto s = di010->get<uint64_t>("SIC")) sic = *s;
        }

        // Detailed logging
        if (config_.verbose) {
            std::cout << "[CLIENT] Received " << formatCategory(cat_num)
                      << " SAC=" << sac << " SIC=" << sic
                      << " Items=" << message.items().size();

            // Log category-specific fields
            logMessageDetails(message, cat_num);
            std::cout << "\n";
        }

        // Verify integrity if enabled
        if (config_.verify_integrity) {
            verifyIntegrity(message, cat_num);
        }

        // Record callback processing latency
        auto callback_end = std::chrono::steady_clock::now();
        double latency_us = std::chrono::duration<double, std::micro>(
            callback_end - callback_start).count();
        g_perf_metrics.recordProcessingLatency(latency_us);
    }

    void onConnectionStateChange(net::ConnectionState old_state,
                                 net::ConnectionState new_state) override {
        std::cout << "[CLIENT] Connection: " << net::connectionStateToString(old_state)
                  << " -> " << net::connectionStateToString(new_state) << "\n";
    }

    void onError(const Error& error) override {
        g_errors_detected++;
        error_counts_[static_cast<int>(error.code())]++;

        if (config_.verbose || !error.isRecoverable()) {
            std::cout << "[CLIENT] Error: " << error.formatShort() << "\n";
        }
    }

    void printStats() const {
        std::cout << "\n=== Category Statistics ===\n";
        for (const auto& [cat, count] : category_counts_) {
            std::cout << "  " << formatCategory(static_cast<uint8_t>(cat))
                      << " (" << categoryName(static_cast<uint8_t>(cat)) << "): "
                      << count << " messages\n";
        }

        if (!error_counts_.empty()) {
            std::cout << "\n=== Error Statistics ===\n";
            for (const auto& [code, count] : error_counts_) {
                std::cout << "  Error code " << code << ": " << count << " occurrences\n";
            }
        }

        std::cout << "\n=== Integrity Verification (Field Values) ===\n";
        std::cout << "  Passed: " << g_integrity_passes.load() << "\n";
        std::cout << "  Failed: " << g_integrity_failures.load() << "\n";
        auto dropped = g_verification_queue.droppedCount();
        if (dropped > 0) {
            std::cout << "  Verification queue overflow: " << dropped << " entries dropped\n";
        }

        // Show round-trip verification if any occurred (CAT253 conditional)
        uint64_t rt_total = g_roundtrip_passes.load() + g_roundtrip_failures.load();
        if (rt_total > 0) {
            std::cout << "\n=== Round-Trip Verification (Encode/Decode) ===\n";
            std::cout << "  Passed: " << g_roundtrip_passes.load() << "\n";
            std::cout << "  Failed: " << g_roundtrip_failures.load() << "\n";
        }
    }

private:
    void logMessageDetails(const codec::Message& message, uint8_t cat) {
        switch (cat) {
            case 48: logCat048Details(message); break;
            case 21: logCat021Details(message); break;
            case 7: logCat007Details(message); break;
            case 253: logCat253Details(message); break;
        }
    }

    void logCat048Details(const codec::Message& message) {
        if (auto* item = message.getItem(di(70))) {
            if (auto v = item->get<uint64_t>("MODE3A")) {
                std::cout << " Mode3A=" << std::oct << *v << std::dec;
            }
        }
        if (auto* item = message.getItem(di(90))) {
            if (auto v = item->get<double>("FL")) {
                std::cout << " FL=" << std::fixed << std::setprecision(1) << *v;
            }
        }
        if (auto* item = message.getItem(di(220))) {
            if (auto v = item->get<uint64_t>("ADDRESS")) {
                std::cout << " ICAO=" << std::hex << *v << std::dec;
            }
        }
        if (auto* item = message.getItem(di(240))) {
            if (auto v = item->get<std::string>("IDENT")) {
                std::cout << " CS=" << *v;
            }
        }
        if (auto* item = message.getItem(di(161))) {
            if (auto v = item->get<uint64_t>("TRN")) {
                std::cout << " TRN=" << *v;
            }
        }
    }

    void logCat021Details(const codec::Message& message) {
        if (auto* item = message.getItem(di(130))) {
            if (auto lat = item->get<double>("LAT")) {
                if (auto lon = item->get<double>("LON")) {
                    std::cout << " Pos=" << std::fixed << std::setprecision(4)
                              << *lat << "/" << *lon;
                }
            }
        }
        if (auto* item = message.getItem(di(145))) {
            if (auto v = item->get<double>("FL")) {
                std::cout << " FL=" << std::fixed << std::setprecision(1) << *v;
            }
        }
        if (auto* item = message.getItem(di(80))) {
            if (auto v = item->get<uint64_t>("TA")) {
                std::cout << " ICAO=" << std::hex << *v << std::dec;
            }
        }
        if (auto* item = message.getItem(di(170))) {
            if (auto v = item->get<std::string>("TID")) {
                std::cout << " CS=" << *v;
            }
        }
    }

    void logCat007Details(const codec::Message& message) {
        if (auto* item = message.getItem(di(410))) {
            if (auto v = item->get<uint64_t>("MT")) {
                std::cout << " MT=" << *v << (*v >= 5 ? "(Uplink)" : "(Downlink)");
            }
        }
        if (auto* item = message.getItem(di(70))) {
            if (auto v = item->get<uint64_t>("MODE3A")) {
                std::cout << " Mode3A=" << std::oct << *v << std::dec;
            }
        }
        if (auto* item = message.getItem(di(90))) {
            if (auto v = item->get<double>("FL")) {
                std::cout << " FL=" << std::fixed << std::setprecision(1) << *v;
            }
        }
    }

    void logCat253Details(const codec::Message& message) {
        if (auto* item = message.getItem(di(0))) {
            if (auto v = item->get<uint64_t>("MT")) {
                static const char* mt_names[] = {"", "Status", "Config", "Stats",
                                                  "ConnStat", "HB", "TimeSync", "Error"};
                std::cout << " MT=" << *v;
                if (*v < 8) std::cout << "(" << mt_names[*v] << ")";
            }
        }
        if (auto* item = message.getItem(di(40))) {
            if (auto v = item->get<uint64_t>("SN")) {
                std::cout << " SeqNum=" << *v;
            }
        }
    }

    void verifyIntegrity(const codec::Message& message, uint8_t cat) {
        // Extract fields from decoded message for best-match finding
        uint64_t sac = 0, sic = 0;
        std::optional<uint64_t> mode3a;
        std::optional<double> flight_level;

        if (auto* item = message.getItem(di(10))) {
            if (auto v = item->get<uint64_t>("SAC")) sac = *v;
            if (auto v = item->get<uint64_t>("SIC")) sic = *v;
        }
        if (auto* item = message.getItem(di(70))) {
            if (auto v = item->get<uint64_t>("MODE3A")) mode3a = *v;
        }

        // Extract FL for matching (different items for different categories)
        DataItemNumber fl_item = (cat == 21) ? di(145) : di(90);
        if (auto* item = message.getItem(fl_item)) {
            if (auto v = item->get<double>("FL")) {
                flight_level = *v;
            }
        }

        // Use best-match finding to handle parallel processing ordering issues
        auto expected = g_verification_queue.findBestMatch(cat, sac, sic, mode3a, flight_level);
        if (!expected) {
            return;  // No matching expected message (might have been corrupted)
        }

        bool passed = true;
        std::ostringstream failures;

        // Verify Mode-3/A
        if (expected->mode3a && mode3a) {
            if (*mode3a != *expected->mode3a) {
                passed = false;
                failures << " Mode3A mismatch (" << *mode3a << " vs " << *expected->mode3a << ")";
            }
        }

        // Verify Flight Level
        // Only verify for built-in categories (7, 21, 48) where field tracking is reliable
        if (expected->flight_level && flight_level && (cat == 7 || cat == 21 || cat == 48)) {
            // Tight tolerance since we pre-quantize to 0.25
            if (std::abs(*flight_level - *expected->flight_level) > 0.01) {
                passed = false;
                failures << " FL mismatch (" << *flight_level << " vs " << *expected->flight_level << ")";
            }
        }

        // Verify ICAO address (CAT021 uses I080/TA, CAT048/CAT007 use I220/ADDRESS)
        if (expected->icao_address) {
            DataItemNumber addr_item = (cat == 21) ? di(80) : di(220);
            std::string addr_field = (cat == 21) ? "TA" : "ADDRESS";
            if (auto* item = message.getItem(addr_item)) {
                if (auto v = item->get<uint64_t>(addr_field)) {
                    if (*v != *expected->icao_address) {
                        passed = false;
                        failures << " ICAO mismatch (0x" << std::hex << *v
                                 << " vs 0x" << *expected->icao_address << std::dec << ")";
                    }
                }
            }
        }

        // Verify Callsign (CAT021 uses I170/TID, CAT048/CAT007 use I240/IDENT)
        if (expected->callsign) {
            DataItemNumber cs_item = (cat == 21) ? di(170) : di(240);
            std::string cs_field = (cat == 21) ? "TID" : "IDENT";
            if (auto* item = message.getItem(cs_item)) {
                if (auto v = item->get<std::string>(cs_field)) {
                    // Trim trailing spaces for comparison
                    std::string expected_cs = *expected->callsign;
                    std::string received_cs = *v;
                    while (!expected_cs.empty() && expected_cs.back() == ' ') expected_cs.pop_back();
                    while (!received_cs.empty() && received_cs.back() == ' ') received_cs.pop_back();
                    if (received_cs != expected_cs) {
                        passed = false;
                        failures << " Callsign mismatch ('" << *v << "' vs '" << *expected->callsign << "')";
                    }
                }
            }
        }

        // Verify CAT253-specific fields
        if (cat == 253) {
            // Verify sequence number
            if (auto* item = message.getItem(di(40))) {
                if (auto v = item->get<uint64_t>("SN")) {
                    uint64_t expected_sn = expected->sequence_id % 65536;
                    if (*v != expected_sn) {
                        passed = false;
                        failures << " SeqNum mismatch (" << *v << " vs " << expected_sn << ")";
                    }
                }
            }
        }

        if (passed) {
            g_integrity_passes++;
        } else {
            g_integrity_failures++;
            if (config_.verbose) {
                std::cout << "[VERIFY] FAILED for " << formatCategory(cat)
                          << " seq=" << expected->sequence_id << ":" << failures.str() << "\n";
            }
        }
    }

    SimulationConfig config_;
    std::map<int, uint64_t> category_counts_;
    std::map<int, uint64_t> error_counts_;
};

// ============================================================================
// Usage and Configuration
// ============================================================================

void printUsage(const char* prog) {
    std::cout << "SENTRIX Stress Test Simulator\n\n";
    std::cout << "Usage: " << prog << " [options]\n\n";
    std::cout << "Network Options:\n";
    std::cout << "  --host <addr>        Host address (default: 127.0.0.1)\n";
    std::cout << "  --port <port>        Port number (default: 18600)\n";
    std::cout << "  --server-only        Run only the server\n";
    std::cout << "  --client-only        Run only the client\n";
    std::cout << "\nMessage Options:\n";
    std::cout << "  --rate <n>           Messages per second (default: 10)\n";
    std::cout << "  --count <n>          Total messages to send (0=unlimited)\n";
    std::cout << "  --seed <n>           Random seed for reproducibility (0=random)\n";
    std::cout << "  --cat007 <weight>    CAT007 weight (default: 0.25)\n";
    std::cout << "  --cat021 <weight>    CAT021 weight (default: 0.25)\n";
    std::cout << "  --cat048 <weight>    CAT048 weight (default: 0.25)\n";
    std::cout << "  --cat253 <weight>    CAT253 weight (default: 0.25)\n";
    std::cout << "\nFailure Injection:\n";
    std::cout << "  --happy-path         Disable all failure injection\n";
    std::cout << "  --drop-rate <r>      Connection drop rate (0.0-1.0)\n";
    std::cout << "  --truncate-rate <r>  Message truncation rate (0.0-1.0)\n";
    std::cout << "  --corrupt-rate <r>   Data corruption rate (0.0-1.0)\n";
    std::cout << "  --invalid-cat <r>    Invalid category rate (0.0-1.0)\n";
    std::cout << "  --invalid-len <r>    Invalid length rate (0.0-1.0)\n";
    std::cout << "\nPreset Scenarios:\n";
    std::cout << "  --scenario happy     All valid messages, no failures\n";
    std::cout << "  --scenario unstable  Occasional connection drops\n";
    std::cout << "  --scenario noisy     Some corrupted/invalid data\n";
    std::cout << "  --scenario chaos     All failure types enabled\n";
    std::cout << "\nCustom Spec Options:\n";
    std::cout << "  --spec <file>        Load custom ASTERIX spec from file\n";
    std::cout << "                       Supports JSON, XML, and Sentrix JSON formats\n";
    std::cout << "  --spec-format <fmt>  Spec format: auto, json, xml, sentrix (default: auto)\n";
    std::cout << "  --spec-weight <w>    Custom spec message weight (default: 0.0)\n";
    std::cout << "                       Set to positive value to enable custom messages\n";
    std::cout << "  --spec-all           Use ALL categories from spec file (disables built-in)\n";
    std::cout << "                       This is ideal for testing with extensive_categories.json/xml\n";
    std::cout << "  --spec-categories    Comma-separated list of categories to use from spec\n";
    std::cout << "                       (e.g., --spec-categories 1,21,48,62)\n";
    std::cout << "\nOther:\n";
    std::cout << "  --no-verify          Disable integrity verification\n";
    std::cout << "  --use-field-api      Use field-based encoding (MessageBuilder API, default)\n";
    std::cout << "  --verbose            Detailed logging\n";
    std::cout << "  --help               Show this help\n";
    std::cout << "\nExamples:\n";
    std::cout << "  " << prog << " --spec mycat.json --spec-weight 1.0 --cat048 0\n";
    std::cout << "    Use only custom spec (disable CAT048)\n";
    std::cout << "  " << prog << " --spec mycat.xml --spec-format xml --spec-weight 0.5\n";
    std::cout << "    Mix custom spec (50%) with built-in categories\n";
    std::cout << "  " << prog << " --spec tests/data/extensive_categories.json --spec-all\n";
    std::cout << "    Use all 22 categories from the extensive JSON file\n";
    std::cout << "  " << prog << " --spec tests/data/extensive_categories.xml --spec-all --spec-categories 1,48,62\n";
    std::cout << "    Use only CAT1, CAT48, CAT62 from the extensive XML file\n";
}

// Helper to clamp a rate to valid range [0.0, 1.0]
inline double clampRate(double rate) {
    return std::max(0.0, std::min(1.0, rate));
}

// Helper to ensure weight is non-negative
inline double clampWeight(double weight) {
    return std::max(0.0, weight);
}

SimulationConfig parseArgs(int argc, char* argv[]) {
    SimulationConfig config;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        try {
            if (arg == "--help" || arg == "-h") {
                printUsage(argv[0]);
                exit(0);
            }
            else if (arg == "--host" && i + 1 < argc) config.host = argv[++i];
            else if (arg == "--port" && i + 1 < argc) config.port = static_cast<uint16_t>(std::stoi(argv[++i]));
            else if (arg == "--server-only") config.run_client = false;
            else if (arg == "--client-only") config.run_server = false;
            else if (arg == "--rate" && i + 1 < argc) config.messages_per_second = static_cast<uint32_t>(std::max(1, std::stoi(argv[++i])));
            else if (arg == "--count" && i + 1 < argc) config.total_messages = static_cast<uint32_t>(std::max(0, std::stoi(argv[++i])));
            else if (arg == "--seed" && i + 1 < argc) config.random_seed = static_cast<uint64_t>(std::stoull(argv[++i]));
            else if (arg == "--cat007" && i + 1 < argc) config.cat007_weight = clampWeight(std::stod(argv[++i]));
            else if (arg == "--cat021" && i + 1 < argc) config.cat021_weight = clampWeight(std::stod(argv[++i]));
            else if (arg == "--cat048" && i + 1 < argc) config.cat048_weight = clampWeight(std::stod(argv[++i]));
            else if (arg == "--cat253" && i + 1 < argc) config.cat253_weight = clampWeight(std::stod(argv[++i]));
            else if (arg == "--happy-path") config.happy_path_only = true;
            else if (arg == "--drop-rate" && i + 1 < argc) config.connection_drop_rate = clampRate(std::stod(argv[++i]));
            else if (arg == "--truncate-rate" && i + 1 < argc) config.truncated_message_rate = clampRate(std::stod(argv[++i]));
            else if (arg == "--corrupt-rate" && i + 1 < argc) config.corrupt_data_rate = clampRate(std::stod(argv[++i]));
            else if (arg == "--invalid-cat" && i + 1 < argc) config.invalid_category_rate = clampRate(std::stod(argv[++i]));
            else if (arg == "--invalid-len" && i + 1 < argc) config.invalid_length_rate = clampRate(std::stod(argv[++i]));
            else if (arg == "--no-verify") config.verify_integrity = false;
            else if (arg == "--use-field-api") config.use_field_api = true;
            else if (arg == "--verbose" || arg == "-v") config.verbose = true;
            else if (arg == "--spec" && i + 1 < argc) config.custom_spec_file = argv[++i];
            else if (arg == "--spec-format" && i + 1 < argc) {
                std::string fmt = argv[++i];
                if (fmt == "auto") config.custom_spec_format = spec::SpecFormat::Auto;
                else if (fmt == "json") config.custom_spec_format = spec::SpecFormat::AsterixJson;
                else if (fmt == "xml") config.custom_spec_format = spec::SpecFormat::AsterixXml;
                else std::cerr << "Warning: Unknown spec format '" << fmt << "', using auto\n";
            }
            else if (arg == "--spec-weight" && i + 1 < argc) config.custom_spec_weight = clampWeight(std::stod(argv[++i]));
            else if (arg == "--spec-all") config.use_all_spec_categories = true;
            else if (arg == "--spec-categories" && i + 1 < argc) {
                std::string cats = argv[++i];
                std::istringstream iss(cats);
                std::string token;
                while (std::getline(iss, token, ',')) {
                    try {
                        config.spec_categories.push_back(static_cast<uint8_t>(std::stoi(token)));
                    } catch (...) {
                        std::cerr << "Warning: Invalid category number '" << token << "'\n";
                    }
                }
            }
            else if (arg == "--scenario" && i + 1 < argc) {
                std::string scenario = argv[++i];
                if (scenario == "happy") {
                    config.happy_path_only = true;
                } else if (scenario == "unstable") {
                    config.connection_drop_rate = 0.01;
                    config.connection_drop_duration_ms = 3000;
                } else if (scenario == "noisy") {
                    config.truncated_message_rate = 0.02;
                    config.corrupt_data_rate = 0.02;
                    config.invalid_category_rate = 0.01;
                    config.invalid_length_rate = 0.01;
                } else if (scenario == "chaos") {
                    config.connection_drop_rate = 0.005;
                    config.truncated_message_rate = 0.03;
                    config.corrupt_data_rate = 0.03;
                    config.invalid_category_rate = 0.02;
                    config.invalid_length_rate = 0.02;
                } else {
                    std::cerr << "Warning: Unknown scenario '" << scenario << "'\n";
                }
            }
            else if (arg[0] == '-') {
                std::cerr << "Warning: Unknown option '" << arg << "'\n";
            }
        } catch (const std::exception& e) {
            std::cerr << "Error parsing argument '" << arg << "': " << e.what() << "\n";
        }
    }

    return config;
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    SimulationConfig config = parseArgs(argc, argv);

    sentrix::initialize();
    log().setLevel(config.verbose ? Level::Debug : Level::Info);

    std::cout << "============================================\n";
    std::cout << "  SENTRIX Stress Test Simulator\n";
    std::cout << "  Version: " << sentrix::version() << "\n";
    std::cout << "============================================\n\n";

    std::cout << "Configuration:\n";
    std::cout << "  Endpoint: " << config.host << ":" << config.port << "\n";
    std::cout << "  Rate: " << config.messages_per_second << " msg/s\n";
    std::cout << "  Count: " << (config.total_messages > 0 ? std::to_string(config.total_messages) : "unlimited") << "\n";
    std::cout << "  Seed: " << (config.random_seed != 0 ? std::to_string(config.random_seed) : "random") << "\n";
    std::cout << "  Mode: " << (config.happy_path_only ? "Happy Path" : "With Failures") << "\n";
    std::cout << "  Integrity Check: " << (config.verify_integrity ? "Enabled" : "Disabled") << "\n";
    std::cout << "  Categories: ";
    if (config.use_all_spec_categories) {
        std::cout << "(from spec file)";
    } else {
        if (config.cat007_weight > 0) std::cout << "CAT007(" << config.cat007_weight << ") ";
        if (config.cat021_weight > 0) std::cout << "CAT021(" << config.cat021_weight << ") ";
        if (config.cat048_weight > 0) std::cout << "CAT048(" << config.cat048_weight << ") ";
        if (config.cat253_weight > 0) std::cout << "CAT253(" << config.cat253_weight << ") ";
        if (config.custom_spec_weight > 0) std::cout << "Custom(" << config.custom_spec_weight << ") ";
    }
    std::cout << "\n";

    // Load custom spec if specified
    std::shared_ptr<spec::GenericCodec> custom_codec;
    std::vector<std::shared_ptr<spec::GenericCodec>> spec_codecs;

    if (!config.custom_spec_file.empty()) {
        std::cout << "  Custom Spec: " << config.custom_spec_file << "\n";

        if (!std::filesystem::exists(config.custom_spec_file)) {
            std::cerr << "Error: Custom spec file not found: " << config.custom_spec_file << "\n";
            return 1;
        }

        auto spec_result = spec::SpecLoader::loadFile(config.custom_spec_file, config.custom_spec_format);
        if (!spec_result) {
            std::cerr << "Error: Failed to load custom spec: " << spec_result.error().message() << "\n";
            return 1;
        }

        if (spec_result->empty()) {
            std::cerr << "Error: No categories found in custom spec file\n";
            return 1;
        }

        // Print spec format
        std::cout << "  Spec Format: ";
        switch ((*spec_result)[0].source_format) {
            case spec::SpecFormat::AsterixJson: std::cout << "ASTERIX JSON"; break;
            case spec::SpecFormat::AsterixXml: std::cout << "ASTERIX XML"; break;
            default: std::cout << "Unknown"; break;
        }
        std::cout << "\n";

        if (config.use_all_spec_categories) {
            // Load ALL categories from the spec file
            std::cout << "  Loading all categories from spec file...\n";

            std::set<uint8_t> filter_categories(config.spec_categories.begin(),
                                                 config.spec_categories.end());
            bool use_filter = !filter_categories.empty();

            auto& registry = CategoryRegistry::instance();

            for (auto& spec_doc : *spec_result) {
                uint8_t cat_num = spec_doc.category;

                // Apply category filter if specified
                if (use_filter && filter_categories.find(cat_num) == filter_categories.end()) {
                    continue;
                }

                // Clone the spec for the registry (client-side decoding)
                auto spec_clone = spec_doc.clone();

                // Create codec for server-side encoding
                auto codec = std::make_shared<spec::GenericCodec>(std::move(spec_doc));
                spec_codecs.push_back(codec);

                // Register a separate codec with the registry for client-side decoding
                registry.registerCodec(std::make_unique<spec::GenericCodec>(std::move(spec_clone)));
            }

            std::cout << "  Loaded " << spec_codecs.size() << " categories: ";
            for (size_t i = 0; i < spec_codecs.size(); ++i) {
                if (i > 0) std::cout << ", ";
                std::cout << "CAT" << static_cast<int>(value(spec_codecs[i]->category()));
            }
            std::cout << "\n";
            std::cout << "  (Registered with CategoryRegistry for decoding)\n";

            // Diagnostic: Verify CAT021 GenericCodec has expected FRNs
            if (config.verbose) {
                auto* cat21_codec = registry.getCodec(cat(21));
                if (cat21_codec) {
                    auto defs = cat21_codec->dataItemDefs();
                    std::cout << "  [DEBUG] CAT021 codec has " << defs.size() << " item definitions\n";
                    bool has_frn24 = false;
                    for (const auto& def : defs) {
                        if (value(def.frn) == 24) {
                            has_frn24 = true;
                            std::cout << "  [DEBUG] FRN 24 = item " << static_cast<int>(value(def.number)) << " (" << def.name << ")\n";
                            break;
                        }
                    }
                    if (!has_frn24) {
                        std::cerr << "  [ERROR] CAT021 codec is missing FRN 24!\n";
                    }
                } else {
                    std::cerr << "  [ERROR] No codec registered for CAT021!\n";
                }
            }

            // Disable built-in category weights when using spec-all mode
            config.cat007_weight = 0;
            config.cat021_weight = 0;
            config.cat048_weight = 0;
            config.cat253_weight = 0;
            config.custom_spec_weight = 0;
            std::cout << "  (Built-in categories disabled in spec-all mode)\n";

        } else {
            // Use first category from the spec file (existing behavior)
            auto& spec_doc = (*spec_result)[0];

            // Clone the spec for the registry
            auto spec_clone = spec_doc.clone();

            custom_codec = std::make_shared<spec::GenericCodec>(std::move(spec_doc));
            std::cout << "  Custom Category: CAT" << std::setw(3) << std::setfill('0')
                      << static_cast<int>(value(custom_codec->category())) << " (v"
                      << custom_codec->edition().major << "." << custom_codec->edition().minor << ")\n";

            // Register with CategoryRegistry for client-side decoding
            auto& registry = CategoryRegistry::instance();
            registry.registerCodec(std::make_unique<spec::GenericCodec>(std::move(spec_clone)));
            std::cout << "  (Registered with CategoryRegistry for decoding)\n";

            if (spec_result->size() > 1) {
                std::cout << "  Note: Spec file contains " << spec_result->size()
                          << " categories. Use --spec-all to use all of them.\n";
            }

            // Auto-enable custom spec weight if not set
            if (config.custom_spec_weight <= 0) {
                config.custom_spec_weight = 0.25;
                std::cout << "  (Auto-enabled custom spec weight: " << config.custom_spec_weight << ")\n";
            }
        }
    }

    if (!config.happy_path_only) {
        std::cout << "  Failure Rates:";
        if (config.connection_drop_rate > 0) std::cout << " drop=" << (config.connection_drop_rate * 100) << "%";
        if (config.truncated_message_rate > 0) std::cout << " trunc=" << (config.truncated_message_rate * 100) << "%";
        if (config.corrupt_data_rate > 0) std::cout << " corrupt=" << (config.corrupt_data_rate * 100) << "%";
        if (config.invalid_category_rate > 0) std::cout << " badcat=" << (config.invalid_category_rate * 100) << "%";
        if (config.invalid_length_rate > 0) std::cout << " badlen=" << (config.invalid_length_rate * 100) << "%";
        std::cout << "\n";
    }
    std::cout << "\n";

    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    // Initialize verification queue with appropriate size
    // Need to hold all messages we plan to send plus some buffer
    if (config.verify_integrity) {
        size_t queue_size = config.total_messages > 0
            ? config.total_messages + 10000
            : static_cast<size_t>(config.messages_per_second) * 60;  // 1 minute buffer for unlimited
        g_verification_queue.setMaxSize(queue_size);
    }

    std::unique_ptr<TestServer> server;
    if (config.run_server) {
        server = std::make_unique<TestServer>(config);
        if (custom_codec) {
            server->setCustomCodec(custom_codec);
        }
        // Add spec codecs for multi-category mode
        for (auto& codec : spec_codecs) {
            server->addSpecCodec(codec);
        }
        if (!server->start()) {
            std::cerr << "Failed to start server\n";
            return 1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    std::shared_ptr<TestHandler> handler;
    std::unique_ptr<Transceiver> transceiver;
    if (config.run_client) {
        handler = std::make_shared<TestHandler>(config);

        TransceiverConfig tc;
        tc.host = config.host;
        tc.port = config.port;
        tc.auto_reconnect = true;
        tc.reconnect_initial_delay = std::chrono::milliseconds(config.reconnect_delay_ms);
        tc.reconnect_max_delay = std::chrono::milliseconds(config.reconnect_delay_ms * 10);

        // Calculate appropriate queue sizes for high throughput
        // Queue should hold at least 2 seconds worth of messages
        size_t min_queue_size = static_cast<size_t>(config.messages_per_second) * 2;
        tc.receive_queue_capacity = std::max<size_t>(16384, min_queue_size);

        transceiver = std::make_unique<Transceiver>(tc);
        transceiver->setHandler(handler);

        auto result = transceiver->start();
        if (!result) {
            std::cerr << "Failed to start client: " << result.error().message() << "\n";
            if (server) server->stop();
            return 1;
        }
        std::cout << "[CLIENT] Started\n";
    }

    std::cout << "\nPress Ctrl+C to stop...\n\n";

    auto last_stats = std::chrono::steady_clock::now();
    auto test_start_time = std::chrono::steady_clock::now();

    while (g_running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));

        auto now = std::chrono::steady_clock::now();

        // Update memory metrics every second
        g_perf_metrics.updateMemory();

        if (std::chrono::duration_cast<std::chrono::seconds>(now - last_stats).count() >= 5) {
            auto mem = g_perf_metrics.getCurrentMemory();
            std::cout << "[STATS] Sent: " << g_messages_sent.load()
                      << " | Recv: " << g_messages_received.load()
                      << " | Corrupt: " << g_messages_corrupted.load()
                      << " | Errors: " << g_errors_detected.load()
                      << " | Drops: " << g_connection_drops.load()
                      << " | Verify: " << g_integrity_passes.load() << "/"
                      << (g_integrity_passes.load() + g_integrity_failures.load())
                      << " | Mem: " << std::fixed << std::setprecision(1)
                      << (mem.current_rss_kb / 1024.0) << "MB"
                      << "\n";
            last_stats = now;
        }

        if (config.total_messages > 0 &&
            g_messages_sent.load() >= config.total_messages) {
            // Track when server finished sending
            static auto server_done_time = std::chrono::steady_clock::now();
            static uint64_t last_recv_count = 0;
            static bool server_done_logged = false;

            if (!server_done_logged) {
                server_done_time = std::chrono::steady_clock::now();
                server_done_logged = true;
            }

            // Wait a short time for remaining messages to be received
            std::this_thread::sleep_for(std::chrono::milliseconds(500));

            if (g_messages_received.load() >= g_messages_sent.load()) {
                std::cout << "\nAll messages received.\n";
                break;
            }

            // Check if messages are still being received
            uint64_t current_recv = g_messages_received.load();
            if (current_recv > last_recv_count) {
                last_recv_count = current_recv;
                server_done_time = std::chrono::steady_clock::now();  // Reset timeout
            }

            // Exit if 95% received
            if (g_messages_received.load() >= config.total_messages * 0.95) {
                std::cout << "\nTarget count reached (95%).\n";
                break;
            }

            // Exit if no new messages for 3 seconds (messages likely lost due to corruption)
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - server_done_time).count();
            if (elapsed >= 3) {
                std::cout << "\nTest complete (no more messages arriving).\n";
                break;
            }
        }
    }

    std::cout << "\nShutting down...\n";
    if (transceiver) transceiver->stop();
    if (server) server->stop();

    std::cout << "\n============================================\n";
    std::cout << "  Final Statistics\n";
    std::cout << "============================================\n";
    std::cout << "Messages sent:     " << g_messages_sent.load() << "\n";
    std::cout << "Messages received: " << g_messages_received.load() << "\n";
    std::cout << "Messages corrupted:" << g_messages_corrupted.load() << "\n";
    std::cout << "Connection drops:  " << g_connection_drops.load() << "\n";
    if (g_encoding_failures.load() > 0) {
        std::cout << "Encoding failures: " << g_encoding_failures.load() << "\n";
    }
    if (g_errors_detected.load() > 0) {
        std::cout << "Protocol errors:   " << g_errors_detected.load() << "\n";
    }

    if (handler) handler->printStats();

    // Calculate overall runtime
    auto test_end_time = std::chrono::steady_clock::now();
    double total_runtime_sec = std::chrono::duration<double>(
        test_end_time - test_start_time).count();
    double receive_duration_sec = g_perf_metrics.getReceiveDurationSeconds();

    double success_rate = g_messages_sent.load() > 0
        ? 100.0 * g_messages_received.load() / g_messages_sent.load()
        : 0.0;
    std::cout << "\nSuccess rate: " << std::fixed << std::setprecision(2) << success_rate << "%\n";
    std::cout << "Total runtime: " << std::fixed << std::setprecision(2) << total_runtime_sec << " seconds\n";
    std::cout << "Receive window: " << std::fixed << std::setprecision(2) << receive_duration_sec << " seconds\n";
    if (receive_duration_sec > 0) {
        double recv_throughput = g_messages_received.load() / receive_duration_sec;
        std::cout << "Receive throughput: " << std::fixed << std::setprecision(1)
                  << recv_throughput << " msg/sec\n";
    }

    if (config.verify_integrity) {
        uint64_t total_verified = g_integrity_passes.load() + g_integrity_failures.load();
        uint64_t corrupted = g_messages_corrupted.load();
        uint64_t expected_good = g_messages_sent.load() - corrupted;

        double integrity_rate = total_verified > 0
            ? 100.0 * g_integrity_passes.load() / total_verified
            : 0.0;

        std::cout << "Integrity rate: " << std::fixed << std::setprecision(2) << integrity_rate << "%";
        if (corrupted > 0) {
            std::cout << " (of " << total_verified << " verifiable messages; "
                      << corrupted << " were intentionally corrupted)";
        }
        std::cout << "\n";

        // Show delivery statistics for corrupted scenarios
        if (corrupted > 0) {
            uint64_t recv = g_messages_received.load();
            uint64_t sent = g_messages_sent.load();
            std::cout << "Delivery summary:\n";
            std::cout << "  Total sent:           " << sent << "\n";
            std::cout << "  Intentionally corrupt:" << corrupted << "\n";
            std::cout << "  Successfully received:" << recv << " ("
                      << std::fixed << std::setprecision(1)
                      << (sent > 0 ? 100.0 * recv / sent : 0.0) << "%)\n";
            std::cout << "  Lost/unparseable:     " << (sent - recv) << "\n";
            if (recv > expected_good) {
                std::cout << "  Note: Some 'corrupted' messages were still parseable\n";
            }
        }
    }

    // Print performance metrics report
    g_perf_metrics.printReport(g_messages_received.load());

    std::cout << "\nTest complete!\n";
    return 0;
}
