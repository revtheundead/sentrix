# Performance Tuning

This guide covers optimizing SENTRIX for high-throughput scenarios, including queue tuning and benchmarking.

## Performance Characteristics

### Typical Performance

| Metric | Single-Peer Mode | Multi-Peer Mode |
|--------|------------------|-----------------|
| Decode throughput | ~100K msg/sec | ~100K+ msg/sec per peer |
| Encode throughput | ~100K msg/sec | ~100K+ msg/sec per peer |
| Message latency | ~10-50 μs | ~10-50 μs |
| Memory per message | ~200-500 bytes | ~200-500 bytes |

*Actual performance depends on message complexity, hardware, and configuration.*

### Latency vs Throughput Tradeoff

- **Lower latency:** Small queues, TCP_NODELAY
- **Higher throughput:** Large queues, larger buffers, multi-peer mode

## Processing Model

### Single-Peer Mode

Messages are decoded sequentially on a single thread.

**Characteristics:**
- Global message ordering preserved
- Predictable, consistent latency
- ~100K messages/second throughput
- Lower CPU usage

**Best for:**
- Simple point-to-point connections
- When message order matters globally
- Low-latency requirements

### Multi-Peer Mode (Recommended for High Throughput)

In multi-peer mode, each peer has its own dedicated worker thread.

```cpp
config.peers = {
    {.name = "radar-1", .host = "192.168.1.100", .port = 8600},
    {.name = "radar-2", .host = "192.168.1.101", .port = 8600},
    {.name = "radar-3", .host = "192.168.1.102", .port = 8600}
};
```

**Characteristics:**
- Per-peer ordering preserved (messages from same peer stay ordered)
- Natural parallelism (one worker per peer)
- Scales with number of peers
- No complex routing configuration needed

**Best for:**
- High message rates
- Multiple data sources
- When per-peer ordering is sufficient

## Queue Tuning

### Receive Queue

Buffers decoded messages before your application processes them.

```cpp
// Default: 32768 messages
config.receive_queue_capacity = 32768;

// High-throughput: larger queue
config.receive_queue_capacity = 131072;  // 128K messages

// Low-latency: smaller queue (messages wait less)
config.receive_queue_capacity = 4096;
```

### Transmit Queue

Buffers messages waiting to be encoded and sent.

```cpp
// Default: 8192 messages
config.transmit_queue_capacity = 8192;

// High send rate
config.transmit_queue_capacity = 32768;
```

### Drop Policies

What happens when a queue is full:

```cpp
// Drop oldest message to make room (default)
// Good for: Real-time processing where fresh data matters
config.drop_policy = sentrix::queue::DropPolicy::DropOldest;

// Reject new message
// Good for: When all messages must be processed
config.drop_policy = sentrix::queue::DropPolicy::DropNewest;
```

### Monitoring Queue Depth

```cpp
void monitorQueues(sentrix::Transceiver& t) {
    auto rxStats = t.receiveQueueStats();
    auto rxCapacity = t.config().receive_queue_capacity;
    double rxUtilization = static_cast<double>(rxStats.current_size) / rxCapacity;

    if (rxUtilization > 0.8) {
        LOG_WARN("RX queue at {}% - processing may be too slow",
                 static_cast<int>(rxUtilization * 100));
    }

    auto stats = t.stats();
    if (stats.messages_dropped > 0) {
        LOG_ERROR("Dropped {} messages - increase queue or process faster",
                  stats.messages_dropped);
    }
}
```

## Buffer Sizing

### TCP Buffers

Larger buffers improve throughput but increase latency and memory:

```cpp
auto tcpConfig = config.toTcpConfig();

// High throughput
tcpConfig.receive_buffer_size = 262144;  // 256 KB
tcpConfig.send_buffer_size = 262144;

// Low latency
tcpConfig.receive_buffer_size = 16384;   // 16 KB
tcpConfig.send_buffer_size = 16384;

// Memory constrained
tcpConfig.receive_buffer_size = 8192;    // 8 KB
tcpConfig.send_buffer_size = 8192;
```

### Impact on Throughput

| Buffer Size | Typical Throughput | Memory Usage | Latency |
|-------------|-------------------|--------------|---------|
| 8 KB | Lower | Minimal | Lower |
| 64 KB (default) | Good | Moderate | Moderate |
| 256 KB | Higher | Higher | Higher |
| 1 MB | Highest | High | Highest |

## Batch Processing

### Batch Receive

Process multiple messages at once for efficiency:

```cpp
// Process up to 100 messages, wait up to 50ms
auto messages = transceiver.receiveBatch(100, std::chrono::milliseconds(50));

for (auto& msg : messages) {
    process(msg);
}
```

Benefits:
- Reduced lock contention
- Better cache utilization
- Lower per-message overhead

### Optimal Batch Size

| Scenario | Recommended Batch Size |
|----------|----------------------|
| Low latency | 1-10 |
| Balanced | 50-100 |
| High throughput | 100-500 |

## Benchmarking

### Using the Simulator

SENTRIX includes a stress test simulator for benchmarking and validation. See [Simulator](simulator.md) for full documentation.

```bash
# Basic benchmark
./sim/sentrix_simulator --rate 10000 --count 100000

# Test against remote endpoint
./sim/sentrix_simulator --host 192.168.1.100 --port 8600 --rate 5000
```

### Interpreting Metrics

```cpp
auto stats = transceiver.stats();

// Messages per second
auto duration = std::chrono::steady_clock::now() - stats.start_time;
auto seconds = std::chrono::duration<double>(duration).count();
double msgPerSec = stats.messages_received / seconds;

std::cout << "Throughput: " << msgPerSec << " msg/sec\n";
std::cout << "Total received: " << stats.messages_received << "\n";
std::cout << "Dropped: " << stats.messages_dropped << "\n";
std::cout << "Decode errors: " << stats.decode_errors << "\n";

// Drop rate
double dropRate = static_cast<double>(stats.messages_dropped) /
                  (stats.messages_received + stats.messages_dropped);
std::cout << "Drop rate: " << (dropRate * 100) << "%\n";
```

### Profiling Tips

1. **Establish baseline:** Measure with default settings first
2. **Change one thing:** Modify one parameter at a time
3. **Measure impact:** Run same test after each change
4. **Watch for bottlenecks:**
   - Queue depth growing = processing too slow
   - Drops = queue too small or processing too slow
   - CPU at 100% = use multi-peer mode or faster processing

## Best Practices

### Profile Before Optimizing

```cpp
// Don't guess - measure!
auto startStats = transceiver.stats();
auto startTime = std::chrono::steady_clock::now();

// Run workload...

auto endStats = transceiver.stats();
auto endTime = std::chrono::steady_clock::now();

// Analyze
auto elapsed = std::chrono::duration<double>(endTime - startTime).count();
auto processed = endStats.messages_received - startStats.messages_received;
auto dropped = endStats.messages_dropped - startStats.messages_dropped;

std::cout << "Processed: " << (processed / elapsed) << " msg/sec\n";
std::cout << "Dropped: " << dropped << "\n";
```

### Balance Memory vs Throughput

```cpp
// Calculate memory usage
size_t queueMemory = config.receive_queue_capacity * sizeof(Message) +
                     config.transmit_queue_capacity * sizeof(Message);
size_t bufferMemory = tcpConfig.receive_buffer_size + tcpConfig.send_buffer_size;

std::cout << "Estimated memory: " << (queueMemory + bufferMemory) / 1024 << " KB\n";
```

### Monitor in Production

```cpp
class PerformanceMonitor {
    sentrix::Transceiver& transceiver_;
    std::chrono::steady_clock::time_point lastCheck_;
    uint64_t lastReceived_ = 0;

public:
    void check() {
        auto now = std::chrono::steady_clock::now();
        auto stats = transceiver_.stats();

        auto elapsed = std::chrono::duration<double>(now - lastCheck_).count();
        auto received = stats.messages_received - lastReceived_;

        double rate = received / elapsed;
        auto rxStats = transceiver_.receiveQueueStats();
        auto rxCapacity = transceiver_.config().receive_queue_capacity;
        double queueUtil = static_cast<double>(rxStats.current_size) / rxCapacity;

        // Alert on anomalies
        if (rate < expectedMinRate_) {
            alert("Low message rate: " + std::to_string(rate) + " msg/sec");
        }
        if (queueUtil > 0.9) {
            alert("Queue near full: " + std::to_string(queueUtil * 100) + "%");
        }
        if (stats.messages_dropped > lastDropped_) {
            alert("Messages dropped!");
        }

        lastCheck_ = now;
        lastReceived_ = stats.messages_received;
    }
};
```

## Common Pitfalls

### Too Small Queues Causing Drops

```cpp
// Problem: Queue too small for burst traffic
config.receive_queue_capacity = 100;  // Too small!

// Messages dropped during bursts
// Solution: Size queue for expected burst
config.receive_queue_capacity = maxBurstSize * 2;
```

### Blocking in Handlers

```cpp
// Problem: Slow handler blocks processing
void onMessage(const Message& msg) override {
    database.save(msg);  // Slow I/O!
    // All processing waits for this
}

// Solution: Async processing
void onMessage(const Message& msg) override {
    workQueue_.push(msg);  // Fast, non-blocking
}

void workerThread() {
    while (running_) {
        auto msg = workQueue_.pop();
        database.save(msg);  // Slow I/O in separate thread
    }
}
```

## See Also

- [Simulator](simulator.md) - Stress testing and benchmarking tool
- [Transceiver](transceiver.md) - Receiving and sending messages
- [Configuration](configuration.md) - All configuration options
- [Architecture](architecture.md) - Understanding the data flow
