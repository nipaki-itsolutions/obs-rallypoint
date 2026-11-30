// Minimal JSON value: parse + serialize. Pure C++17, no dependencies.
// Objects keep insertion order so saved event files diff cleanly.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace rp {

class Json {
public:
	using Array = std::vector<Json>;
	using Object = std::vector<std::pair<std::string, Json>>;
	enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

	Json() = default;
	Json(std::nullptr_t) {}
	Json(bool b) : v_(b) {}
	Json(int n) : v_(static_cast<double>(n)) {}
	Json(long long n) : v_(static_cast<double>(n)) {}
	Json(std::size_t n) : v_(static_cast<double>(n)) {}
	Json(double n) : v_(n) {}
	Json(const char *s) : v_(std::string(s)) {}
	Json(std::string s) : v_(std::move(s)) {}
	Json(std::string_view s) : v_(std::string(s)) {}
	Json(Array a) : v_(std::move(a)) {}
	Json(Object o) : v_(std::move(o)) {}

	static Json array() { return Json(Array{}); }
	static Json object() { return Json(Object{}); }

	Type type() const noexcept { return static_cast<Type>(v_.index()); }
	bool isNull() const noexcept { return type() == Type::Null; }
	bool isBool() const noexcept { return type() == Type::Bool; }
	bool isNumber() const noexcept { return type() == Type::Number; }
	bool isString() const noexcept { return type() == Type::String; }
	bool isArray() const noexcept { return type() == Type::Array; }
	bool isObject() const noexcept { return type() == Type::Object; }

	// Lenient accessors: return the fallback when the type doesn't match.
	bool asBool(bool fallback = false) const noexcept;
	double asNumber(double fallback = 0) const noexcept;
	int asInt(int fallback = 0) const noexcept;
	std::optional<int> asOptInt() const noexcept;
	const std::string &asString() const noexcept; // empty string if not a string
	std::string asString(std::string_view fallback) const;
	const Array &asArray() const noexcept;   // empty if not an array
	const Object &asObject() const noexcept; // empty if not an object

	// Object access. operator[] on a non-object turns it into an object.
	const Json *find(std::string_view key) const noexcept;
	bool contains(std::string_view key) const noexcept { return find(key) != nullptr; }
	const Json &operator[](std::string_view key) const noexcept; // null Json if missing
	Json &operator[](std::string_view key);
	void set(std::string_view key, Json value) { (*this)[key] = std::move(value); }

	// Array access.
	void push(Json value);
	std::size_t size() const noexcept;
	const Json &at(std::size_t i) const noexcept; // null Json if out of range

	std::string dump(int indent = -1) const; // indent < 0: compact
	bool operator==(const Json &o) const { return v_ == o.v_; }
	bool operator!=(const Json &o) const { return !(*this == o); }

	// Returns nullopt on malformed input; `error` gets a message with the byte offset.
	static std::optional<Json> parse(std::string_view text, std::string *error = nullptr);

private:
	std::variant<std::nullptr_t, bool, double, std::string, Array, Object> v_;
};

} // namespace rp
