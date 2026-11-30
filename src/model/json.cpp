#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace rp {

namespace {

const std::string kEmptyString;
const Json::Array kEmptyArray;
const Json::Object kEmptyObject;
const Json kNull;

constexpr int kMaxDepth = 64;

class Parser {
public:
	Parser(std::string_view s) : s_(s) {}

	std::optional<Json> run(std::string *error)
	{
		Json out;
		skipWs();
		if (!value(out, 0)) {
			fail(error);
			return std::nullopt;
		}
		skipWs();
		if (pos_ != s_.size()) {
			err_ = "trailing characters";
			fail(error);
			return std::nullopt;
		}
		return out;
	}

private:
	void fail(std::string *error) const
	{
		if (error)
			*error = err_ + " at offset " + std::to_string(pos_);
	}

	void skipWs()
	{
		while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r'))
			++pos_;
	}

	bool literal(const char *lit)
	{
		const std::size_t n = std::strlen(lit);
		if (s_.substr(pos_, n) != lit) {
			err_ = "invalid literal";
			return false;
		}
		pos_ += n;
		return true;
	}

	bool value(Json &out, int depth)
	{
		if (depth > kMaxDepth) {
			err_ = "nesting too deep";
			return false;
		}
		if (pos_ >= s_.size()) {
			err_ = "unexpected end";
			return false;
		}
		const char c = s_[pos_];
		switch (c) {
		case '{': return object(out, depth);
		case '[': return array(out, depth);
		case '"': {
			std::string str;
			if (!string(str))
				return false;
			out = Json(std::move(str));
			return true;
		}
		case 't': out = Json(true); return literal("true");
		case 'f': out = Json(false); return literal("false");
		case 'n': out = Json(nullptr); return literal("null");
		default: return number(out);
		}
	}

	bool number(Json &out)
	{
		const std::size_t start = pos_;
		if (pos_ < s_.size() && s_[pos_] == '-')
			++pos_;
		auto digits = [&]() {
			const std::size_t d = pos_;
			while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9')
				++pos_;
			return pos_ > d;
		};
		if (!digits()) {
			err_ = "invalid value";
			return false;
		}
		if (pos_ < s_.size() && s_[pos_] == '.') {
			++pos_;
			if (!digits()) {
				err_ = "invalid number";
				return false;
			}
		}
		if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
			++pos_;
			if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-'))
				++pos_;
			if (!digits()) {
				err_ = "invalid number";
				return false;
			}
		}
		const std::string tmp(s_.substr(start, pos_ - start));
		char *end = nullptr;
		const double d = std::strtod(tmp.c_str(), &end);
		if (!std::isfinite(d)) {
			err_ = "number out of range";
			return false;
		}
		out = Json(d);
		return true;
	}

	static void appendUtf8(std::string &out, std::uint32_t cp)
	{
		if (cp < 0x80) {
			out += static_cast<char>(cp);
		} else if (cp < 0x800) {
			out += static_cast<char>(0xC0 | (cp >> 6));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		} else if (cp < 0x10000) {
			out += static_cast<char>(0xE0 | (cp >> 12));
			out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		} else {
			out += static_cast<char>(0xF0 | (cp >> 18));
			out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
			out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		}
	}

	bool hex4(std::uint32_t &cp)
	{
		if (pos_ + 4 > s_.size()) {
			err_ = "bad unicode escape";
			return false;
		}
		cp = 0;
		for (int i = 0; i < 4; ++i) {
			const char h = s_[pos_++];
			cp <<= 4;
			if (h >= '0' && h <= '9')
				cp |= static_cast<std::uint32_t>(h - '0');
			else if (h >= 'a' && h <= 'f')
				cp |= static_cast<std::uint32_t>(h - 'a' + 10);
			else if (h >= 'A' && h <= 'F')
				cp |= static_cast<std::uint32_t>(h - 'A' + 10);
			else {
				err_ = "bad unicode escape";
				return false;
			}
		}
		return true;
	}

	bool string(std::string &out)
	{
		++pos_; // opening quote
		while (pos_ < s_.size()) {
			const char c = s_[pos_++];
			if (c == '"')
				return true;
			if (static_cast<unsigned char>(c) < 0x20) {
				err_ = "control character in string";
				return false;
			}
			if (c != '\\') {
				out += c;
				continue;
			}
			if (pos_ >= s_.size())
				break;
			const char e = s_[pos_++];
			switch (e) {
			case '"': out += '"'; break;
			case '\\': out += '\\'; break;
			case '/': out += '/'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'n': out += '\n'; break;
			case 'r': out += '\r'; break;
			case 't': out += '\t'; break;
			case 'u': {
				std::uint32_t cp = 0;
				if (!hex4(cp))
					return false;
				if (cp >= 0xD800 && cp <= 0xDBFF) {
					std::uint32_t lo = 0;
					if (pos_ + 1 < s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
						pos_ += 2;
						if (!hex4(lo))
							return false;
						if (lo >= 0xDC00 && lo <= 0xDFFF)
							cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
						else
							cp = 0xFFFD;
					} else {
						cp = 0xFFFD;
					}
				} else if (cp >= 0xDC00 && cp <= 0xDFFF) {
					cp = 0xFFFD;
				}
				appendUtf8(out, cp);
				break;
			}
			default: err_ = "bad escape"; return false;
			}
		}
		err_ = "unterminated string";
		return false;
	}

	bool array(Json &out, int depth)
	{
		++pos_;
		Json::Array arr;
		skipWs();
		if (pos_ < s_.size() && s_[pos_] == ']') {
			++pos_;
			out = Json(std::move(arr));
			return true;
		}
		for (;;) {
			skipWs();
			Json item;
			if (!value(item, depth + 1))
				return false;
			arr.push_back(std::move(item));
			skipWs();
			if (pos_ >= s_.size()) {
				err_ = "unterminated array";
				return false;
			}
			if (s_[pos_] == ',') {
				++pos_;
				continue;
			}
			if (s_[pos_] == ']') {
				++pos_;
				out = Json(std::move(arr));
				return true;
			}
			err_ = "expected , or ]";
			return false;
		}
	}

	bool object(Json &out, int depth)
	{
		++pos_;
		Json obj = Json::object();
		skipWs();
		if (pos_ < s_.size() && s_[pos_] == '}') {
			++pos_;
			out = std::move(obj);
			return true;
		}
		for (;;) {
			skipWs();
			if (pos_ >= s_.size() || s_[pos_] != '"') {
				err_ = "expected key";
				return false;
			}
			std::string key;
			if (!string(key))
				return false;
			skipWs();
			if (pos_ >= s_.size() || s_[pos_] != ':') {
				err_ = "expected :";
				return false;
			}
			++pos_;
			skipWs();
			Json item;
			if (!value(item, depth + 1))
				return false;
			obj[key] = std::move(item); // duplicate keys: last wins
			skipWs();
			if (pos_ >= s_.size()) {
				err_ = "unterminated object";
				return false;
			}
			if (s_[pos_] == ',') {
				++pos_;
				continue;
			}
			if (s_[pos_] == '}') {
				++pos_;
				out = std::move(obj);
				return true;
			}
			err_ = "expected , or }";
			return false;
		}
	}

	std::string_view s_;
	std::size_t pos_ = 0;
	std::string err_ = "parse error";
};

void dumpString(std::string &out, const std::string &s)
{
	out += '"';
	for (const char ch : s) {
		const auto c = static_cast<unsigned char>(ch);
		switch (c) {
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		case '\b': out += "\\b"; break;
		case '\f': out += "\\f"; break;
		default:
			if (c < 0x20) {
				char buf[8];
				std::snprintf(buf, sizeof buf, "\\u%04x", c);
				out += buf;
			} else {
				out += ch;
			}
		}
	}
	out += '"';
}

void dumpNumber(std::string &out, double d)
{
	if (!std::isfinite(d)) {
		out += "null";
		return;
	}
	if (d == std::floor(d) && std::fabs(d) < 1e15) {
		out += std::to_string(static_cast<long long>(d));
		return;
	}
	char buf[32];
	std::snprintf(buf, sizeof buf, "%.10g", d);
	out += buf;
}

void dumpValue(std::string &out, const Json &j, int indent, int level)
{
	auto newline = [&](int lvl) {
		if (indent < 0)
			return;
		out += '\n';
		out.append(static_cast<std::size_t>(indent * lvl), ' ');
	};
	switch (j.type()) {
	case Json::Type::Null: out += "null"; break;
	case Json::Type::Bool: out += j.asBool() ? "true" : "false"; break;
	case Json::Type::Number: dumpNumber(out, j.asNumber()); break;
	case Json::Type::String: dumpString(out, j.asString()); break;
	case Json::Type::Array: {
		const auto &a = j.asArray();
		if (a.empty()) {
			out += "[]";
			break;
		}
		out += '[';
		for (std::size_t i = 0; i < a.size(); ++i) {
			if (i)
				out += ',';
			newline(level + 1);
			dumpValue(out, a[i], indent, level + 1);
		}
		newline(level);
		out += ']';
		break;
	}
	case Json::Type::Object: {
		const auto &o = j.asObject();
		if (o.empty()) {
			out += "{}";
			break;
		}
		out += '{';
		for (std::size_t i = 0; i < o.size(); ++i) {
			if (i)
				out += ',';
			newline(level + 1);
			dumpString(out, o[i].first);
			out += indent < 0 ? ":" : ": ";
			dumpValue(out, o[i].second, indent, level + 1);
		}
		newline(level);
		out += '}';
		break;
	}
	}
}

} // namespace

bool Json::asBool(bool fallback) const noexcept
{
	const bool *b = std::get_if<bool>(&v_);
	return b ? *b : fallback;
}

double Json::asNumber(double fallback) const noexcept
{
	const double *d = std::get_if<double>(&v_);
	return d ? *d : fallback;
}

int Json::asInt(int fallback) const noexcept
{
	const double *d = std::get_if<double>(&v_);
	if (!d || !std::isfinite(*d) || *d > 2147483647.0 || *d < -2147483648.0)
		return fallback;
	return static_cast<int>(std::lround(*d));
}

std::optional<int> Json::asOptInt() const noexcept
{
	if (!isNumber())
		return std::nullopt;
	return asInt();
}

const std::string &Json::asString() const noexcept
{
	const std::string *s = std::get_if<std::string>(&v_);
	return s ? *s : kEmptyString;
}

std::string Json::asString(std::string_view fallback) const
{
	const std::string *s = std::get_if<std::string>(&v_);
	return s ? *s : std::string(fallback);
}

const Json::Array &Json::asArray() const noexcept
{
	const Array *a = std::get_if<Array>(&v_);
	return a ? *a : kEmptyArray;
}

const Json::Object &Json::asObject() const noexcept
{
	const Object *o = std::get_if<Object>(&v_);
	return o ? *o : kEmptyObject;
}

const Json *Json::find(std::string_view key) const noexcept
{
	const Object *o = std::get_if<Object>(&v_);
	if (!o)
		return nullptr;
	for (const auto &kv : *o)
		if (kv.first == key)
			return &kv.second;
	return nullptr;
}

const Json &Json::operator[](std::string_view key) const noexcept
{
	const Json *j = find(key);
	return j ? *j : kNull;
}

Json &Json::operator[](std::string_view key)
{
	if (!isObject())
		v_ = Object{};
	Object &o = std::get<Object>(v_);
	for (auto &kv : o)
		if (kv.first == key)
			return kv.second;
	o.emplace_back(std::string(key), Json());
	return o.back().second;
}

void Json::push(Json value)
{
	if (!isArray())
		v_ = Array{};
	std::get<Array>(v_).push_back(std::move(value));
}

std::size_t Json::size() const noexcept
{
	if (const Array *a = std::get_if<Array>(&v_))
		return a->size();
	if (const Object *o = std::get_if<Object>(&v_))
		return o->size();
	return 0;
}

const Json &Json::at(std::size_t i) const noexcept
{
	const Array *a = std::get_if<Array>(&v_);
	return (a && i < a->size()) ? (*a)[i] : kNull;
}

std::string Json::dump(int indent) const
{
	std::string out;
	dumpValue(out, *this, indent, 0);
	return out;
}

std::optional<Json> Json::parse(std::string_view text, std::string *error)
{
	// Tolerate a UTF-8 BOM (files saved by Windows editors).
	if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
	    static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
		text.remove_prefix(3);
	return Parser(text).run(error);
}

} // namespace rp
