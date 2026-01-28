// SPDX-License-Identifier: MIT
// SENTRIX - Specification Loader Implementation

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/bundled_specs.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <sstream>

namespace sentrix::spec {

// ============================================================================
// File I/O Helpers
// ============================================================================

namespace {

/// Read entire file into string
Result<std::string> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(Error(
            ErrorCode::FileNotFound,
            std::format("Failed to open file: {}", path.string())
        ));
    }

    std::ostringstream ss;
    ss << file.rdbuf();

    if (file.fail() && !file.eof()) {
        return std::unexpected(Error(
            ErrorCode::IoError,
            std::format("Failed to read file: {}", path.string())
        ));
    }

    return ss.str();
}

/// Trim whitespace from string_view
std::string_view trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

} // anonymous namespace

// ============================================================================
// Format Detection
// ============================================================================

SpecFormat SpecLoader::detectFormat(std::string_view content) {
    auto trimmed = trim(content);

    if (trimmed.empty()) {
        return SpecFormat::Auto;
    }

    // Check for JSON
    if (trimmed.front() == '{') {
        return SpecFormat::AsterixJson;
    }

    // Check for XML
    if (trimmed.front() == '<') {
        return SpecFormat::AsterixXml;
    }

    return SpecFormat::Auto;
}

SpecFormat SpecLoader::detectFormatFromPath(const std::filesystem::path& path) {
    auto ext = path.extension().string();

    // Convert to lowercase
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (ext == ".json") {
        return SpecFormat::AsterixJson;  // Will be refined by content detection
    }
    if (ext == ".xml") {
        return SpecFormat::AsterixXml;
    }

    return SpecFormat::Auto;
}

// ============================================================================
// Loading from Files
// ============================================================================

Result<std::vector<SpecDocument>> SpecLoader::loadFile(const std::filesystem::path& path) {
    return loadFile(path, SpecFormat::Auto);
}

Result<std::vector<SpecDocument>> SpecLoader::loadFile(
    const std::filesystem::path& path,
    SpecFormat format)
{
    auto content_result = readFile(path);
    if (!content_result) {
        return std::unexpected(content_result.error());
    }

    // Auto-detect format if needed
    if (format == SpecFormat::Auto) {
        format = detectFormatFromPath(path);
        if (format == SpecFormat::Auto || format == SpecFormat::AsterixJson) {
            // Need to check content for JSON files
            format = detectFormat(*content_result);
        }
    }

    auto result = loadString(*content_result, format);
    if (result) {
        // Set source path on all documents
        for (auto& doc : *result) {
            doc.source_path = path.string();
        }
    }

    return result;
}

Result<std::vector<SpecDocument>> SpecLoader::loadString(
    std::string_view content,
    SpecFormat format)
{
    // Auto-detect if needed
    if (format == SpecFormat::Auto) {
        format = detectFormat(content);
    }

    switch (format) {
        case SpecFormat::AsterixJson:
            return detail::parseAsterixJson(content);

        case SpecFormat::AsterixXml:
            return detail::parseAsterixXml(content);

        case SpecFormat::Auto:
            return std::unexpected(Error(
                ErrorCode::ParseError,
                "Unable to detect specification format"
            ));
    }

    return std::unexpected(Error(
        ErrorCode::ParseError,
        "Unknown specification format"
    ));
}

Result<std::vector<SpecDocument>> SpecLoader::loadDirectory(
    const std::filesystem::path& dir,
    bool recursive)
{
    if (!std::filesystem::exists(dir)) {
        return std::unexpected(Error(
            ErrorCode::FileNotFound,
            std::format("Directory not found: {}", dir.string())
        ));
    }

    if (!std::filesystem::is_directory(dir)) {
        return std::unexpected(Error(
            ErrorCode::InvalidArgument,
            std::format("Not a directory: {}", dir.string())
        ));
    }

    std::vector<SpecDocument> docs;

    auto process_entry = [&docs](const std::filesystem::path& path) {
        auto ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (ext == ".json" || ext == ".xml") {
            auto result = loadFile(path);
            if (result) {
                for (auto& doc : *result) {
                    docs.push_back(std::move(doc));
                }
            }
            // Skip failures silently
        }
    };

    if (recursive) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
            if (entry.is_regular_file()) {
                process_entry(entry.path());
            }
        }
    } else {
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (entry.is_regular_file()) {
                process_entry(entry.path());
            }
        }
    }

    return docs;
}

// ============================================================================
// Bundled Specs
// ============================================================================

Result<SpecDocument> SpecLoader::getBundled(Category cat, Version version) {
    const auto* entry = BundledSpecs::find(cat, version);
    if (!entry) {
        return std::unexpected(Error(
            ErrorCode::NotFound,
            std::format("No bundled spec for CAT{} v{}.{}",
                        value(cat), version.major, version.minor)
        ));
    }
    return entry->parse();
}

Result<SpecDocument> SpecLoader::getBundled(Category cat) {
    const auto* entry = BundledSpecs::find(cat);
    if (!entry) {
        return std::unexpected(Error(
            ErrorCode::NotFound,
            std::format("No bundled spec for CAT{}", value(cat))
        ));
    }
    return entry->parse();
}

std::vector<std::pair<Category, Version>> SpecLoader::listBundled() {
    std::vector<std::pair<Category, Version>> result;
    for (const auto& entry : BundledSpecs::all()) {
        result.emplace_back(entry.category, entry.version);
    }
    return result;
}

bool SpecLoader::hasBundled(Category cat) {
    return BundledSpecs::has(cat);
}

bool SpecLoader::hasBundled(Category cat, Version version) {
    return BundledSpecs::has(cat, version);
}

// ============================================================================
// Creating Codecs
// ============================================================================

Result<std::unique_ptr<codec::ICategoryCodec>> SpecLoader::createCodec(
    const SpecDocument& spec)
{
    try {
        auto codec = std::make_unique<GenericCodec>(spec.clone());
        return codec;
    } catch (const std::exception& e) {
        return std::unexpected(Error(
            ErrorCode::InvalidArgument,
            std::format("Failed to create codec: {}", e.what())
        ));
    }
}

Result<std::unique_ptr<codec::ICategoryCodec>> SpecLoader::createCodec(
    const SpecDocument& base,
    const SpecOverrides& overrides)
{
    // Apply overrides
    auto result = applyOverrides(base, overrides);
    if (!result) {
        return std::unexpected(result.error());
    }

    return createCodec(*result);
}

Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> SpecLoader::createCodecs(
    const std::vector<SpecDocument>& specs)
{
    std::vector<std::unique_ptr<codec::ICategoryCodec>> codecs;
    codecs.reserve(specs.size());

    for (const auto& spec : specs) {
        auto codec_result = createCodec(spec);
        if (!codec_result) {
            return std::unexpected(codec_result.error());
        }
        codecs.push_back(std::move(*codec_result));
    }

    return codecs;
}

// ============================================================================
// Convenience Methods
// ============================================================================

Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> SpecLoader::loadCodecs(
    const std::filesystem::path& path)
{
    auto spec_result = loadFile(path);
    if (!spec_result) {
        return std::unexpected(spec_result.error());
    }

    return createCodecs(*spec_result);
}

Result<std::vector<std::unique_ptr<codec::ICategoryCodec>>> SpecLoader::loadCodecsFromString(
    std::string_view content,
    SpecFormat format)
{
    auto spec_result = loadString(content, format);
    if (!spec_result) {
        return std::unexpected(spec_result.error());
    }

    return createCodecs(*spec_result);
}

// ============================================================================
// Overrides
// ============================================================================

Result<SpecOverrides> SpecLoader::loadOverrides(const std::filesystem::path& /*path*/) {
    return std::unexpected(Error(
        ErrorCode::NotImplemented,
        "Overrides loading not yet implemented"
    ));
}

Result<SpecOverrides> SpecLoader::loadOverridesFromString(std::string_view /*content*/) {
    return std::unexpected(Error(
        ErrorCode::NotImplemented,
        "Overrides loading not yet implemented"
    ));
}

Result<SpecDocument> SpecLoader::applyOverrides(
    const SpecDocument& base,
    const SpecOverrides& overrides)
{
    // Create a copy of the base document
    auto doc = base.clone();

    // Apply disabled items
    for (uint16_t item_num : overrides.disabled_items) {
        doc.items.erase(item_num);

        // Remove from UAP
        doc.uap.erase(
            std::remove_if(doc.uap.begin(), doc.uap.end(),
                           [item_num](const UapEntry& e) {
                               return e.item.has_value() && *e.item == item_num;
                           }),
            doc.uap.end()
        );
    }

    // Apply item overrides
    for (const auto& override : overrides.overrides) {
        auto it = doc.items.find(override.item_number);
        if (it == doc.items.end()) {
            continue;
        }

        switch (override.action) {
            case ItemOverride::Action::Disable:
                doc.items.erase(it);
                break;

            case ItemOverride::Action::Replace:
            case ItemOverride::Action::Modify:
                if (override.new_name.has_value()) {
                    it->second.name = *override.new_name;
                }
                if (override.new_variation) {
                    it->second.variation = override.new_variation->clone();
                }
                break;
        }
    }

    // Apply additions
    for (const auto& addition : overrides.additions) {
        auto item_copy = addition.item.clone();
        uint16_t num = item_copy.number;
        doc.items.emplace(num, std::move(item_copy));
        doc.uap.emplace_back(addition.frn, num);
    }

    return doc;
}

} // namespace sentrix::spec
