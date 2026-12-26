#pragma once

#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace motion {

struct Json
{
	enum class Type
	{
		Null,
		Bool,
		Number,
		String,
		Array,
		Object
	};

	Type type{Type::Null};
	double number{};
	std::string string;
	std::vector<Json> array;
	std::map<std::string, Json> object;

	bool has(const std::string &key) const
	{
		return object.contains(key);
	}
	const Json &operator[](const std::string &key) const
	{
		return object.at(key);
	}
	const Json &operator[](size_t index) const
	{
		return array.at(index);
	}
	int integer() const
	{
		return (int)number;
	}

	static Json parse(std::string_view text)
	{
		size_t pos = 0;
		return value(text, pos, 0);
	}

  private:
	static char peek(std::string_view s, size_t &p)
	{
		while(p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) {
			++p;
		}
		if(p >= s.size()) {
			throw std::runtime_error("json: unexpected end");
		}
		return s[p];
	}

	static void expect(std::string_view s, size_t &p, char c)
	{
		if(peek(s, p) != c) {
			throw std::runtime_error("json: unexpected symbol");
		}
		++p;
	}

	static std::string text(std::string_view s, size_t &p)
	{
		expect(s, p, '"');
		std::string out;
		while(p < s.size() && s[p] != '"') {
			if(s[p] == '\\' && p + 1 < s.size()) {
				++p;
				switch(s[p]) {
				case 'n':
					out += '\n';
					break;
				case 't':
					out += '\t';
					break;
				case 'r':
					out += '\r';
					break;
				default:
					out += s[p];
				}
			} else {
				out += s[p];
			}
			++p;
		}
		expect(s, p, '"');
		return out;
	}

	static Json value(std::string_view s, size_t &p, int depth)
	{
		if(depth > 64) {
			throw std::runtime_error("json: too deep");
		}
		Json v;
		const char c = peek(s, p);
		if(c == '{') {
			v.type = Type::Object;
			++p;
			while(peek(s, p) != '}') {
				auto key = text(s, p);
				expect(s, p, ':');
				v.object[key] = value(s, p, depth + 1);
				if(peek(s, p) == ',') {
					++p;
				}
			}
			++p;
		} else if(c == '[') {
			v.type = Type::Array;
			++p;
			while(peek(s, p) != ']') {
				v.array.push_back(value(s, p, depth + 1));
				if(peek(s, p) == ',') {
					++p;
				}
			}
			++p;
		} else if(c == '"') {
			v.type = Type::String;
			v.string = text(s, p);
		} else {
			const auto start = p;
			while(p < s.size() && std::string_view{",]} \n\r\t"}.find(s[p]) == std::string_view::npos) {
				++p;
			}
			const std::string word{s.substr(start, p - start)};
			if(word.empty()) {
				throw std::runtime_error("json: empty value");
			}
			if(word == "true" || word == "false") {
				v.type = Type::Bool;
				v.number = word == "true";
			} else if(word != "null") {
				v.type = Type::Number;
				v.number = std::strtod(word.c_str(), nullptr);
			}
		}
		return v;
	}
};

} // namespace motion
