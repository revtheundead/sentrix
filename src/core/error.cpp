// SPDX-License-Identifier: MIT
// SENTRIX - Error Implementation

#include <sentrix/core/error.hpp>
#include <format>
#include <sstream>

namespace sentrix {

// ============================================================================
// Error Factory Methods
// ============================================================================

Error Error::connectionFailed(std::string_view detail, std::source_location loc) {
    return Error(ErrorCode::ConnectionRefused,
                 std::format("Connection failed: {}", detail), loc);
}

Error Error::protocolError(std::string_view detail, std::source_location loc) {
    return Error(ErrorCode::MalformedFspec,
                 std::format("Protocol error: {}", detail), loc);
}

Error Error::parseError(std::string_view detail, std::source_location loc) {
    return Error(ErrorCode::DecodingFailed,
                 std::format("Parse error: {}", detail), loc);
}

Error Error::timeout(std::string_view detail, std::source_location loc) {
    return Error(ErrorCode::Timeout,
                 std::format("Timeout: {}", detail), loc);
}

Error Error::internal(std::string_view detail, std::source_location loc) {
    return Error(ErrorCode::InternalError,
                 std::format("Internal error: {}", detail), loc);
}

// ============================================================================
// Error Properties
// ============================================================================

ErrorSeverity Error::severity() const noexcept {
    int code_val = static_cast<int>(code_);

    if (code_val == 0) return ErrorSeverity::Info;
    if (code_val >= 100 && code_val < 200) return ErrorSeverity::Error;     // Connection
    if (code_val >= 200 && code_val < 300) return ErrorSeverity::Warning;   // Protocol
    if (code_val >= 300 && code_val < 400) return ErrorSeverity::Warning;   // Data
    if (code_val >= 400 && code_val < 500) return ErrorSeverity::Error;     // Internal
    if (code_val >= 500 && code_val < 600) return ErrorSeverity::Critical;  // Config

    return ErrorSeverity::Error;
}

bool Error::isRecoverable() const noexcept {
    switch (code_) {
        // Recoverable errors
        case ErrorCode::ConnectionRefused:
        case ErrorCode::ConnectionTimeout:
        case ErrorCode::ConnectionReset:
        case ErrorCode::ConnectionClosed:
        case ErrorCode::InvalidFrameLength:
        case ErrorCode::MalformedFspec:
        case ErrorCode::UnknownDataItem:
        case ErrorCode::InvalidFieldValue:
        case ErrorCode::QueueFull:
        case ErrorCode::Timeout:
            return true;

        // Non-recoverable
        case ErrorCode::InvalidConfiguration:
        case ErrorCode::InternalError:
        case ErrorCode::NotImplemented:
        default:
            return false;
    }
}

bool Error::isConnectionError() const noexcept {
    int code_val = static_cast<int>(code_);
    return code_val >= 100 && code_val < 200;
}

bool Error::isProtocolError() const noexcept {
    int code_val = static_cast<int>(code_);
    return code_val >= 200 && code_val < 300;
}

bool Error::isDataError() const noexcept {
    int code_val = static_cast<int>(code_);
    return code_val >= 300 && code_val < 400;
}

// ============================================================================
// Formatting
// ============================================================================

std::string Error::format() const {
    std::ostringstream oss;

    // Timestamp
    auto time_t = std::chrono::system_clock::to_time_t(timestamp_);
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &time_t);
#else
    localtime_r(&time_t, &tm_buf);
#endif

    oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");

    // Error info
    oss << " [" << codeToString(code_) << "] " << message_;

    // Location
    oss << " (at " << location_.file_name()
        << ":" << location_.line()
        << " in " << location_.function_name() << ")";

    return oss.str();
}

std::string Error::formatShort() const {
    return std::format("[{}] {}", codeToString(code_), message_);
}

// ============================================================================
// Code/Severity to String
// ============================================================================

std::string_view Error::codeToString(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::Ok: return "OK";

        // Connection
        case ErrorCode::ConnectionRefused: return "CONNECTION_REFUSED";
        case ErrorCode::ConnectionTimeout: return "CONNECTION_TIMEOUT";
        case ErrorCode::ConnectionReset: return "CONNECTION_RESET";
        case ErrorCode::ConnectionClosed: return "CONNECTION_CLOSED";
        case ErrorCode::HostNotFound: return "HOST_NOT_FOUND";
        case ErrorCode::NetworkUnreachable: return "NETWORK_UNREACHABLE";
        case ErrorCode::SocketError: return "SOCKET_ERROR";

        // Protocol
        case ErrorCode::InvalidFrameLength: return "INVALID_FRAME_LENGTH";
        case ErrorCode::InvalidCategory: return "INVALID_CATEGORY";
        case ErrorCode::MalformedFspec: return "MALFORMED_FSPEC";
        case ErrorCode::UnknownDataItem: return "UNKNOWN_DATA_ITEM";
        case ErrorCode::InvalidDataItemLength: return "INVALID_DATA_ITEM_LENGTH";
        case ErrorCode::FrameTooShort: return "FRAME_TOO_SHORT";
        case ErrorCode::FrameTooLong: return "FRAME_TOO_LONG";
        case ErrorCode::RecordTooShort: return "RECORD_TOO_SHORT";

        // Data
        case ErrorCode::InvalidFieldValue: return "INVALID_FIELD_VALUE";
        case ErrorCode::BufferUnderrun: return "BUFFER_UNDERRUN";
        case ErrorCode::BufferOverrun: return "BUFFER_OVERRUN";
        case ErrorCode::ValueOutOfRange: return "VALUE_OUT_OF_RANGE";
        case ErrorCode::MissingRequiredField: return "MISSING_REQUIRED_FIELD";
        case ErrorCode::EncodingFailed: return "ENCODING_FAILED";
        case ErrorCode::DecodingFailed: return "DECODING_FAILED";

        // Internal
        case ErrorCode::QueueFull: return "QUEUE_FULL";
        case ErrorCode::QueueEmpty: return "QUEUE_EMPTY";
        case ErrorCode::CodecNotRegistered: return "CODEC_NOT_REGISTERED";
        case ErrorCode::InvalidState: return "INVALID_STATE";
        case ErrorCode::InternalError: return "INTERNAL_ERROR";
        case ErrorCode::NotImplemented: return "NOT_IMPLEMENTED";
        case ErrorCode::InvalidArgument: return "INVALID_ARGUMENT";
        case ErrorCode::Timeout: return "TIMEOUT";

        // Config
        case ErrorCode::InvalidConfiguration: return "INVALID_CONFIGURATION";
        case ErrorCode::MissingConfiguration: return "MISSING_CONFIGURATION";

        // File/IO
        case ErrorCode::FileNotFound: return "FILE_NOT_FOUND";
        case ErrorCode::IoError: return "IO_ERROR";
        case ErrorCode::ParseError: return "PARSE_ERROR";
        case ErrorCode::NotFound: return "NOT_FOUND";
        case ErrorCode::UnexpectedEndOfData: return "UNEXPECTED_END_OF_DATA";
    }
    return "UNKNOWN";
}

std::string_view Error::severityToString(ErrorSeverity sev) noexcept {
    switch (sev) {
        case ErrorSeverity::Debug: return "DEBUG";
        case ErrorSeverity::Info: return "INFO";
        case ErrorSeverity::Warning: return "WARNING";
        case ErrorSeverity::Error: return "ERROR";
        case ErrorSeverity::Critical: return "CRITICAL";
        case ErrorSeverity::Fatal: return "FATAL";
    }
    return "UNKNOWN";
}

// ============================================================================
// ErrorContext
// ============================================================================

Error ErrorContext::wrap(Error base) const {
    if (contexts_.empty()) return base;

    std::string new_message = base.message();
    new_message += " | Context: ";
    new_message += formatContexts();

    return Error(base.code(), std::move(new_message), base.location());
}

std::string ErrorContext::formatContexts() const {
    std::string result;
    for (size_t i = 0; i < contexts_.size(); ++i) {
        if (i > 0) result += " -> ";
        result += contexts_[i];
    }
    return result;
}

} // namespace sentrix
