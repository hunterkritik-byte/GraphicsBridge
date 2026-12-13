#pragma once
#include <cassert>
#include <optional>
#include <string>
#include <utility>
namespace gb {
enum class Status { success=0, invalid_argument, unsupported_feature, not_found, out_of_memory, device_lost, backend_error };
class Error {
public:
 Error(Status status, std::string message): status_(status), message_(std::move(message)) {}
 [[nodiscard]] Status status() const noexcept { return status_; }
 [[nodiscard]] const std::string& message() const noexcept { return message_; }
private: Status status_; std::string message_;
};
template<class T> class [[nodiscard]] Result {
public:
 static Result success(T value) { return Result(std::move(value)); }
 static Result failure(Status status,std::string message) { return Result(Error(status,std::move(message))); }
 [[nodiscard]] bool has_value() const noexcept { return value_.has_value(); }
 explicit operator bool() const noexcept { return has_value(); }
 [[nodiscard]] T& value() & { assert(value_); return *value_; }
 [[nodiscard]] const T& value() const& { assert(value_); return *value_; }
 [[nodiscard]] T&& value() && { assert(value_); return std::move(*value_); }
 [[nodiscard]] const Error& error() const& { assert(error_); return *error_; }
private:
 explicit Result(T value):value_(std::move(value)) {}
 explicit Result(Error error):error_(std::move(error)) {}
 std::optional<T> value_; std::optional<Error> error_;
};
template<> class [[nodiscard]] Result<void> {
public:
 static Result success() { return Result(); }
 static Result failure(Status status,std::string message) { return Result(Error(status,std::move(message))); }
 [[nodiscard]] bool has_value() const noexcept { return !error_.has_value(); }
 explicit operator bool() const noexcept { return has_value(); }
 [[nodiscard]] const Error& error() const& { assert(error_); return *error_; }
private:
 Result()=default; explicit Result(Error error):error_(std::move(error)) {}
 std::optional<Error> error_;
};
}
