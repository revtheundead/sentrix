// SPDX-License-Identifier: MIT
// SENTRIX - Bundled ASTERIX Specifications Implementation

#include <sentrix/spec/bundled_specs.hpp>
#include <sentrix/spec/spec_loader.hpp>
#include <algorithm>

namespace sentrix::spec {

// ============================================================================
// Bundled Spec Entries
//
// Add embedded specs here. Each entry should be a BundledSpecEntry with:
// - category
// - version
// - json_content (the actual spec JSON as a string literal)
// - format (usually SpecFormat::AsterixJson)
//
// For large specs, use separate .inl files and #include them.
// ============================================================================

namespace {

// Placeholder: No specs bundled yet
// To bundle specs, either:
// 1. Add them inline here as raw string literals
// 2. Use the CMake embed script to generate .inl files
// 3. Download specs and add them to the specs/ directory

// Example of how to add a bundled spec:
//
// constexpr std::string_view cat021_v2_6_json = R"json({
//     "number": 21,
//     "edition": {"major": 2, "minor": 6},
//     "title": "ADS-B Target Reports",
//     "contents": {
//         "catalogue": [...],
//         "uap": {...}
//     }
// })json";
//
// Then add to kBundledSpecs array:
// { cat(21), {2, 6}, cat021_v2_6_json, SpecFormat::AsterixJson },

/// Array of all bundled specifications
/// Add new specs here or use generated include files
constexpr std::array<BundledSpecEntry, 0> kBundledSpecs = {{
    // Currently empty - add bundled specs here
    // Example:
    // { cat(21), {2, 6}, cat021_v2_6_json, SpecFormat::AsterixJson },
}};

} // anonymous namespace

// ============================================================================
// BundledSpecEntry Implementation
// ============================================================================

Result<SpecDocument> BundledSpecEntry::parse() const {
    auto result = SpecLoader::loadString(json_content, format);
    if (!result) {
        return std::unexpected(result.error());
    }
    if (result->empty()) {
        return std::unexpected(Error(ErrorCode::ParseError, "No categories in bundled spec"));
    }
    // Bundled specs contain a single category
    return std::move((*result)[0]);
}

// ============================================================================
// BundledSpecs Implementation
// ============================================================================

std::span<const BundledSpecEntry> BundledSpecs::all() {
    return kBundledSpecs;
}

const BundledSpecEntry* BundledSpecs::find(Category cat) {
    // Find latest version for this category
    const BundledSpecEntry* latest = nullptr;
    Version latest_version{0, 0};

    for (const auto& entry : kBundledSpecs) {
        if (entry.category == cat) {
            if (!latest || entry.version > latest_version) {
                latest = &entry;
                latest_version = entry.version;
            }
        }
    }

    return latest;
}

const BundledSpecEntry* BundledSpecs::find(Category cat, Version version) {
    for (const auto& entry : kBundledSpecs) {
        if (entry.category == cat && entry.version == version) {
            return &entry;
        }
    }
    return nullptr;
}

bool BundledSpecs::has(Category cat) {
    return find(cat) != nullptr;
}

bool BundledSpecs::has(Category cat, Version version) {
    return find(cat, version) != nullptr;
}

std::vector<Category> BundledSpecs::categories() {
    std::vector<Category> result;

    for (const auto& entry : kBundledSpecs) {
        if (std::find(result.begin(), result.end(), entry.category) == result.end()) {
            result.push_back(entry.category);
        }
    }

    // Sort by category number
    std::sort(result.begin(), result.end(),
              [](Category a, Category b) { return value(a) < value(b); });

    return result;
}

std::vector<Version> BundledSpecs::versions(Category cat) {
    std::vector<Version> result;

    for (const auto& entry : kBundledSpecs) {
        if (entry.category == cat) {
            result.push_back(entry.version);
        }
    }

    // Sort versions (latest first)
    std::sort(result.begin(), result.end(), std::greater<Version>());

    return result;
}

std::optional<Version> BundledSpecs::latestVersion(Category cat) {
    auto vers = versions(cat);
    if (vers.empty()) {
        return std::nullopt;
    }
    return vers.front();
}

} // namespace sentrix::spec
