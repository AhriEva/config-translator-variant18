#pragma once

#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

struct Value {
    using Dict = std::vector<std::pair<std::string, Value>>;
    std::variant<std::int64_t, std::string, Dict> data;
};

struct Position {
    int line;
    int column;
};

[[noreturn]] void fail(Position pos, const std::string& description);
std::string xmlDocument(const Value& root);
void validateString(const std::string& value, Position pos);

class Evaluation {
public:
    int save(Value value);
    int text(std::string value);
    int number(int token, char sign, Position pos);
    int dictionary();
    int field(int dict, int name, int value, Position pos);
    void define(int name, int value, Position pos);
    int lookup(int name, Position pos) const;
    int arithmetic(int lhs, char op, int rhs, Position pos);
    int print(int value);
    const Value& get(int handle) const;

    int root = 0;
    std::vector<std::string> messages;

private:
    const std::string& string(int handle) const;

    std::vector<Value> values;
    std::map<std::string, int> names;
};

extern Evaluation evaluation;
