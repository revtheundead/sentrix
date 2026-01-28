// SPDX-License-Identifier: MIT
// SENTRIX - Error Handling

#pragma once

#include <sentrix/core/types.hpp>
#include <chrono>
#include <expected>
#include <source_location>
#include <string>
#include <string_view>

namespace sentrix {

// ============================================================================
// Error Codes
// ============================================================================

enum class ErrorCode {
    // Success (not really an error)
    Ok = 0,

    // Connection errors (100-199)
    ConnectionRefused = 100,
    ConnectionTimeout = 101,
    ConnectionReset = 102,
    ConnectionClosed = 103,
    HostNotFound = 104,
    NetworkUnreachable = 105,
    SocketError = 106,

    // Protocol errors (200-299)
    InvalidFrameLength = 200,
    InvalidCategory = 201,
    MalformedFspec = 202,
    UnknownDataItem = 203,
    InvalidDataItemLength = 204,
    FrameTooShort = 205,
    FrameTooLong = 206,
    RecordTooShort = 207,

    // Data errors (300-399)
    InvalidFieldValue = 300,
    BufferUnderrun = 301,
    BufferOverrun = 302,
    ValueOutOfRange = 303,
    MissingRequiredField = 304,
    EncodingFailed = 305,
    DecodingFailed = 306,

    // Internal errors (400-499)
    QueueFull = 400,
    QueueEmpty = 401,
    CodecNotRegistered = 402,
    InvalidState = 403,
    InternalError = 404,
    NotImplemented = 405,
    InvalidArgument = 406,
    Timeout = 407,

    // Configuration errors (500-599)
    InvalidConfiguration = 500,
    MissingConfiguration = 501,

    // File/IO errors (600-699)
    FileNotFound = 600,
    IoError = 601,
    ParseError = 602,
    NotFound = 603,
    UnexpectedEndOfData = 604
};

// ============================================================================
// Error Severity
// ============================================================================

enum class ErrorSeverity {
    Debug,      // Diagnostic information
    Info,       // Informational (not really an error)
    Warning,    // Recoverable issue
    Error,      // Operation failed but system continues
    Critical,   // Serious issue, degraded operation
    Fatal       // Unrecoverable, system should stop
};

// ============================================================================
// Error Class
// ============================================================================

class Error {
public:
    Error() = default;

    Error(ErrorCode code,
          std::string message,
          std::source_location location = std::source_location::current())
        : code_(code)
        , message_(std::move(message))
        , location_(location)
        , timestamp_(std::chrono::system_clock::now()) {}

    // Static factory methods for common errors
    static Error connectionFailed(std::string_view detail,
                                  std::source_location loc = std::source_location::current());
    static Error protocolError(std::string_view detail,
                               std::source_location loc = std::source_location::current());
    static Error parseError(std::string_view detail,
                            std::source_location loc = std::source_location::current());
    static Error timeout(std::string_view detail,
                         std::source_location loc = std::source_location::current());
    static Error internal(std::string_view detail,
                          std::source_location loc = std::source_location::current());

    // Accessors
    [[nodiscard]] ErrorCode code() const noexcept { return code_; }
    [[nodiscard]] const std::string& message() const noexcept { return message_; }
    [[nodiscard]] const std::source_location& location() const noexcept { return location_; }
    [[nodiscard]] Timestamp timestamp() const noexcept { return timestamp_; }

    // Derived properties
    [[nodiscard]] ErrorSeverity severity() const noexcept;
    [[nodiscard]] bool isRecoverable() const noexcept;
    [[nodiscard]] bool isConnectionError() const noexcept;
    [[nodiscard]] bool isProtocolError() const noexcept;
    [[nodiscard]] bool isDataError() const noexcept;

    // Formatting
    [[nodiscard]] std::string format() const;
    [[nodiscard]] std::string formatShort() const;

    // Code to string conversion
    [[nodiscard]] static std::string_view codeToString(ErrorCode code) noexcept;
    [[nodiscard]] static std::string_view severityToString(ErrorSeverity sev) noexcept;

    // Comparison
    [[nodiscard]] bool operator==(const Error& other) const noexcept {
        return code_ == other.code_;
    }

    // Allow implicit bool conversion (true = has error)
    [[nodiscard]] explicit operator bool() const noexcept {
        return code_ != ErrorCode::Ok;
    }

private:
    ErrorCode code_ = ErrorCode::Ok;
    std::string message_;
    std::source_location location_;
    Timestamp timestamp_;
};

// ============================================================================
// Result Type (std::expected wrapper)
// ============================================================================

template<typename T>
using Result = std::expected<T, Error>;

// Void result
using VoidResult = std::expected<void, Error>;

// ============================================================================
// Convenience Macros and Helpers
// ============================================================================

// Create an error with current source location
#define SENTRIX_ERROR(code, msg) \
    ::sentrix::Error(code, msg, std::source_location::current())

// ============================================================================
// SENTRIX_TRY: Early return if result is error
//
// Usage:
//   Result<int> getValue();
//   Result<void> process() {
//       int value = SENTRIX_TRY(getValue());
//       // use value...
//       return {};
//   }
//
// Platform compatibility:
// - GCC/Clang: Uses statement expressions (GNU extension) for expression-like syntax
// - MSVC: Uses helper macro pattern requiring a separate variable declaration
//
// For MSVC, use SENTRIX_TRY_ASSIGN instead:
//   SENTRIX_TRY_ASSIGN(int, value, getValue());
// ============================================================================

#if defined(__GNUC__) || defined(__clang__)
    // GCC/Clang: Statement expression allows using as an expression
    #define SENTRIX_TRY(expr) \
        ({ \
            auto&& _result = (expr); \
            if (!_result) { \
                return std::unexpected(_result.error()); \
            } \
            std::move(*_result); \
        })
#else
    // MSVC: No statement expressions, macro cannot return a value.
    // This version only works for Result<void> or when you don't need the value.
    // For Result<T> where you need the value, use SENTRIX_TRY_ASSIGN instead.
    #define SENTRIX_TRY(expr) \
        do { \
            auto&& _sentrix_result_ = (expr); \
            if (!_sentrix_result_) { \
                return std::unexpected(_sentrix_result_.error()); \
            } \
        } while(0)
#endif

// SENTRIX_TRY_ASSIGN: Cross-platform version that assigns to a variable
// Works on all compilers including MSVC
//
// Usage:
//   SENTRIX_TRY_ASSIGN(int, value, getValue());
//   // value is now available
//
#define SENTRIX_TRY_ASSIGN(type, var, expr) \
    auto _sentrix_try_##var = (expr); \
    if (!_sentrix_try_##var) { \
        return std::unexpected(_sentrix_try_##var.error()); \
    } \
    type var = std::move(*_sentrix_try_##var)

// Check condition and return error if false
#define SENTRIX_ENSURE(cond, code, msg) \
    do { \
        if (!(cond)) { \
            return std::unexpected(SENTRIX_ERROR(code, msg)); \
        } \
    } while(0)

// ============================================================================
// Error Context (for error chains)
// ============================================================================

class ErrorContext {
public:
    ErrorContext& add(std::string_view context) {
        contexts_.emplace_back(context);
        return *this;
    }

    [[nodiscard]] Error wrap(Error base) const;
    [[nodiscard]] std::string formatContexts() const;

private:
    std::vector<std::string> contexts_;
};

// ============================================================================
// Exception wrapper (for truly exceptional cases)
// ============================================================================

class SentrixException : public std::exception {
public:
    explicit SentrixException(Error error)
        : error_(std::move(error))
        , what_(error_.format()) {}

    [[nodiscard]] const char* what() const noexcept override {
        return what_.c_str();
    }

    [[nodiscard]] const Error& error() const noexcept { return error_; }

private:
    Error error_;
    std::string what_;
};

} // namespace sentrix
