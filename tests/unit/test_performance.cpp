// SPDX-License-Identifier: MIT
// SENTRIX - Performance and Timing Tests
//
// Benchmarks for encode/decode throughput and latency measurements

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>
#include <chrono>
#include <vector>
#include <numeric>
#include <algorithm>
#include <random>
#include <iostream>
#include <iomanip>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::framing;
using namespace sentrix::utils;

// Ensure codecs are registered
namespace {
    struct TestInit {
        TestInit() {
            sentrix::registerBuiltinCodecs();
        }
    };
    static TestInit test_init;
}

// ============================================================================
// Timing Utilities
// ============================================================================

struct TimingStats {
    double min_us = 0;
    double max_us = 0;
    double mean_us = 0;
    double median_us = 0;
    double p95_us = 0;
    double p99_us = 0;
    double stddev_us = 0;
    size_t count = 0;
    double total_ms = 0;
    double throughput_per_sec = 0;

    static TimingStats compute(std::vector<double>& latencies_us) {
        TimingStats stats;
        if (latencies_us.empty()) return stats;

        stats.count = latencies_us.size();
        std::sort(latencies_us.begin(), latencies_us.end());

        stats.min_us = latencies_us.front();
        stats.max_us = latencies_us.back();

        double sum = std::accumulate(latencies_us.begin(), latencies_us.end(), 0.0);
        stats.mean_us = sum / stats.count;
        stats.total_ms = sum / 1000.0;

        stats.median_us = latencies_us[stats.count / 2];
        stats.p95_us = latencies_us[static_cast<size_t>(stats.count * 0.95)];
        stats.p99_us = latencies_us[static_cast<size_t>(stats.count * 0.99)];

        double sq_sum = 0;
        for (double v : latencies_us) {
            sq_sum += (v - stats.mean_us) * (v - stats.mean_us);
        }
        stats.stddev_us = std::sqrt(sq_sum / stats.count);

        if (stats.total_ms > 0) {
            stats.throughput_per_sec = (stats.count * 1000.0) / stats.total_ms;
        }

        return stats;
    }

    void print(const std::string& label) const {
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "\n=== " << label << " ===\n";
        std::cout << "  Count:      " << count << " operations\n";
        std::cout << "  Total:      " << total_ms << " ms\n";
        std::cout << "  Throughput: " << throughput_per_sec << " ops/sec\n";
        std::cout << "  Latency (us):\n";
        std::cout << "    Min:    " << min_us << "\n";
        std::cout << "    Mean:   " << mean_us << "\n";
        std::cout << "    Median: " << median_us << "\n";
        std::cout << "    P95:    " << p95_us << "\n";
        std::cout << "    P99:    " << p99_us << "\n";
        std::cout << "    Max:    " << max_us << "\n";
        std::cout << "    StdDev: " << stddev_us << "\n";
    }
};

// ============================================================================
// Decode Performance Tests
// ============================================================================

TEST_CASE("CAT048 decode performance", "[performance][decode]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("simple record decode throughput") {
        // Simple record: I010 + I140
        std::vector<uint8_t> record = {
            0xC0,              // FSPEC
            0x01, 0x02,        // I010: SAC=1, SIC=2
            0x00, 0x10, 0x00   // I140: Time of Day
        };

        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            auto result = codec->decode(record);
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(result.has_value());

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("CAT048 Simple Decode (I010+I140)");

        // Performance assertions - adjust thresholds as needed
        REQUIRE(stats.throughput_per_sec > 10000);  // At least 10K/sec
        REQUIRE(stats.p99_us < 1000);  // P99 under 1ms
    }

    SECTION("complex record decode throughput") {
        // More complex record with multiple items
        std::vector<uint8_t> record = {
            0xFE, 0x80,        // FSPEC: I010, I140, I020, I040, I070, I090, I130
            0x01, 0x02,        // I010
            0x00, 0x10, 0x00,  // I140
            0x01,              // I020: Target Report Descriptor
            0x10, 0x20,        // I040: RHO, THETA (polar position)
            0x00, 0x10,        // I070: Mode-3/A
            0x00, 0x40,        // I090: Flight Level
            0x80, 0x00,        // I130: Primary subfield only (FSPEC + no data)
        };

        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            auto result = codec->decode(record);
            auto end = std::chrono::high_resolution_clock::now();

            // May or may not succeed depending on exact field format
            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("CAT048 Complex Decode (7 items)");

        REQUIRE(stats.throughput_per_sec > 5000);  // At least 5K/sec for complex
    }
}

// ============================================================================
// Encode Performance Tests
// ============================================================================

TEST_CASE("CAT048 encode performance", "[performance][encode]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("simple message encode throughput") {
        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            // Build message
            MessageBuilder builder(cat(48));
            builder.setDataSource(1, 2);
            builder.setField(di(140), "ToD", 128.0);

            auto msg_result = builder.build();
            REQUIRE(msg_result.has_value());

            auto start = std::chrono::high_resolution_clock::now();
            auto result = codec->encode(*msg_result);
            auto end = std::chrono::high_resolution_clock::now();

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("CAT048 Simple Encode (I010+I140)");

        REQUIRE(stats.throughput_per_sec > 5000);
    }
}

// ============================================================================
// Roundtrip Performance Tests
// ============================================================================

TEST_CASE("Encode-decode roundtrip performance", "[performance][roundtrip]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("full roundtrip throughput") {
        constexpr int iterations = 5000;
        std::vector<double> encode_latencies;
        std::vector<double> decode_latencies;
        std::vector<double> total_latencies;
        encode_latencies.reserve(iterations);
        decode_latencies.reserve(iterations);
        total_latencies.reserve(iterations);

        int successful = 0;
        for (int i = 0; i < iterations; ++i) {
            // Build a simple record directly (more reliable than MessageBuilder for perf test)
            std::vector<uint8_t> record = {
                0xC0,                                            // FSPEC: I010, I140
                static_cast<uint8_t>(i % 256),                   // SAC
                static_cast<uint8_t>((i + 1) % 256),             // SIC
                static_cast<uint8_t>((i >> 16) & 0xFF),          // ToD byte 1
                static_cast<uint8_t>((i >> 8) & 0xFF),           // ToD byte 2
                static_cast<uint8_t>(i & 0xFF)                   // ToD byte 3
            };

            auto total_start = std::chrono::high_resolution_clock::now();

            // Decode
            auto decode_start = std::chrono::high_resolution_clock::now();
            auto decode_result = codec->decode(record);
            auto decode_end = std::chrono::high_resolution_clock::now();

            if (!decode_result.has_value()) continue;

            // Encode
            auto encode_start = std::chrono::high_resolution_clock::now();
            auto encode_result = codec->encode(*decode_result);
            auto encode_end = std::chrono::high_resolution_clock::now();

            auto total_end = std::chrono::high_resolution_clock::now();

            if (!encode_result.has_value()) continue;

            successful++;
            decode_latencies.push_back(
                std::chrono::duration<double, std::micro>(decode_end - decode_start).count());
            encode_latencies.push_back(
                std::chrono::duration<double, std::micro>(encode_end - encode_start).count());
            total_latencies.push_back(
                std::chrono::duration<double, std::micro>(total_end - total_start).count());
        }

        auto encode_stats = TimingStats::compute(encode_latencies);
        auto decode_stats = TimingStats::compute(decode_latencies);
        auto total_stats = TimingStats::compute(total_latencies);

        encode_stats.print("Roundtrip - Encode Phase");
        decode_stats.print("Roundtrip - Decode Phase");
        total_stats.print("Roundtrip - Total");

        REQUIRE(successful > 0);
        REQUIRE(total_stats.throughput_per_sec > 2000);
    }
}

// ============================================================================
// BitReader/BitWriter Performance
// ============================================================================

TEST_CASE("BitReader performance", "[performance][bitreader]") {
    SECTION("sequential bit reads") {
        std::vector<uint8_t> data(1000, 0xAA);
        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            BitReader reader(data);

            auto start = std::chrono::high_resolution_clock::now();
            while (reader.remainingBits() >= 8) {
                [[maybe_unused]] auto val = reader.readBits(8);
            }
            auto end = std::chrono::high_resolution_clock::now();

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("BitReader (1000 bytes sequential)");

        // Calculate bytes per second
        double bytes_per_sec = (1000.0 * iterations * 1000000.0) / (stats.total_ms * 1000.0);
        std::cout << "  Bytes/sec: " << std::fixed << std::setprecision(0) << bytes_per_sec << "\n";
    }

    SECTION("mixed bit sizes") {
        std::vector<uint8_t> data(100, 0xFF);
        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            BitReader reader(data);

            auto start = std::chrono::high_resolution_clock::now();
            // Read various bit sizes
            while (reader.remainingBits() >= 16) {
                [[maybe_unused]] auto v1 = reader.readBits(1);
                [[maybe_unused]] auto v2 = reader.readBits(7);
                [[maybe_unused]] auto v3 = reader.readBits(4);
                [[maybe_unused]] auto v4 = reader.readBits(4);
            }
            auto end = std::chrono::high_resolution_clock::now();

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("BitReader (mixed bit sizes)");
    }
}

TEST_CASE("BitWriter performance", "[performance][bitwriter]") {
    SECTION("sequential bit writes") {
        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            BitWriter writer;

            auto start = std::chrono::high_resolution_clock::now();
            for (int j = 0; j < 1000; ++j) {
                writer.writeBits(0xAA, 8);
            }
            auto result = writer.finalize();
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(result.size() == 1000);

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("BitWriter (1000 bytes sequential)");
    }
}

// ============================================================================
// Frame Assembly Performance
// ============================================================================

TEST_CASE("FrameAssembler performance", "[performance][framing]") {
    SECTION("single frame extraction") {
        // Prepare a valid frame
        std::vector<uint8_t> frame = {
            0x30, 0x00, 0x09,  // CAT048, length 9
            0xC0,              // FSPEC
            0x01, 0x02,        // I010
            0x00, 0x10, 0x00   // I140
        };

        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            FrameAssembler assembler;

            auto start = std::chrono::high_resolution_clock::now();
            size_t count = assembler.feed(frame);
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(count == 1);

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("FrameAssembler (single frame)");

        REQUIRE(stats.throughput_per_sec > 50000);
    }

    SECTION("multiple frames in stream") {
        // Prepare multiple concatenated frames
        std::vector<uint8_t> stream;
        std::vector<uint8_t> single_frame = {
            0x30, 0x00, 0x09,
            0xC0,
            0x01, 0x02,
            0x00, 0x10, 0x00
        };

        for (int i = 0; i < 100; ++i) {
            stream.insert(stream.end(), single_frame.begin(), single_frame.end());
        }

        constexpr int iterations = 1000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            FrameAssembler assembler;

            auto start = std::chrono::high_resolution_clock::now();
            size_t count = assembler.feed(stream);
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(count == 100);

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("FrameAssembler (100 frames in stream)");

        // Calculate frames per second
        double frames_per_sec = (100.0 * iterations * 1000000.0) / (stats.total_ms * 1000.0);
        std::cout << "  Frames/sec: " << std::fixed << std::setprecision(0) << frames_per_sec << "\n";
    }

    SECTION("fragmented frame reassembly") {
        std::vector<uint8_t> frame = {
            0x30, 0x00, 0x09,
            0xC0,
            0x01, 0x02,
            0x00, 0x10, 0x00
        };

        constexpr int iterations = 10000;
        std::vector<double> latencies;
        latencies.reserve(iterations);

        for (int i = 0; i < iterations; ++i) {
            FrameAssembler assembler;

            auto start = std::chrono::high_resolution_clock::now();
            // Feed byte by byte
            size_t total_count = 0;
            for (size_t j = 0; j < frame.size(); ++j) {
                std::vector<uint8_t> single_byte = {frame[j]};
                total_count += assembler.feed(single_byte);
            }
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(total_count == 1);

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            latencies.push_back(us);
        }

        auto stats = TimingStats::compute(latencies);
        stats.print("FrameAssembler (byte-by-byte fragmented)");
    }
}

// ============================================================================
// Queue Performance
// ============================================================================

TEST_CASE("BoundedQueue performance", "[performance][queue]") {
    using namespace sentrix::queue;

    SECTION("push/pop throughput") {
        constexpr int queue_size = 10000;
        constexpr int iterations = queue_size;  // Match queue size to avoid overflow
        BoundedQueue<int> queue(queue_size, DropPolicy::Block);

        std::vector<double> push_latencies;
        std::vector<double> pop_latencies;
        push_latencies.reserve(iterations);
        pop_latencies.reserve(iterations);

        // Push all
        for (int i = 0; i < iterations; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            bool pushed = queue.tryPush(i);
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(pushed);

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            push_latencies.push_back(us);
        }

        // Pop all
        for (int i = 0; i < iterations; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            auto val = queue.tryPop();
            auto end = std::chrono::high_resolution_clock::now();

            REQUIRE(val.has_value());

            double us = std::chrono::duration<double, std::micro>(end - start).count();
            pop_latencies.push_back(us);
        }

        auto push_stats = TimingStats::compute(push_latencies);
        auto pop_stats = TimingStats::compute(pop_latencies);

        push_stats.print("BoundedQueue Push");
        pop_stats.print("BoundedQueue Pop");

        REQUIRE(push_stats.throughput_per_sec > 100000);  // 100K+ ops/sec (conservative)
        REQUIRE(pop_stats.throughput_per_sec > 100000);
    }

    SECTION("concurrent push/pop") {
        BoundedQueue<int> queue(1000, DropPolicy::Block);
        std::atomic<bool> done{false};
        std::atomic<int> consumed{0};

        auto producer_start = std::chrono::high_resolution_clock::now();

        // Producer thread
        std::thread producer([&]() {
            for (int i = 0; i < 100000; ++i) {
                queue.push(i);
            }
            done = true;
        });

        // Consumer thread
        std::thread consumer([&]() {
            while (!done || queue.size() > 0) {
                auto val = queue.popFor(std::chrono::milliseconds(10));
                if (val) consumed++;
            }
        });

        producer.join();
        consumer.join();

        auto producer_end = std::chrono::high_resolution_clock::now();

        double total_ms = std::chrono::duration<double, std::milli>(
            producer_end - producer_start).count();
        double throughput = (100000.0 * 1000.0) / total_ms;

        std::cout << "\n=== Concurrent Queue ===\n";
        std::cout << "  Produced: 100000\n";
        std::cout << "  Consumed: " << consumed.load() << "\n";
        std::cout << "  Time:     " << total_ms << " ms\n";
        std::cout << "  Throughput: " << throughput << " ops/sec\n";

        REQUIRE(consumed >= 99000);  // Allow some margin
    }
}

// ============================================================================
// Memory Allocation Tracking (Basic)
// ============================================================================

TEST_CASE("Memory usage estimation", "[performance][memory]") {
    SECTION("Message memory footprint") {
        // Estimate memory for different message sizes
        std::vector<size_t> sizes;

        for (int items = 1; items <= 20; ++items) {
            Message msg(cat(48));

            for (int i = 0; i < items; ++i) {
                ParsedDataItem item;
                item.number = di(10 + i);
                item.fields[fieldId("FIELD1")] = FieldValue(static_cast<uint64_t>(i));
                item.fields[fieldId("FIELD2")] = FieldValue(static_cast<double>(i));
                item.raw_data.resize(10, 0x00);
                msg.addItem(std::move(item));
            }

            // Rough estimation based on item count
            // Actual memory usage depends on implementation details
            sizes.push_back(items);
        }

        std::cout << "\n=== Message Memory Scaling ===\n";
        std::cout << "  Items vs relative size tracked\n";
    }

    SECTION("Queue memory with different capacities") {
        using namespace sentrix::queue;

        std::vector<std::pair<size_t, size_t>> capacity_vs_size;

        for (size_t cap : {100, 1000, 10000}) {
            BoundedQueue<std::vector<uint8_t>> queue(cap, DropPolicy::DropOldest);

            // Fill queue
            for (size_t i = 0; i < cap; ++i) {
                std::vector<uint8_t> data(100, 0x00);
                queue.tryPush(std::move(data));
            }

            // Estimated memory: cap * (100 bytes + vector overhead)
            size_t estimated = cap * (100 + sizeof(std::vector<uint8_t>));
            capacity_vs_size.emplace_back(cap, estimated);
        }

        std::cout << "\n=== Queue Memory Estimation ===\n";
        for (auto& [cap, size] : capacity_vs_size) {
            std::cout << "  Capacity " << cap << ": ~" << (size / 1024) << " KB\n";
        }
    }
}
