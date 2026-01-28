// SPDX-License-Identifier: MIT
// SENTRIX - Bundled ASTERIX Specifications

#pragma once

#include <sentrix/core/types.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace sentrix::spec {

// ============================================================================
// Bundled Specification Entry
// ============================================================================

/// Represents a single embedded specification
struct BundledSpecEntry {
    Category category;
    Version version;
    std::string_view json_content;  // Embedded JSON string
    SpecFormat format;              // Format of the embedded content

    /// Parse the embedded content to a SpecDocument
    [[nodiscard]] Result<SpecDocument> parse() const;
};

// ============================================================================
// Bundled Specs Registry
// ============================================================================

/// Access to bundled ASTERIX specifications
///
/// These specifications are embedded in the binary at compile time,
/// allowing offline operation without external spec files.
class BundledSpecs {
public:
    /// Get all bundled specification entries
    [[nodiscard]] static std::span<const BundledSpecEntry> all();

    /// Find a bundled spec by category (returns latest version)
    [[nodiscard]] static const BundledSpecEntry* find(Category cat);

    /// Find a bundled spec by category and version
    [[nodiscard]] static const BundledSpecEntry* find(Category cat, Version version);

    /// Check if a bundled spec exists for a category
    [[nodiscard]] static bool has(Category cat);

    /// Check if a bundled spec exists for a specific version
    [[nodiscard]] static bool has(Category cat, Version version);

    /// List all available categories
    [[nodiscard]] static std::vector<Category> categories();

    /// List all versions for a category
    [[nodiscard]] static std::vector<Version> versions(Category cat);

    /// Get the latest version for a category
    [[nodiscard]] static std::optional<Version> latestVersion(Category cat);

private:
    BundledSpecs() = delete;  // Static-only class
};

// ============================================================================
// Registration Macro for Embedded Specs
// ============================================================================

/// Macro for registering an embedded specification
/// Usage in bundled spec source files:
///
/// SENTRIX_BUNDLED_SPEC(cat021_v2_6,
///     21,     // Category
///     2, 6,   // Version major, minor
///     R"json({ ... })json"  // JSON content
/// );
///
#define SENTRIX_BUNDLED_SPEC(name, cat_num, major_ver, minor_ver, content) \
    namespace sentrix::spec::bundled { \
    inline constexpr BundledSpecEntry name { \
        cat(cat_num), \
        Version{major_ver, minor_ver}, \
        content, \
        SpecFormat::AsterixJson \
    }; \
    }

/// Macro for registering an embedded XML specification
#define SENTRIX_BUNDLED_SPEC_XML(name, cat_num, major_ver, minor_ver, content) \
    namespace sentrix::spec::bundled { \
    inline constexpr BundledSpecEntry name { \
        cat(cat_num), \
        Version{major_ver, minor_ver}, \
        content, \
        SpecFormat::AsterixXml \
    }; \
    }

} // namespace sentrix::spec
