// SPDX-License-Identifier: MIT
// SENTRIX - Frame Parser Fuzzer
//
// Build with: clang++ -fsanitize=fuzzer,address -std=c++20 ...
// Run with: ./fuzz_frame_parser -max_len=65535 corpus/

#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/codec/fspec.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <cstdint>
#include <span>

using namespace sentrix;
using namespace sentrix::framing;
using namespace sentrix::codec;
using namespace sentrix::utils;

// Fuzz target for frame assembly
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;

    // Test FrameAssembler
    {
        FrameAssembler assembler;
        size_t frame_count = 0;

        assembler.setFrameCallback([&](DataBlock block) {
            // Verify block is valid
            (void)block.category();
            (void)block.length();
            (void)block.records();
            ++frame_count;
        });

        // Feed data in chunks to test reassembly
        std::span<const uint8_t> input(data, size);

        // Try feeding all at once
        assembler.feed(input);

        // Reset and try byte-by-byte
        assembler.reset();
        for (size_t i = 0; i < size; ++i) {
            assembler.feed(std::span(&data[i], 1));
        }

        // Reset and try random chunk sizes
        assembler.reset();
        size_t offset = 0;
        while (offset < size) {
            size_t chunk = (data[offset % size] % 64) + 1;
            chunk = std::min(chunk, size - offset);
            assembler.feed(std::span(data + offset, chunk));
            offset += chunk;
        }
    }

    // Test FSPEC parsing
    {
        auto result = Fspec::parse(std::span(data, size));
        if (result) {
            // If parsing succeeded, verify we can encode it back
            auto encoded = result->encode();

            // Verify encoded data is valid
            auto reparsed = Fspec::parse(encoded);
            if (reparsed) {
                // Verify roundtrip consistency
                assert(result->presentCount() == reparsed->presentCount());
            }
        }
    }

    // Test BitReader
    {
        BitReader reader(std::span(data, size));

        // Try various read operations
        while (!reader.atEnd()) {
            // Randomly choose operation based on remaining data
            uint8_t op = data[reader.bytePosition() % size] % 10;

            switch (op) {
                case 0:
                    reader.readBit();
                    break;
                case 1:
                    reader.readBits(4);
                    break;
                case 2:
                    reader.readBits(8);
                    break;
                case 3:
                    reader.readU8();
                    break;
                case 4:
                    reader.readU16();
                    break;
                case 5:
                    reader.readU24();
                    break;
                case 6:
                    reader.readU32();
                    break;
                case 7:
                    reader.readSignedBits(12);
                    break;
                case 8:
                    reader.readIA5String(2);
                    break;
                case 9:
                    reader.skipBits(3);
                    break;
            }
        }
    }

    // Test DataBlock creation
    {
        auto block = DataBlock::fromBytes(std::span(data, size));
        if (block) {
            // Valid block - verify accessors don't crash
            (void)block->category();
            (void)block->length();
            (void)block->records();
            (void)block->recordsLength();
            (void)block->isValid();
        }
    }

    return 0;
}

// Optional: Custom mutator for ASTERIX-aware fuzzing
extern "C" size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size,
                                          size_t max_size, unsigned int seed) {
    // Default mutator
    return 0;  // Let libFuzzer use default mutation
}
