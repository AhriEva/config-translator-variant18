#include "values.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <sstream>

[[noreturn]] void fail(Position pos, const std::string& description) {
    throw std::runtime_error(
        std::to_string(pos.line) + ":" + std::to_string(pos.column)
        + ": " + description);
}

int Evaluation::save(Value value) {
    values.push_back(std::move(value));
    return static_cast<int>(values.size() - 1);
}

int Evaluation::text(std::string value) {
    return save(Value{std::move(value)});
}

const Value& Evaluation::get(int handle) const {
    return values[handle];
}

const std::string& Evaluation::string(int handle) const {
    return std::get<std::string>(get(handle).data);
}

int Evaluation::number(int token, char sign, Position pos) {
    const auto& digits = string(token);
    if (digits.size() > 1 && digits.front() == '0') {
        fail(pos, "ведущие нули в числе недопустимы");
    }
    const auto spelling = sign == '-' ? "-" + digits : digits;
    std::int64_t result = 0;
    const auto end = spelling.data() + spelling.size();
    const auto parsed = std::from_chars(spelling.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        fail(pos, "число выходит за диапазон int64");
    }
    return save(Value{result});
}

int Evaluation::dictionary() {
    return save(Value{Value::Dict{}});
}

int Evaluation::field(int dict, int name, int value, Position pos) {
    auto& entries = std::get<Value::Dict>(values[dict].data);
    const auto& key = string(name);
    const auto alreadyExists = std::any_of(entries.begin(), entries.end(),
        [&](const auto& entry) { return entry.first == key; });
    if (alreadyExists) {
        fail(pos, "повторяющийся ключ: " + key);
    }
    entries.emplace_back(key, get(value));
    return dict;
}

void Evaluation::define(int name, int value, Position pos) {
    const auto& key = string(name);
    if (!names.emplace(key, value).second) {
        fail(pos, "повторное объявление константы: " + key);
    }
}

int Evaluation::lookup(int name, Position pos) const {
    const auto& key = string(name);
    const auto entry = names.find(key);
    if (entry == names.end()) {
        fail(pos, "неизвестная константа: " + key);
    }
    return entry->second;
}

static std::int64_t remainder(std::int64_t left, std::int64_t right, Position pos) {
    if (right == 0) {
        fail(pos, "деление на ноль в mod()");
    }
    return right == -1 ? 0 : left % right;
}

int Evaluation::arithmetic(int lhs, char op, int rhs, Position pos) {
    const auto left = std::get_if<std::int64_t>(&get(lhs).data);
    const auto right = std::get_if<std::int64_t>(&get(rhs).data);
    if (!left || !right) {
        fail(pos, "операция требует целочисленных аргументов");
    }
    if (op == '%') {
        return save(Value{remainder(*left, *right, pos)});
    }
    std::int64_t result = 0;
    const bool overflow = op == '+' ? __builtin_add_overflow(*left, *right, &result)
                                    : __builtin_sub_overflow(*left, *right, &result);
    if (overflow) {
        fail(pos, "переполнение целого числа");
    }
    return save(Value{result});
}

static bool isXmlCharacter(std::uint32_t code) {
    return code == 0x9 || code == 0xA || code == 0xD
        || (code >= 0x20 && code <= 0xD7FF)
        || (code >= 0xE000 && code <= 0xFFFD)
        || (code >= 0x10000 && code <= 0x10FFFF);
}

void validateString(const std::string& value, Position pos) {
    for (std::size_t index = 0; index < value.size();) {
        const auto first = static_cast<unsigned char>(value[index++]);
        std::uint32_t code = first;
        int count = 0;
        if (first >= 0x80) {
            if (first < 0xC2 || first > 0xF4) {
                fail(pos, "некорректная строка UTF-8");
            }
            count = first < 0xE0 ? 1 : (first < 0xF0 ? 2 : 3);
            code = first & (0x7F >> (count + 1));
        }
        for (int remaining = count; remaining > 0; --remaining) {
            if (index == value.size()) {
                fail(pos, "некорректная строка UTF-8");
            }
            const auto byte = static_cast<unsigned char>(value[index++]);
            if ((byte & 0xC0) != 0x80) {
                fail(pos, "некорректная строка UTF-8");
            }
            code = (code << 6) | (byte & 0x3F);
        }
        constexpr std::uint32_t minimum[] = {0, 0x80, 0x800, 0x10000};
        if (code < minimum[count] || !isXmlCharacter(code)) {
            fail(pos, "символ строки недопустим в XML 1.0");
        }
    }
}

static void writeEscaped(std::ostream& out, const std::string& value) {
    for (const char symbol : value) {
        switch (symbol) {
        case '&': out << "&amp;"; break;
        case '<': out << "&lt;"; break;
        case '>': out << "&gt;"; break;
        default: out << symbol;
        }
    }
}

static void writeValue(std::ostream& out, const Value& value, const std::string& indent) {
    if (const auto number = std::get_if<std::int64_t>(&value.data)) {
        out << indent << "<number>" << *number << "</number>\n";
        return;
    }
    if (const auto string = std::get_if<std::string>(&value.data)) {
        out << indent << "<string>";
        writeEscaped(out, *string);
        out << "</string>\n";
        return;
    }
    out << indent << "<dict>\n";
    for (const auto& [name, child] : std::get<Value::Dict>(value.data)) {
        out << indent << "  <entry name=\"" << name << "\">\n";
        writeValue(out, child, indent + "    ");
        out << indent << "  </entry>\n";
    }
    out << indent << "</dict>\n";
}

int Evaluation::print(int handle) {
    const auto& value = get(handle);
    if (const auto number = std::get_if<std::int64_t>(&value.data)) {
        messages.push_back(std::to_string(*number) + '\n');
    } else if (const auto text = std::get_if<std::string>(&value.data)) {
        messages.push_back(*text + '\n');
    } else {
        std::ostringstream out;
        writeValue(out, value, "");
        messages.push_back(out.str());
    }
    return handle;
}

std::string xmlDocument(const Value& root) {
    std::ostringstream out;
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<config>\n";
    writeValue(out, root, "  ");
    out << "</config>\n";
    return out.str();
}
