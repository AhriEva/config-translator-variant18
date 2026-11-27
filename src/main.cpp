#include "values.hpp"

#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string_view>

struct yy_buffer_state;
yy_buffer_state* scanSource(const std::string& source);
void yy_delete_buffer(yy_buffer_state* buffer);
int yyparse();

Evaluation evaluation;

static constexpr const char* usage = "Использование: config-translator --input ПУТЬ\n";

static std::string readInput(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("не удалось открыть входной файл");
    }
    std::string source;
    char chunk[4096];
    while (file.read(chunk, sizeof(chunk))) {
        source.append(chunk, sizeof(chunk));
    }
    source.append(chunk, static_cast<std::size_t>(file.gcount()));
    if (!file.eof() || file.bad()) {
        throw std::runtime_error("ошибка чтения входного файла");
    }
    return source;
}

static void translate(const std::string& source) {
    if (source.size() > static_cast<std::size_t>(std::numeric_limits<int>::max() - 2)) {
        throw std::runtime_error("входной файл слишком большой");
    }
    const auto release = &yy_delete_buffer;
    std::unique_ptr<yy_buffer_state, decltype(release)> buffer(
        scanSource(source), release);
    if (yyparse() != 0) {
        throw std::runtime_error("не удалось разобрать конфигурацию");
    }
    std::cout << xmlDocument(evaluation.get(evaluation.root));
    for (const auto& message : evaluation.messages) {
        std::cerr << message;
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << usage;
        return 0;
    }
    if (argc != 3 || std::string_view(argv[1]) != "--input") {
        std::cerr << usage;
        return 2;
    }
    try {
        translate(readInput(argv[2]));
    } catch (const std::exception& error) {
        std::cerr << argv[2] << ": " << error.what() << '\n';
        return 1;
    }
    return 0;
}
