%option noyywrap nounput noinput nodefault never-interactive
%x COMMENT

%{
#include <string>
#include "values.hpp"
#include "parser.hpp"

static int line = 1;
static int column = 1;
static Position commentStart{1, 1};

static void locate(const char* text, int length) {
    yylloc.first_line = line;
    yylloc.first_column = column;
    for (int index = 0; index < length; ++index) {
        const auto byte = static_cast<unsigned char>(text[index]);
        if (byte == '\n') {
            ++line;
            column = 1;
        } else if ((byte & 0xC0) != 0x80) {
            ++column;
        }
    }
    yylloc.last_line = line;
    yylloc.last_column = column;
}

#define YY_USER_ACTION locate(yytext, yyleng);
#define HERE Position{yylloc.first_line, yylloc.first_column}
%}

%%
"--[["                 { commentStart = HERE; BEGIN(COMMENT); }
<COMMENT>"]]"          { BEGIN(INITIAL); }
<COMMENT>[^\]\n]+      { }
<COMMENT>[\]\n] { }
<COMMENT><<EOF>>       { fail(commentStart, "незакрытый комментарий"); }
[ \t\r\n]+             { }
"var"                  { return VAR; }
"dict"                 { return DICT; }
"print"                { return PRINT; }
"mod"                  { return MOD; }
"^{"                   { return EVAL; }
[_A-Z][_a-zA-Z0-9]*     { yylval = evaluation.text(yytext); return NAME; }
[0-9]+                 { yylval = evaluation.text(yytext); return INTEGER; }
\"[^\"\r\n]*\"           {     std::string value(yytext + 1, yyleng - 2);
    validateString(value, HERE);
    yylval = evaluation.text(std::move(value));
    return STRING;
 }
\"                     { fail(HERE, "незакрытая строка"); }
[(),=;{}+\-]           { return yytext[0]; }
[a-z][_a-zA-Z0-9]*      { fail(HERE, "недопустимое имя: " + std::string(yytext)); }
.                      { fail(HERE, "недопустимый символ"); }
<<EOF>>                { locate("", 0); return 0; }
%%

YY_BUFFER_STATE scanSource(const std::string& source) {
    return yy_scan_bytes(source.data(), static_cast<int>(source.size()));
}
