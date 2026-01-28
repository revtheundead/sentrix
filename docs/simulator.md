# SENTRIX Simulator

The SENTRIX simulator (`sim/sentrix_simulator`) is a comprehensive testing tool for stress testing, benchmarking, and validating ASTERIX message handling. It can generate realistic traffic patterns, inject failures, and verify end-to-end message integrity.

## Quick Start

```bash
# Basic test with default settings (10 msg/s, all built-in categories)
./sim/sentrix_simulator

# Higher throughput test
./sim/sentrix_simulator --rate 1000

# Test with a specific number of messages
./sim/sentrix_simulator --rate 500 --count 10000

# Connect to a remote endpoint
./sim/sentrix_simulator --host 192.168.1.100 --port 8600
```

## What It Does

The simulator runs two components:

1. **Server** - Generates and sends ASTERIX messages over TCP
2. **Client** - Receives messages using a SENTRIX transceiver and verifies them

By default, both run together for self-contained testing. You can run them separately with `--server-only` or `--client-only` to test against external systems.

## Command-Line Options

### Network

| Option | Default | Description |
|--------|---------|-------------|
| `--host <addr>` | 127.0.0.1 | Target host address |
| `--port <port>` | 18600 | TCP port |
| `--server-only` | - | Run only the message generator server |
| `--client-only` | - | Run only the receiving client |

### Message Generation

| Option | Default | Description |
|--------|---------|-------------|
| `--rate <n>` | 10 | Messages per second |
| `--count <n>` | 0 | Total messages (0 = unlimited) |
| `--seed <n>` | random | Random seed for reproducible tests |
| `--cat007 <w>` | 0.25 | CAT007 weight (relative frequency) |
| `--cat021 <w>` | 0.25 | CAT021 weight |
| `--cat048 <w>` | 0.25 | CAT048 weight |
| `--cat253 <w>` | 0.25 | CAT253 weight |

### Failure Injection

| Option | Default | Description |
|--------|---------|-------------|
| `--happy-path` | - | Disable all failure injection |
| `--drop-rate <r>` | 0.0 | Connection drop rate (0.0-1.0) |
| `--truncate-rate <r>` | 0.0 | Message truncation rate |
| `--corrupt-rate <r>` | 0.0 | Data corruption rate |
| `--invalid-cat <r>` | 0.0 | Invalid category rate |
| `--invalid-len <r>` | 0.0 | Invalid length field rate |

### Preset Scenarios

Instead of setting individual failure rates, use a preset:

```bash
./sim/sentrix_simulator --scenario happy     # No failures
./sim/sentrix_simulator --scenario unstable  # Occasional connection drops
./sim/sentrix_simulator --scenario noisy     # Some corrupted/invalid data
./sim/sentrix_simulator --scenario chaos     # All failure types enabled
```

### Custom Spec Files

Test with your own ASTERIX specifications:

| Option | Description |
|--------|-------------|
| `--spec <file>` | Load spec from JSON or XML file |
| `--spec-format <fmt>` | Format: `auto`, `json`, `xml`, `sentrix` |
| `--spec-weight <w>` | Weight for custom spec messages |
| `--spec-all` | Use ALL categories from spec file |
| `--spec-categories <list>` | Comma-separated category filter (e.g., `1,21,48`) |

```bash
# Test with a custom category
./sim/sentrix_simulator --spec mycat.json --spec-weight 1.0 --cat048 0

# Test with all categories from an extensive spec
./sim/sentrix_simulator --spec extensive_categories.json --spec-all

# Test specific categories from a spec
./sim/sentrix_simulator --spec extensive_categories.xml --spec-all --spec-categories 1,48,62
```

### Other Options

| Option | Description |
|--------|-------------|
| `--no-verify` | Disable integrity verification |
| `--verbose` | Enable detailed logging |
| `--help` | Show help message |

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      sentrix_simulator                          │
├─────────────────────────────────┬───────────────────────────────┤
│           TestServer            │          TestClient           │
│  ┌─────────────────────────┐    │    ┌─────────────────────┐    │
│  │    MessageGenerator     │    │    │     Transceiver     │    │
│  │  - CAT007, 021, 048...  │    │    │  - Receives frames  │    │
│  │  - Complexity levels    │────┼───>│  - Decodes messages │    │
│  │  - Random field values  │ TCP│    │  - Tracks stats     │    │
│  └─────────────────────────┘    │    └─────────────────────┘    │
│  ┌─────────────────────────┐    │    ┌─────────────────────┐    │
│  │    FailureInjector      │    │    │   TestHandler       │    │
│  │  - Truncation           │    │    │  - Verifies msgs    │    │
│  │  - Corruption           │    │    │  - Records latency  │    │
│  │  - Invalid headers      │    │    │  - Counts errors    │    │
│  └─────────────────────────┘    │    └─────────────────────┘    │
└─────────────────────────────────┴───────────────────────────────┘
                                  │
                                  v
                    ┌─────────────────────────┐
                    │   PerformanceMetrics    │
                    │  - Throughput tracking  │
                    │  - Latency percentiles  │
                    │  - Memory monitoring    │
                    └─────────────────────────┘
```

### Key Components

**MessageGenerator** - Creates realistic ASTERIX messages with randomized but valid field values. Supports three complexity levels:
- *Simple*: Mandatory fields only
- *Complex*: Additional optional fields
- *VeryComplex*: Compound items, repetitive items, edge cases

**FailureInjector** - Optionally corrupts messages to test error handling:
- Message truncation (breaks stream framing)
- Byte corruption (causes decode errors)
- Invalid category numbers
- Invalid length fields (breaks framing)

**MessageVerificationQueue** - Tracks sent messages and verifies received messages match. Uses sequence numbers embedded in each message's SAC/SIC fields.

**PerformanceMetrics** - Collects throughput, latency percentiles (p50, p90, p95, p99), and memory usage statistics.

## Interpreting Output

The simulator prints periodic status updates:

```
[STATUS] 10.0s | Sent: 5000 | Recv: 4998 | Rate: 500.2/s | Queue: 12 | Drops: 0
[STATUS] 20.0s | Sent: 10000 | Recv: 9996 | Rate: 499.8/s | Queue: 8 | Drops: 0
```

At completion, it prints detailed statistics:

```
============================================
  Test Results
============================================

Messages:
  Sent:     10000
  Received: 9998
  Verified: 9998 (100.0%)
  Errors:   2

Throughput:
  Target:   500 msg/s
  Actual:   499.9 msg/s

Latency (end-to-end):
  Min:      0.12 ms
  Median:   0.45 ms
  p95:      1.23 ms
  p99:      2.87 ms
  Max:      5.42 ms

Memory:
  Peak RSS: 24.5 MB
```

## Use Cases

### Benchmarking

Measure maximum throughput the system can handle:

```bash
# Start with a high rate, observe when drops occur
./sim/sentrix_simulator --rate 50000 --count 100000
```

### Stress Testing

Run extended tests to find memory leaks or stability issues:

```bash
# Run for a long time at moderate rate
./sim/sentrix_simulator --rate 1000 --count 0  # Ctrl+C to stop
```

### Error Handling Validation

Verify your application handles malformed data gracefully:

```bash
./sim/sentrix_simulator --scenario chaos --rate 100
```

### Reproducible Testing

Use a fixed seed for deterministic test runs:

```bash
./sim/sentrix_simulator --seed 12345 --count 1000
```

### Testing Custom Categories

Validate your custom ASTERIX specifications:

```bash
./sim/sentrix_simulator --spec my_custom_cat.json --spec-weight 1.0 \
    --cat007 0 --cat021 0 --cat048 0 --cat253 0
```

## See Also

- [Performance Tuning](performance.md) - Optimizing transceiver performance
- [Codecs](codecs.md) - Custom codec development
- [XML Specification Format](spec-format-xml.md) - Writing custom specs in XML
- [JSON Specification Format](spec-format-json.md) - Writing custom specs in JSON
- [Configuration](configuration.md) - Transceiver configuration options
