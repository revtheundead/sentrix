// SPDX-License-Identifier: MIT
// SENTRIX - Specification Loader

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sentrix::spec {

// ============================================================================
// SpecLoader
// ============================================================================

/// Main entry point for loading specifications
///
/// Supported spec file formats:
/// - JSON: {"categories": [...]}
/// - XML: <Asterix><Category>...</Category>...</Asterix>
///
/// A file containing a single category simply has one element in the array.
class SpecLoader {
public:
    // ========================================================================
    // Loading from files
    // ========================================================================

    /// Load all categories from a spec file (auto-detects format)
    [[nodiscard]] static Result<std::vector<SpecDocument>> loadFile(
        const std::filesystem::path& path
    );

    /// Load all categories from a spec file with explicit format
    [[nodiscard]] static Result<std::vector<SpecDocument>> loadFile(
        const std::filesystem::path& path,
        SpecFormat format
    );

    /// Load all categories from string content
    [[nodiscard]] static Result<std::vector<SpecDocument>> loadString(
        std::string_view content,
        SpecFormat format = SpecFormat::Auto
    );

    /// Load all specs from a directory
    /// @param dir Directory to scan
    /// @param recursive Whether to scan subdirectories
    /// @return Vector of successfully loaded specs (failures are skipped)
    [[nodiscard]] static Result<std::vector<SpecDocument>> loadDirectory(
        const std::filesystem::path& dir,
        bool recursive = true
    );

    // ========================================================================
    // Bundled specs (offline use)
    // ========================================================================

    /// Get a bundled spec by category and version
    [[nodiscard]] static Result<SpecDocument> getBundled(
        Category cat,
        Version version
    );

    /// Get the default bundled spec for a category (latest version)
    [[nodiscard]] static Result<SpecDocument> getBundled(Category cat);

    /// List all bundled specs
    [[nodiscard]] static std::vector<std::pair<Category, Version>> listBundled();

    /// Check if a bundled spec exists
    [[nodiscard]] static bool hasBundled(Category cat);
    [[nodiscard]] static bool hasBundled(Category cat, Version version);

    // ========================================================================
    // Creating codecs
    // ========================================================================

    /// Create a codec from a spec document
    [[nodiscard]] static Result<std::unique_ptr<codec::ICategoryCodec>> createCodec(
        const SpecDocument& spec
    );

    /// Create a codec with profile overrides applied
    [[nodiscard]] static Result<std::unique_ptr<codec::ICategoryCodec>> createCodec(
        const SpecDocument& base,
        const SpecOverrides& overrides
    );

    /// Create codecs for all specs in a vector
    [[nodiscard]] static Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> createCodecs(
        const std::vector<SpecDocument>& specs
    );

    // ========================================================================
    // Convenience: Load and create in one step
    // ========================================================================

    /// Load specs from file and create codecs for all categories
    [[nodiscard]] static Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> loadCodecs(
        const std::filesystem::path& path
    );

    /// Load specs from string and create codecs for all categories
    [[nodiscard]] static Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> loadCodecsFromString(
        std::string_view content,
        SpecFormat format = SpecFormat::Auto
    );

    // ========================================================================
    // Format detection
    // ========================================================================

    /// Detect format from content
    [[nodiscard]] static SpecFormat detectFormat(std::string_view content);

    /// Detect format from file path (by extension)
    [[nodiscard]] static SpecFormat detectFormatFromPath(
        const std::filesystem::path& path
    );

    // ========================================================================
    // Overrides
    // ========================================================================

    /// Load specification overrides from file
    [[nodiscard]] static Result<SpecOverrides> loadOverrides(
        const std::filesystem::path& path
    );

    /// Load specification overrides from string
    [[nodiscard]] static Result<SpecOverrides> loadOverridesFromString(
        std::string_view content
    );

    /// Apply overrides to a specification (creates a new document)
    [[nodiscard]] static Result<SpecDocument> applyOverrides(
        const SpecDocument& base,
        const SpecOverrides& overrides
    );
};

// ============================================================================
// Parser Interface (internal)
// ============================================================================

namespace detail {

/// Parse JSON format - expects {"categories": [...]}
[[nodiscard]] Result<std::vector<SpecDocument>> parseAsterixJson(std::string_view content);

/// Parse XML format - expects <Asterix><Category>...</Category>...</Asterix>
[[nodiscard]] Result<std::vector<SpecDocument>> parseAsterixXml(std::string_view content);

} // namespace detail

} // namespace sentrix::spec
