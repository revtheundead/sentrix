// SPDX-License-Identifier: MIT
// SENTRIX - Specification Validator

#pragma once

#include <sentrix/spec/spec_document.hpp>
#include <sentrix/core/error.hpp>
#include <string>
#include <vector>

namespace sentrix::spec {

/// Validation result containing any warnings or errors
struct ValidationResult {
    bool valid = true;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;

    /// Add an error (sets valid to false)
    void addError(std::string msg) {
        valid = false;
        errors.push_back(std::move(msg));
    }

    /// Add a warning
    void addWarning(std::string msg) {
        warnings.push_back(std::move(msg));
    }

    /// Check if there are any issues
    [[nodiscard]] bool hasIssues() const {
        return !warnings.empty() || !errors.empty();
    }
};

/// Validates ASTERIX specification documents
class SpecValidator {
public:
    /// Validate conditional dependencies in a specification
    /// Checks that:
    /// - Referenced items in conditions exist
    /// - Referenced items have lower FRN (are decoded before the dependent item)
    /// - Field paths in references are valid
    [[nodiscard]] static ValidationResult validateConditionalDependencies(
        const SpecDocument& spec);

    /// Validate data item definitions
    /// Checks that:
    /// - Compound items have non-empty subfields
    /// - Compound subfields (non-spare) have variations
    /// - Repetitive items have repeated_item defined
    /// - counter_bits is in valid range (0-64)
    /// - Element items have non-zero bit_size
    /// - Quantity LSB is non-zero and finite
    /// - Tables have values (warning if empty)
    /// - Field names are non-empty (warning if empty)
    [[nodiscard]] static ValidationResult validateItems(const SpecDocument& spec);

    /// Full validation of a specification document
    [[nodiscard]] static ValidationResult validate(const SpecDocument& spec);

private:
    /// Collect all field references from a condition
    [[nodiscard]] static std::vector<FieldReference> collectFieldReferences(
        const ItemCondition& condition);

    /// Validate a single item variation recursively
    static void validateVariation(const ItemVariation& var,
                                   const std::string& context,
                                   ValidationResult& result);

    /// Validate compound item structure
    static void validateCompoundItem(const ItemVariation& var,
                                      const std::string& context,
                                      ValidationResult& result);

    /// Validate repetitive item structure
    static void validateRepetitiveItem(const ItemVariation& var,
                                        const std::string& context,
                                        ValidationResult& result);

    /// Validate field content configuration
    static void validateFieldContent(const FieldContent& content,
                                      const std::string& context,
                                      ValidationResult& result);

    /// Validate field specification
    static void validateFieldSpec(const FieldSpec& field,
                                   const std::string& context,
                                   ValidationResult& result);
};

} // namespace sentrix::spec
